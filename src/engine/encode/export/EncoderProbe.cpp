#include "engine/encode/export/EncoderProbe.h"

#include "engine/decode/readers/ClipReader.h"
#include "engine/encode/export/Exporter.h"
#include "engine/gpu/device/GpuDevice.h"

#include <QFile>
#include <QMutex>
#include <QSettings>
#include <QStringList>
#include <QVariantMap>

#include <algorithm>
#include <atomic>
#include <thread>

extern "C" {
#include <libavutil/avutil.h>
}

namespace drift::encoderprobe {

namespace {

const QString kSignature = QStringLiteral("export/encoderProbe/signature");
const QString kComplete = QStringLiteral("export/encoderProbe/complete");
const QString kResults = QStringLiteral("export/encoderProbe/results");
const QString kInProgress = QStringLiteral("export/encoderProbe/inProgress");
// Dafin: failed real exports per encoder since its last good one (markBroken, noteExportWorked).
const QString kStrikes = QStringLiteral("export/encoderProbe/exportStrikes");
const QString kOk = QStringLiteral("ok");

// Serialises read-modify-write of the results map between the probe thread and an export that
// marks an encoder broken.
QMutex g_lock;
std::atomic<bool> g_started{false};

QString firstLine(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(f.readLine()).trimmed();
}

QStringList driverVersions()
{
    QStringList out;
#if defined(Q_OS_WIN)
    // Display adapters' class key: one subkey (0000, 0001…) per installed adapter, each with the
    // driver's DriverDesc and DriverVersion. Readable without elevation.
    QSettings display(QStringLiteral("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Control\\Class\\"
                                     "{4d36e968-e325-11ce-bfc1-08002be10318}"),
                      QSettings::NativeFormat);
    const QStringList keys = display.childGroups();
    for (const QString &key : keys) {
        const QString desc = display.value(key + QStringLiteral("/DriverDesc")).toString();
        const QString version = display.value(key + QStringLiteral("/DriverVersion")).toString();
        if (!desc.isEmpty() || !version.isEmpty())
            out.append(desc + QLatin1Char('=') + version);
    }
#elif defined(Q_OS_LINUX)
    // NVIDIA's proprietary driver names itself here; the kernel modules that version themselves
    // (nvidia, some amdgpu DKMS builds) do so in sysfs. Mesa updates show up through the FFmpeg/
    // libva side failing the next real export, which marks the encoder broken anyway.
    const QString nvidia = firstLine(QStringLiteral("/proc/driver/nvidia/version"));
    if (!nvidia.isEmpty())
        out.append(nvidia);
    for (const char *module : {"nvidia", "amdgpu", "i915", "xe"}) {
        const QString v = firstLine(QStringLiteral("/sys/module/%1/version").arg(QLatin1String(module)));
        if (!v.isEmpty())
            out.append(QLatin1String(module) + QLatin1Char('=') + v);
    }
    out.append(firstLine(QStringLiteral("/proc/sys/kernel/osrelease")));
#endif
    return out;
}

QVariantMap results(QSettings &s)
{
    return s.value(kResults).toMap();
}

QVariantMap strikes(QSettings &s)
{
    return s.value(kStrikes).toMap();
}

QSet<QString> retestCandidatesLocked(QSettings &s)
{
    QSet<QString> out;
    const QVariantMap map = results(s);
    const QVariantMap counts = strikes(s);
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        if (it.value().toInt() == 1 && map.contains(it.key()) && map.value(it.key()).toString() != kOk)
            out.insert(it.key());
    }
    return out;
}

} // namespace

QString machineSignature()
{
    QStringList parts;
    for (const drift::gpu::Adapter &a : drift::gpu::enumerateAdapters()) {
        parts.append(QStringLiteral("%1|%2:%3|%4")
                         .arg(a.name)
                         .arg(a.vendorId, 4, 16, QLatin1Char('0'))
                         .arg(a.deviceId, 4, 16, QLatin1Char('0'))
                         .arg(a.driver));
    }
    parts += driverVersions();
    parts.append(QString::fromUtf8(av_version_info()));
    return parts.join(QLatin1Char(';'));
}

bool probeComplete()
{
    QMutexLocker lock(&g_lock);
    QSettings s;
    return s.value(kComplete).toBool() && s.value(kSignature).toString() == machineSignature();
}

QSet<QString> knownBroken()
{
    QMutexLocker lock(&g_lock);
    QSettings s;
    QSet<QString> out;
    const QVariantMap map = results(s);
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        if (it.value().toString() != kOk)
            out.insert(it.key());
    }
    return out;
}

QSet<QString> knownWorking()
{
    QMutexLocker lock(&g_lock);
    QSettings s;
    QSet<QString> out;
    const QVariantMap map = results(s);
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        if (it.value().toString() == kOk)
            out.insert(it.key());
    }
    return out;
}

void markBroken(const QString &videoCodecId, const QString &reason)
{
    if (videoCodecId.isEmpty())
        return;
    QMutexLocker lock(&g_lock);
    QSettings s;
    QVariantMap map = results(s);
    map.insert(videoCodecId, reason.isEmpty() ? QStringLiteral("failed an export") : reason);
    s.setValue(kResults, map);
    QVariantMap counts = strikes(s);
    counts.insert(videoCodecId, counts.value(videoCodecId).toInt() + 1);
    s.setValue(kStrikes, counts);
}

void noteExportWorked(const QString &videoCodecId)
{
    if (videoCodecId.isEmpty())
        return;
    QMutexLocker lock(&g_lock);
    QSettings s;
    QVariantMap counts = strikes(s);
    if (counts.remove(videoCodecId) > 0)
        s.setValue(kStrikes, counts);
    QVariantMap map = results(s);
    if (map.contains(videoCodecId) && map.value(videoCodecId).toString() != kOk) {
        map.insert(videoCodecId, kOk);
        s.setValue(kResults, map);
    }
}

QSet<QString> retestCandidates()
{
    QMutexLocker lock(&g_lock);
    QSettings s;
    return retestCandidatesLocked(s);
}

QString brokenReason(const QString &videoCodecId)
{
    QMutexLocker lock(&g_lock);
    QSettings s;
    const QString r = results(s).value(videoCodecId).toString();
    return r == kOk ? QString() : r;
}

void runProbe(const TestEncodeFn &testEncode, const QStringList *candidateIds)
{
    const QString signature = machineSignature();
    QStringList retest; // Dafin: encoders with one strike, tested again on a probe that is complete
    {
        QMutexLocker lock(&g_lock);
        QSettings s;
        if (s.value(kSignature).toString() != signature) {
            // New GPU, new driver or new FFmpeg: every earlier answer, and every clip remembered as
            // needing software decode, may be wrong now.
            qInfo("EncoderProbe: GPU/driver changed, testing the GPU encoders again");
            s.setValue(kSignature, signature);
            s.setValue(kComplete, false);
            s.remove(kResults);
            s.remove(kInProgress);
            s.remove(kStrikes);
            ClipReader::clearSoftwareOnlySources();
        } else if (s.value(kComplete).toBool()) {
            retest = retestCandidatesLocked(s).values();
            std::sort(retest.begin(), retest.end());
            if (retest.isEmpty() && s.value(kInProgress).toString().isEmpty())
                return;
        }

        // Still set from the last start: that test encode crashed the process or never returned.
        const QString stuck = s.value(kInProgress).toString();
        if (!stuck.isEmpty()) {
            QVariantMap map = results(s);
            map.insert(stuck, QStringLiteral("crashed or hung during the test encode"));
            s.setValue(kResults, map);
            s.remove(kInProgress);
            // A retest that took the process down is not tried again at every start.
            QVariantMap counts = strikes(s);
            if (counts.contains(stuck)) {
                counts.insert(stuck, 2);
                s.setValue(kStrikes, counts);
                retest.removeAll(stuck);
            }
            qWarning("EncoderProbe: %s did not finish its test encode last time; skipping it",
                     qUtf8Printable(stuck));
        }
    }

    const bool retesting = !retest.isEmpty();
    QStringList candidates;
    if (retesting) {
        candidates = retest;
    } else if (candidateIds) {
        candidates = *candidateIds;
    } else {
        for (const QVariant &v : Exporter::videoCodecs()) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("hardware")).toBool() && m.value(QStringLiteral("available")).toBool())
                candidates.append(m.value(QStringLiteral("id")).toString());
        }
    }

    for (const QString &id : std::as_const(candidates)) {
        {
            QMutexLocker lock(&g_lock);
            QSettings s;
            if (!retesting && results(s).contains(id))
                continue; // answered on an earlier, interrupted run
            s.setValue(kInProgress, id);
            s.sync(); // must be on disk before the driver gets a chance to take the process down
        }

        QString reason;
        const bool works = testEncode ? testEncode(id, &reason) : Exporter::testEncode(id, &reason);
        if (works)
            qInfo(retesting ? "EncoderProbe: %s failed an export last time but passes its test again; using it"
                            : "EncoderProbe: %s works",
                  qUtf8Printable(id));
        else
            qWarning("EncoderProbe: %s does not work here: %s", qUtf8Printable(id), qUtf8Printable(reason));

        QMutexLocker lock(&g_lock);
        QSettings s;
        QVariantMap map = results(s);
        if (retesting) {
            QVariantMap counts = strikes(s);
            // An export may have failed on it again while the test ran; that failure wins.
            if (works && counts.value(id).toInt() <= 1) {
                map.insert(id, kOk);
            } else if (!works) {
                map.insert(id, reason);
                counts.insert(id, 2); // failed the test too: off until the GPU or driver changes
                s.setValue(kStrikes, counts);
            }
        } else if (!(works && map.contains(id))) {
            // An export may have marked it broken while the test ran; a real failure wins.
            map.insert(id, works ? kOk : reason);
        }
        s.setValue(kResults, map);
        s.remove(kInProgress);
    }

    QMutexLocker lock(&g_lock);
    QSettings s;
    if (s.value(kSignature).toString() == signature)
        s.setValue(kComplete, true);
}

void startBackgroundProbe()
{
    if (g_started.exchange(true))
        return;
    if (probeComplete() && retestCandidates().isEmpty())
        return;
    // Detached on purpose: a driver that hangs inside a test encode must not hold up quitting.
    std::thread([] { runProbe(); }).detach();
}

} // namespace drift::encoderprobe
