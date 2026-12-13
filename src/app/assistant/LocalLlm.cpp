#include "app/assistant/LocalLlm.h"

#include "app/online/addons/AddonManager.h"
#include "app/online/addons/DirectAddons.h"
#include "core/base/LowSpec.h"
#include "engine/addons/AddonRegistry.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QJsonArray>
#include <QLocale>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QStorageInfo>
#include <QStandardPaths>
#include <QTcpServer>
#include <QThread>
#include <QUrl>
#include <QtConcurrent>

#if QT_CONFIG(process)
#include <QProcess>
#endif

#include <algorithm>

#if defined(Q_OS_WIN)
#include <windows.h>
#include <dxgi.h>
#elif defined(Q_OS_UNIX)
#include <unistd.h>
#endif

namespace dafin::assistant {

namespace {

constexpr char kModelKind[] = "llm-model";
constexpr char kEngineKind[] = "llama-server";
constexpr char kCpuEngine[] = "dafin.llama-server.cpu";
constexpr char kGpuEngine[] = "dafin.llama-server.vulkan";

QString settingKey(const char *name)
{
    return QStringLiteral("localAi/") + QLatin1String(name);
}

bool lowSpecOn()
{
    return drift::lowspec::active();
}

double gib(qint64 bytes)
{
    return double(bytes) / (1024.0 * 1024.0 * 1024.0);
}

qint64 totalRamBytes()
{
#if defined(Q_OS_WIN)
    MEMORYSTATUSEX status;
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status))
        return qint64(status.ullTotalPhys);
#elif defined(Q_OS_UNIX)
    const long pages = sysconf(_SC_PHYS_PAGES);
    const long pageSize = sysconf(_SC_PAGE_SIZE);
    if (pages > 0 && pageSize > 0)
        return qint64(pages) * pageSize;
#endif
    return 0;
}

// The graphics card with the most memory of its own. Integrated graphics (a few hundred MB of
// "dedicated" memory carved out of RAM) does not count.
QPair<qint64, QString> largestGpu()
{
    qint64 best = 0;
    QString name;
#if defined(Q_OS_WIN)
    using CreateFactory = HRESULT(WINAPI *)(REFIID, void **);
    if (HMODULE dxgi = LoadLibraryW(L"dxgi.dll")) {
        auto create = reinterpret_cast<CreateFactory>(GetProcAddress(dxgi, "CreateDXGIFactory1"));
        IDXGIFactory1 *factory = nullptr;
        if (create && SUCCEEDED(create(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&factory))) && factory) {
            IDXGIAdapter1 *adapter = nullptr;
            for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
                DXGI_ADAPTER_DESC1 desc;
                if (SUCCEEDED(adapter->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)
                    && qint64(desc.DedicatedVideoMemory) > best) {
                    best = qint64(desc.DedicatedVideoMemory);
                    name = QString::fromWCharArray(desc.Description);
                }
                adapter->Release();
            }
            factory->Release();
        }
        FreeLibrary(dxgi);
    }
#elif defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID) && QT_CONFIG(process)
    // NVIDIA: nvidia-smi. AMD (amdgpu): the driver's own counter.
    QProcess smi;
    smi.start(QStringLiteral("nvidia-smi"), {QStringLiteral("--query-gpu=name,memory.total"),
                                             QStringLiteral("--format=csv,noheader,nounits")});
    if (smi.waitForFinished(3000) && smi.exitCode() == 0) {
        for (const QString &line : QString::fromLocal8Bit(smi.readAllStandardOutput()).split(QLatin1Char('\n'))) {
            const QStringList parts = line.split(QLatin1Char(','));
            if (parts.size() == 2 && qint64(parts.at(1).trimmed().toDouble() * 1024 * 1024) > best) {
                best = qint64(parts.at(1).trimmed().toDouble() * 1024 * 1024);
                name = parts.at(0).trimmed();
            }
        }
    }
    QDirIterator cards(QStringLiteral("/sys/class/drm"), {QStringLiteral("card?")}, QDir::Dirs);
    while (cards.hasNext()) {
        QFile vram(cards.next() + QStringLiteral("/device/mem_info_vram_total"));
        if (vram.open(QIODevice::ReadOnly)) {
            const qint64 bytes = vram.readAll().trimmed().toLongLong();
            if (bytes > best) {
                best = bytes;
                name = QStringLiteral("AMD graphics card");
            }
        }
    }
#endif
    if (best < 1536ll * 1024 * 1024) // integrated graphics
        return {0, QString()};
    return {best, name};
}

QString firstInstalledRoot(const QString &id)
{
    const drift::addon::InstalledAddon *installed = drift::addon::installedAddon(id);
    return installed ? drift::addon::addonInstallDir(id) : QString();
}

QString findServerIn(const QString &root)
{
    if (root.isEmpty())
        return {};
#if defined(Q_OS_WIN)
    const QStringList names{QStringLiteral("llama-server.exe")};
#else
    const QStringList names{QStringLiteral("llama-server")};
#endif
    QDirIterator it(root, names, QDir::Files, QDirIterator::Subdirectories);
    return it.hasNext() ? it.next() : QString();
}

const drift::addon::direct::Addon *modelAddon(const QString &id)
{
    const drift::addon::direct::Addon *a = drift::addon::direct::find(id);
    return a && a->kind == QLatin1String(kModelKind) ? a : nullptr;
}

} // namespace

LocalLlm::LocalLlm(AddonManager *addons, QObject *parent)
    : QObject(parent), m_addons(addons), m_nam(new QNetworkAccessManager(this))
{
    m_idle.setSingleShot(true);
    m_idle.setInterval(kIdleStopMs);
    connect(&m_idle, &QTimer::timeout, this, [this] {
        if (!m_keepAlive)
            stop();
    });
    m_health.setInterval(500);
    connect(&m_health, &QTimer::timeout, this, &LocalLlm::pollHealth);

    m_hadModel = anyModelInstalled();
    if (m_addons) {
        connect(m_addons, &AddonManager::catalogChanged, this, &LocalLlm::modelsChanged);
        connect(m_addons, &AddonManager::transferSucceeded, this, [this](const QString &id) {
            if (modelAddon(id)) {
                if (id == m_updatingTo) {
                    finishUpdate(id);
                    emit modelsChanged();
                    return;
                }
                if (activeModel().isEmpty() || !QFileInfo::exists(modelPath(activeModel())))
                    setActiveModel(id);
                if (addChatShortcut())
                    createChatShortcut();
                emit modelInstalled(id);
                if (!m_hadModel) {
                    m_hadModel = true;
                    emit firstModelReady();
                }
            }
            emit modelsChanged();
        });
        connect(m_addons, &AddonManager::transferFailed, this, [this](const QString &id, const QString &reason) {
            if (id == m_updatingTo && reason != QLatin1String("Cancelled")) {
                m_updatingTo.clear();
                emit updateMessage(QStringLiteral("error"), tr("The AI model update failed: %1").arg(reason));
            }
        });
        // The editor checks for model updates a little after it starts (never in the AI Chat window).
        QTimer::singleShot(20000, this, &LocalLlm::maybeCheckAtStart);
    }
    probeHardware();
}

LocalLlm::~LocalLlm()
{
#if QT_CONFIG(process)
    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->waitForFinished(3000);
    }
#endif
}

// ---- Hardware and fit -------------------------------------------------------------------------

void LocalLlm::probeHardware()
{
    m_ramGb = gib(totalRamBytes());
    // The graphics-card lookup can run a program (nvidia-smi): off the GUI thread.
    auto *watcher = new QFutureWatcher<QPair<qint64, QString>>(this);
    connect(watcher, &QFutureWatcher<QPair<qint64, QString>>::finished, this, [this, watcher] {
        const auto gpu = watcher->result();
        watcher->deleteLater();
        m_vramGb = gib(gpu.first);
        m_gpuName = gpu.second;
        emit hardwareChanged();
        emit modelsChanged();
    });
    watcher->setFuture(QtConcurrent::run(largestGpu));
}

QVariantMap LocalLlm::fit(double approxGb, int minRamGb, int comfortRamGb, int tier, const Hardware &hw,
                          bool gpuEngine)
{
    // Memory the model takes while it works: its weights plus about 1 GB for the conversation.
    const double needGb = approxGb + 1.0;
    const bool onGpu = gpuEngine && hw.vramGb >= needGb;
    QString fit;
    if (onGpu)
        fit = QStringLiteral("good");
    else if (hw.ramGb > 0 && (hw.ramGb + 0.5 < minRamGb || hw.ramGb - 3.0 < needGb))
        fit = QStringLiteral("tooBig"); // Windows and Dafin need their share too
    else if (hw.ramGb >= comfortRamGb && tier <= 3)
        fit = QStringLiteral("good"); // small enough to be quick on the processor
    else
        fit = QStringLiteral("slow");
    QString text;
    if (fit == QLatin1String("good"))
        text = onGpu ? QStringLiteral("Runs well on your graphics card") : QStringLiteral("Runs well on this PC");
    else if (fit == QLatin1String("slow"))
        text = QStringLiteral("Will be slow on this PC: answers can take a minute");
    else
        text = QStringLiteral("Too big for this PC (needs about %1 GB of RAM)").arg(minRamGb);
    return {{QStringLiteral("fit"), fit},
            {QStringLiteral("text"), text},
            {QStringLiteral("needGb"), needGb},
            {QStringLiteral("onGpu"), onGpu}};
}

QString LocalLlm::pickRecommended(const QVariantList &rows)
{
    // The largest model that runs well; else the smallest one that runs at all.
    QString best;
    int bestTier = -1;
    QString smallest;
    int smallestTier = 1000;
    for (const QVariant &v : rows) {
        const QVariantMap row = v.toMap();
        const QString fit = row.value(QStringLiteral("fit")).toString();
        const int tier = row.value(QStringLiteral("tier")).toInt();
        if (fit == QLatin1String("good") && tier > bestTier && tier <= 4) {
            best = row.value(QStringLiteral("id")).toString();
            bestTier = tier;
        }
        if (fit != QLatin1String("tooBig") && tier < smallestTier) {
            smallest = row.value(QStringLiteral("id")).toString();
            smallestTier = tier;
        }
    }
    return best.isEmpty() ? smallest : best;
}

QVariantMap LocalLlm::fitFor(const QString &id) const
{
    const auto *a = modelAddon(id);
    if (!a)
        return {};
    const QJsonObject info = a->catalogEntry.value(QStringLiteral("localAi")).toObject();
    return fit(info.value(QStringLiteral("approxGb")).toDouble(), info.value(QStringLiteral("minRamGb")).toInt(),
               info.value(QStringLiteral("comfortRamGb")).toInt(), info.value(QStringLiteral("tier")).toInt(),
               Hardware{m_ramGb, m_vramGb}, gpuEngineAvailable() && useGpu());
}

QVariantList LocalLlm::models() const
{
    QVariantList rows;
    const QString active = activeModel();
    for (const drift::addon::direct::Addon &a : drift::addon::direct::addons()) {
        if (a.kind != QLatin1String(kModelKind))
            continue;
        const QJsonObject info = a.catalogEntry.value(QStringLiteral("localAi")).toObject();
        QVariantMap row = info.toVariantMap();
        const QVariantMap f = fitFor(a.id);
        row.insert(QStringLiteral("id"), a.id);
        if (!row.contains(QStringLiteral("name")))
            row.insert(QStringLiteral("name"), a.name);
        row.insert(QStringLiteral("sizeBytes"), double(a.downloadSize()));
        row.insert(QStringLiteral("installed"), drift::addon::installedAddon(a.id) != nullptr);
        row.insert(QStringLiteral("fit"), f.value(QStringLiteral("fit")));
        row.insert(QStringLiteral("fitText"), f.value(QStringLiteral("text")));
        row.insert(QStringLiteral("active"), a.id == active);
        rows.append(row);
    }
    const QString recommended = pickRecommended(rows);
    for (QVariant &v : rows) {
        QVariantMap row = v.toMap();
        row.insert(QStringLiteral("recommended"), row.value(QStringLiteral("id")).toString() == recommended);
        v = row;
    }
    return rows;
}

QString LocalLlm::recommendedId() const
{
    return pickRecommended(models());
}

QString LocalLlm::activeModel() const
{
    const QString saved = QSettings().value(settingKey("model")).toString();
    if (!saved.isEmpty() && drift::addon::installedAddon(saved))
        return saved;
    // The largest installed model that runs well, else the smallest installed one.
    QString pick;
    int pickTier = -1;
    QString smallest;
    int smallestTier = 1000;
    for (const drift::addon::direct::Addon &a : drift::addon::direct::addons()) {
        if (a.kind != QLatin1String(kModelKind) || !drift::addon::installedAddon(a.id))
            continue;
        const int tier = a.catalogEntry.value(QStringLiteral("localAi")).toObject().value(QStringLiteral("tier")).toInt();
        if (fitFor(a.id).value(QStringLiteral("fit")).toString() == QLatin1String("good") && tier > pickTier) {
            pick = a.id;
            pickTier = tier;
        }
        if (tier < smallestTier) {
            smallest = a.id;
            smallestTier = tier;
        }
    }
    return pick.isEmpty() ? smallest : pick;
}

void LocalLlm::setActiveModel(const QString &id)
{
    if (id == QSettings().value(settingKey("model")).toString())
        return;
    QSettings().setValue(settingKey("model"), id);
    if (m_state != QLatin1String("off"))
        stop(); // the next request starts the new model
    emit modelsChanged();
}

bool LocalLlm::anyModelInstalled() const
{
    for (const drift::addon::direct::Addon &a : drift::addon::direct::addons()) {
        if (a.kind == QLatin1String(kModelKind) && drift::addon::installedAddon(a.id))
            return true;
    }
    return false;
}

bool LocalLlm::available() const
{
    return !lowSpecOn() && anyModelInstalled() && !enginePath().isEmpty();
}

bool LocalLlm::useGpu() const
{
    return QSettings().value(settingKey("useGpu"), true).toBool();
}

void LocalLlm::setUseGpu(bool use)
{
    if (use == useGpu())
        return;
    QSettings().setValue(settingKey("useGpu"), use);
    if (m_state != QLatin1String("off"))
        stop();
    emit modelsChanged();
}

bool LocalLlm::addChatShortcut() const
{
    return QSettings().value(settingKey("chatShortcut"), true).toBool();
}

void LocalLlm::setAddChatShortcut(bool add)
{
    if (add == addChatShortcut())
        return;
    QSettings().setValue(settingKey("chatShortcut"), add);
    emit modelsChanged();
}

bool LocalLlm::gpuEngineAvailable() const
{
    return drift::addon::direct::find(QLatin1String(kGpuEngine)) != nullptr;
}

// ---- Install ----------------------------------------------------------------------------------

// ---- Where models are installed ----------------------------------------------------------------

QString LocalLlm::modelFolder() const
{
    const QString folder = QSettings().value(settingKey("modelFolder")).toString();
    return QDir::isAbsolutePath(folder) ? QDir::cleanPath(folder) : QString();
}

QString LocalLlm::modelFolderShown() const
{
    const QString folder = modelFolder();
    return QDir::toNativeSeparators(folder.isEmpty() ? drift::addon::addonsDir() : folder);
}

QString LocalLlm::defaultFolderShown() const
{
    return QDir::toNativeSeparators(drift::addon::addonsDir());
}

double LocalLlm::freeGbIn(const QString &folder) const
{
    const QString trimmed = folder.trimmed();
    // The folder may not exist yet (it is made when the download starts): ask its nearest parent.
    // (QDir::cdUp() refuses to move to a parent that is missing too, so walk the path itself.)
    QString path = QFileInfo(trimmed.isEmpty() ? drift::addon::addonsDir()
                                               : QDir::cleanPath(QDir::fromNativeSeparators(trimmed)))
                       .absoluteFilePath();
    while (!QFileInfo::exists(path)) {
        const QString parent = QFileInfo(path).absolutePath();
        if (parent == path)
            break;
        path = parent;
    }
    const QStorageInfo disk(path);
    return disk.isValid() ? double(disk.bytesAvailable()) / (1024.0 * 1024.0 * 1024.0) : 0.0;
}

double LocalLlm::modelFolderFreeGb() const
{
    return freeGbIn(modelFolder());
}

double LocalLlm::spaceLeftAfter(const QString &id) const
{
    const drift::addon::direct::Addon *a = modelAddon(id);
    // The download and the finished file are on the disk together only for a moment (the file is
    // renamed into place), so the model's own size, plus a little for the checksum files, is enough.
    const double need = a ? double(a->downloadSize()) * 1.02 / (1024.0 * 1024.0 * 1024.0) : 0.0;
    return modelFolderFreeGb() - need;
}

QString LocalLlm::setModelFolder(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty()) {
        QSettings().remove(settingKey("modelFolder"));
        emit modelFolderChanged();
        return {};
    }
    const QString folder = QDir::cleanPath(QDir::fromNativeSeparators(trimmed));
    if (!QDir::isAbsolutePath(folder))
        return tr("Pick a full folder path, such as D:/AI or /mnt/ssd2.");
    const QFileInfo info(folder);
    if (info.exists() && !info.isDir())
        return tr("That is a file, not a folder.");
    if (!QDir().mkpath(folder))
        return tr("Dafin cannot create that folder. Is the drive connected?");
    // A real write, since a read-only drive or a folder without permission only shows when writing.
    QFile probe(QDir(folder).filePath(QStringLiteral(".dafin-write-test")));
    if (!probe.open(QIODevice::WriteOnly))
        return tr("Dafin cannot write to that folder. Pick another one.");
    probe.close();
    probe.remove();
    QSettings().setValue(settingKey("modelFolder"), folder);
    emit modelFolderChanged();
    return {};
}

// Points a model that is about to download at the chosen folder. A model that is already installed
// (a re-download) stays where it is, so no copy is left behind in the old place.
static void applyModelFolder(const QString &folder, const QString &id)
{
    if (drift::addon::installedAddon(id))
        return;
    drift::addon::setAddonInstallDir(
        id, folder.isEmpty() ? QString() : QDir(folder).filePath(QStringLiteral("Dafin AI models/") + id));
}

void LocalLlm::install(const QString &id)
{
    if (!m_addons || !modelAddon(id))
        return;
    if (spaceLeftAfter(id) < 0) {
        setState(QStringLiteral("error"),
                 tr("Not enough free space in %1 for this model. Pick another folder under Install models in.")
                     .arg(modelFolderShown()));
        return;
    }
    applyModelFolder(modelFolder(), id);
    QStringList ids;
    // The graphics-card engine when the card can hold the model; it also runs on the processor.
    const bool gpu = useGpu() && gpuEngineAvailable() && fitFor(id).value(QStringLiteral("onGpu")).toBool()
                     && !drift::addon::installedAddon(QLatin1String(kGpuEngine));
    if (gpu)
        ids.append(QLatin1String(kGpuEngine));
    ids.append(id);
    m_addons->installMany(ids);
}

QString LocalLlm::installIn(const QString &id, const QString &folder)
{
    if (!m_addons || !modelAddon(id))
        return tr("This model cannot be installed here.");
    // "" puts it in Dafin's own folder; anything else is checked with a real write before use.
    if (const QString why = setModelFolder(folder); !why.isEmpty())
        return why;
    if (spaceLeftAfter(id) < 0)
        return tr("Not enough free space in %1 for this model. Pick another folder.").arg(modelFolderShown());
    install(id);
    return {};
}

void LocalLlm::uninstall(const QString &id)
{
    if (!m_addons)
        return;
    if (id == activeModel())
        stop();
    m_addons->uninstall(id);
    emit modelsChanged();
}

// ---- Server -----------------------------------------------------------------------------------

QString LocalLlm::enginePath() const
{
    QStringList ids;
    if (useGpu())
        ids.append(QLatin1String(kGpuEngine));
    ids.append(QLatin1String(kCpuEngine));
    for (const QString &id : ids) {
        const QString exe = findServerIn(firstInstalledRoot(id));
        if (!exe.isEmpty())
            return exe;
    }
    // Any other engine add-on (Drift's store pack), then one the user installed themselves.
    for (const QString &root : drift::addon::addonRootsForKind(QLatin1String(kEngineKind)))
        if (const QString exe = findServerIn(root); !exe.isEmpty())
            return exe;
    for (const QString &root : drift::addon::addonRootsForKind(QStringLiteral("llama-runtime")))
        if (const QString exe = findServerIn(root); !exe.isEmpty())
            return exe;
    return QStandardPaths::findExecutable(QStringLiteral("llama-server"));
}

QString LocalLlm::modelPath(const QString &id) const
{
    const QString root = firstInstalledRoot(id);
    if (root.isEmpty())
        return {};
    QStringList found;
    QDirIterator it(root, {QStringLiteral("*.gguf")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        if (!path.contains(QLatin1String("mmproj"), Qt::CaseInsensitive))
            found.append(path);
    }
    std::sort(found.begin(), found.end()); // a split model starts with part 00001
    return found.value(0);
}

QStringList LocalLlm::serverArguments(const QString &model, int port) const
{
    const int context = contextSize();
    // Leaves a core for Windows and the editor, so the computer stays usable while the model works.
    const int threads = qMax(2, QThread::idealThreadCount() / 2 - 1);
    return {QStringLiteral("-m"), model,
            QStringLiteral("--host"), QStringLiteral("127.0.0.1"),
            QStringLiteral("--port"), QString::number(port),
            QStringLiteral("-c"), QString::number(context),
            QStringLiteral("-np"), QStringLiteral("1"),
            QStringLiteral("-t"), QString::number(threads),
            QStringLiteral("--jinja"),
            QStringLiteral("--alias"), QString::fromLatin1(kServedName)};
}

int LocalLlm::contextFor(double ramGb, bool onGpu)
{
    if (ramGb >= 16.0 || onGpu)
        return 32768;
    if (ramGb >= 7.0)
        return 16384;
    return 8192;
}

int LocalLlm::contextSize() const
{
    return contextFor(m_ramGb, m_onGpu);
}

bool LocalLlm::wantsLightKnowledge() const
{
    const auto *a = modelAddon(activeModel());
    const int tier = a ? a->catalogEntry.value(QStringLiteral("localAi")).toObject().value(QStringLiteral("tier")).toInt() : 1;
    return tier <= 2 || contextFor(m_ramGb, false) <= 8192;
}

QString LocalLlm::baseUrl() const
{
    return m_port > 0 ? QStringLiteral("http://127.0.0.1:%1/v1").arg(m_port) : QString();
}

void LocalLlm::setState(const QString &state, const QString &text)
{
    if (state == m_state && text == m_statusText)
        return;
    m_state = state;
    m_statusText = text;
    emit stateChanged();
}

void LocalLlm::touch()
{
    m_idle.start();
}

void LocalLlm::ensureRunning(const std::function<void(bool, const QString &)> &done)
{
    touch();
    if (m_state == QLatin1String("ready")) {
        done(true, {});
        return;
    }
    m_waiting.append(done);
    if (m_state != QLatin1String("starting"))
        launch(useGpu());
}

void LocalLlm::start()
{
    ensureRunning([](bool, const QString &) {});
}

void LocalLlm::launch(bool allowGpu)
{
#if !QT_CONFIG(process)
    Q_UNUSED(allowGpu)
    finishStart(false, tr("Local AI is not available on this device."));
#else
    if (lowSpecOn()) {
        finishStart(false, tr("Local AI is off in compatibility (low-spec) mode."));
        return;
    }
    const QString id = activeModel();
    const QString model = modelPath(id);
    if (model.isEmpty()) {
        // A model installed on another drive stays recorded when that drive is not connected.
        if (!id.isEmpty() && drift::addon::installedAddon(id))
            finishStart(false, tr("The local AI model was not found in %1. Connect the drive it was installed on, "
                                  "or install it again from the AI tab › Local AI chat.")
                                   .arg(QDir::toNativeSeparators(drift::addon::addonInstallDir(id))));
        else
            finishStart(false, tr("No local AI model is installed. Pick one in the AI tab › Local AI chat."));
        return;
    }
    QString exe;
    if (allowGpu)
        exe = enginePath();
    else
        exe = findServerIn(firstInstalledRoot(QLatin1String(kCpuEngine)));
    if (exe.isEmpty()) {
        finishStart(false, allowGpu ? tr("The local AI engine is not installed. Install a model again from the AI tab.")
                                    : tr("The graphics-card engine could not start, and the processor engine is not "
                                         "installed. Install \"Local AI engine — processor (CPU)\" from Extras."));
        return;
    }
    m_onGpu = exe.contains(QLatin1String("/llama/vulkan/")) || exe.contains(QLatin1String("\\llama\\vulkan\\"));

    // A free port on this computer only.
    {
        QTcpServer probe;
        if (!probe.listen(QHostAddress::LocalHost, 0)) {
            finishStart(false, tr("Could not find a free port for the local AI."));
            return;
        }
        m_port = probe.serverPort();
    }
#if defined(Q_OS_UNIX)
    QFile::setPermissions(exe, QFile::permissions(exe) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
#endif

    if (m_process) {
        m_process->disconnect(this);
        m_process->kill();
        m_process->deleteLater();
    }
    m_process = new QProcess(this);
    m_process->setProgram(exe);
    m_process->setArguments(serverArguments(model, m_port));
    m_process->setWorkingDirectory(QFileInfo(exe).absolutePath());
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
#if defined(Q_OS_LINUX)
    const QString libs = QFileInfo(exe).absolutePath();
    env.insert(QStringLiteral("LD_LIBRARY_PATH"),
               env.value(QStringLiteral("LD_LIBRARY_PATH")).isEmpty() ? libs : libs + QLatin1Char(':') + env.value(QStringLiteral("LD_LIBRARY_PATH")));
#endif
    m_process->setProcessEnvironment(env);
#if defined(Q_OS_WIN)
    // The editor and the desktop go first when the model and they want the processor at once.
    m_process->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) {
        args->flags |= BELOW_NORMAL_PRIORITY_CLASS;
    });
#endif
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_stderrTail.clear();
    connect(m_process, &QProcess::readyRead, this, [this] {
        m_stderrTail = (m_stderrTail + QString::fromLocal8Bit(m_process->readAll())).right(2000);
    });
    connect(m_process, &QProcess::finished, this, [this, allowGpu](int code, QProcess::ExitStatus) {
        const bool wasStarting = m_state == QLatin1String("starting");
        m_health.stop();
        m_port = 0;
        if (wasStarting && allowGpu && m_onGpu) {
            // The graphics-card engine did not come up (no Vulkan driver, out of memory): the processor.
            launch(false);
            return;
        }
        if (wasStarting) {
            const QStringList lines = m_stderrTail.trimmed().split(QLatin1Char('\n'));
            finishStart(false, tr("The local AI stopped while loading (code %1). %2")
                                   .arg(code)
                                   .arg(lines.isEmpty() ? QString() : lines.last().trimmed().left(200)));
        } else if (m_state == QLatin1String("ready")) {
            setState(QStringLiteral("off"), tr("The local AI stopped."));
        }
    });
    m_startedAt = QDateTime::currentMSecsSinceEpoch();
    setState(QStringLiteral("starting"),
             m_onGpu ? tr("Loading the AI model onto the graphics card…") : tr("Loading the AI model…"));
    m_process->start();
    m_health.start();
#endif
}

void LocalLlm::pollHealth()
{
    if (m_port <= 0 || m_state != QLatin1String("starting"))
        return;
    if (QDateTime::currentMSecsSinceEpoch() - m_startedAt > kStartTimeoutMs) {
        // Tell the waiting requests why first, then end the process (keeping the error shown).
        finishStart(false, tr("The local AI took too long to load. Try a smaller model."));
        killServer();
        return;
    }
    QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:%1/health").arg(m_port)));
    request.setTransferTimeout(2000);
    QNetworkReply *reply = m_nam->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 200 && m_state == QLatin1String("starting")) {
            m_health.stop();
            finishStart(true, {});
        }
    });
}

void LocalLlm::finishStart(bool ok, const QString &error)
{
    m_health.stop();
    if (ok)
        setState(QStringLiteral("ready"), m_onGpu ? tr("Running on the graphics card") : tr("Running on the processor"));
    else
        setState(QStringLiteral("error"), error);
    const auto waiting = m_waiting;
    m_waiting.clear();
    for (const auto &done : waiting)
        done(ok, error);
    if (ok)
        touch();
}

void LocalLlm::stop()
{
    killServer();
    if (!m_waiting.isEmpty())
        finishStart(false, tr("Stopped"));
    setState(QStringLiteral("off"), QString());
}

void LocalLlm::killServer()
{
    m_health.stop();
    m_idle.stop();
    m_keepAlive = false;
#if QT_CONFIG(process)
    if (m_process) {
        m_process->disconnect(this);
        m_process->terminate();
        if (!m_process->waitForFinished(3000))
            m_process->kill();
        m_process->deleteLater();
        m_process = nullptr;
    }
#endif
    m_port = 0;
}

void LocalLlm::openChat()
{
    ensureRunning([this](bool ok, const QString &) {
        if (!ok || m_port <= 0)
            return;
        m_keepAlive = true; // the browser may be chatting with it; it stops when Dafin closes
        QDesktopServices::openUrl(QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(m_port)));
    });
}

// ---- Qwen Chat shortcut -----------------------------------------------------------------------

QString LocalLlm::shortcutPath() const
{
    const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
#if defined(Q_OS_WIN)
    return QDir(desktop).filePath(QStringLiteral("Qwen Chat.lnk"));
#else
    return QDir(desktop).filePath(QStringLiteral("qwen-chat.desktop"));
#endif
}

QString LocalLlm::appMenuShortcutPath() const
{
#if defined(Q_OS_WIN)
    return QDir(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation))
        .filePath(QStringLiteral("Qwen Chat.lnk"));
#else
    return QDir(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation))
        .filePath(QStringLiteral("qwen-chat.desktop"));
#endif
}

bool LocalLlm::chatShortcutExists() const
{
    return QFileInfo::exists(shortcutPath()) || QFileInfo::exists(appMenuShortcutPath());
}

bool LocalLlm::createChatShortcut()
{
    QString exe = QCoreApplication::applicationFilePath();
#if defined(Q_OS_LINUX)
    // An AppImage runs from a temporary mount; the shortcut must start the AppImage itself.
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    if (!appImage.isEmpty())
        exe = appImage;
#endif
    bool ok = false;
#if defined(Q_OS_WIN)
    const auto quoted = [](QString s) { return QStringLiteral("'") + s.replace(QLatin1Char('\''), QStringLiteral("''")) + QStringLiteral("'"); };
    for (const QString &path : {shortcutPath(), appMenuShortcutPath()}) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        const QString script =
            QStringLiteral("$s=(New-Object -ComObject WScript.Shell).CreateShortcut(%1);"
                           "$s.TargetPath=%2;$s.Arguments='--ai-chat';$s.IconLocation=%3;"
                           "$s.Description='Chat with Qwen on this computer (no editing in Dafin from there)';$s.Save()")
                .arg(quoted(QDir::toNativeSeparators(path)), quoted(QDir::toNativeSeparators(exe)),
                     quoted(QDir::toNativeSeparators(exe) + QStringLiteral(",0")));
        QProcess ps;
        ps.start(QStringLiteral("powershell"), {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                                                QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                                                QStringLiteral("-Command"), script});
        ok = (ps.waitForFinished(15000) && ps.exitCode() == 0) || ok;
    }
#elif defined(Q_OS_LINUX)
    const QString iconPath = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                                 .filePath(QStringLiteral("qwen-chat.png"));
    QDir().mkpath(QFileInfo(iconPath).absolutePath());
    QIcon(QStringLiteral(":/app/drift.png")).pixmap(256, 256).save(iconPath);
    const QString entry = QStringLiteral(
                              "[Desktop Entry]\nType=Application\nName=Qwen Chat\n"
                              "Comment=Chat with Qwen on this computer (no editing in Dafin from there)\n"
                              "Exec=\"%1\" --ai-chat\nIcon=%2\nTerminal=false\nCategories=Utility;\n")
                              .arg(exe, iconPath);
    for (const QString &path : {shortcutPath(), appMenuShortcutPath()}) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(entry.toUtf8()) > 0) {
            file.close();
            file.setPermissions(file.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);
            ok = true;
        }
    }
#endif
    emit modelsChanged();
    return ok;
}

void LocalLlm::removeChatShortcut()
{
    QFile::remove(shortcutPath());
    QFile::remove(appMenuShortcutPath());
    emit modelsChanged();
}

// ---- Other local servers (Ollama, LM Studio) --------------------------------------------------

QVariantList LocalLlm::parseOllamaTags(const QByteArray &json)
{
    QVariantList out;
    for (const QJsonValue &v : QJsonDocument::fromJson(json).object().value(QStringLiteral("models")).toArray()) {
        const QString name = v.toObject().value(QStringLiteral("name")).toString();
        if (!name.isEmpty() && !name.contains(QLatin1String("embed"), Qt::CaseInsensitive))
            out.append(name);
    }
    return out;
}

QVariantList LocalLlm::parseOpenAiModels(const QByteArray &json)
{
    QVariantList out;
    for (const QJsonValue &v : QJsonDocument::fromJson(json).object().value(QStringLiteral("data")).toArray()) {
        const QString id = v.toObject().value(QStringLiteral("id")).toString();
        if (!id.isEmpty() && !id.contains(QLatin1String("embed"), Qt::CaseInsensitive))
            out.append(id);
    }
    return out;
}

void LocalLlm::detectServers()
{
    if (m_detecting > 0)
        return;
    m_external.clear();
    struct Probe
    {
        QString id, name, listUrl, baseUrl;
        bool ollama;
    };
    const QList<Probe> probes{
        {QStringLiteral("ollama"), QStringLiteral("Ollama"), QStringLiteral("http://127.0.0.1:11434/api/tags"),
         QStringLiteral("http://127.0.0.1:11434/v1"), true},
        {QStringLiteral("lmstudio"), QStringLiteral("LM Studio"), QStringLiteral("http://127.0.0.1:1234/v1/models"),
         QStringLiteral("http://127.0.0.1:1234/v1"), false},
    };
    m_detecting = probes.size();
    emit externalChanged();
    for (const Probe &probe : probes) {
        QNetworkRequest request{QUrl(probe.listUrl)};
        request.setTransferTimeout(2500);
        QNetworkReply *reply = m_nam->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply, probe] {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError) {
                const QByteArray body = reply->readAll();
                const QVariantList models = probe.ollama ? parseOllamaTags(body) : parseOpenAiModels(body);
                m_external.append(QVariantMap{{QStringLiteral("id"), probe.id},
                                              {QStringLiteral("name"), probe.name},
                                              {QStringLiteral("baseUrl"), probe.baseUrl},
                                              {QStringLiteral("models"), models}});
            }
            --m_detecting;
            emit externalChanged();
        });
    }
}

// ---- Model updates ----------------------------------------------------------------------------

namespace {
// The model list as it is on GitHub (dafin-edition): new models reach users without a release.
constexpr char kModelListUrl[] =
    "https://raw.githubusercontent.com/laur23212/Dafin/dafin-edition/resources/localai/models.json";
}

QString LocalLlm::updateCheck() const
{
    const QString mode = QSettings().value(settingKey("updateCheck"), QStringLiteral("start")).toString();
    return mode == QLatin1String("weekly") || mode == QLatin1String("never") ? mode : QStringLiteral("start");
}

void LocalLlm::setUpdateCheck(const QString &mode)
{
    if (mode == updateCheck())
        return;
    QSettings().setValue(settingKey("updateCheck"), mode);
    emit updatesChanged();
}

bool LocalLlm::askBeforeDownload() const
{
    return QSettings().value(settingKey("askBeforeDownload"), true).toBool();
}

void LocalLlm::setAskBeforeDownload(bool ask)
{
    if (ask == askBeforeDownload())
        return;
    QSettings().setValue(settingKey("askBeforeDownload"), ask);
    emit updatesChanged();
}

QString LocalLlm::lastCheckText() const
{
    const QDateTime last = QSettings().value(settingKey("lastCheck")).toDateTime();
    if (!last.isValid())
        return tr("Not checked yet");
    return tr("Last checked %1").arg(QLocale().toString(last, QLocale::ShortFormat));
}

void LocalLlm::maybeCheckAtStart()
{
    const QString mode = updateCheck();
    if (mode == QLatin1String("never"))
        return;
    const QDateTime last = QSettings().value(settingKey("lastCheck")).toDateTime();
    const qint64 hours = last.isValid() ? last.secsTo(QDateTime::currentDateTime()) / 3600 : 1000000;
    if (hours >= (mode == QLatin1String("weekly") ? 7 * 24 : 20))
        checkForUpdates(false);
    else
        computePending(false); // an update found earlier and not yet taken still shows in the bell
}

QVariantMap LocalLlm::findUpgrade(const QVariantMap &current, const QVariantList &rows, const QStringList &skipped)
{
    const int tier = current.value(QStringLiteral("tier")).toInt();
    const int generation = current.value(QStringLiteral("generation")).toInt();
    QVariantMap best;
    for (const QVariant &v : rows) {
        const QVariantMap row = v.toMap();
        const QString id = row.value(QStringLiteral("id")).toString();
        if (row.value(QStringLiteral("tier")).toInt() != tier || row.value(QStringLiteral("installed")).toBool()
            || skipped.contains(id) || row.value(QStringLiteral("fit")).toString() == QLatin1String("tooBig")
            || row.value(QStringLiteral("generation")).toInt() <= generation)
            continue;
        if (best.isEmpty() || row.value(QStringLiteral("generation")).toInt() > best.value(QStringLiteral("generation")).toInt())
            best = row;
    }
    return best;
}

void LocalLlm::computePending(bool announce)
{
    QVariantMap next;
    const QString active = activeModel();
    if (!active.isEmpty() && m_updatingTo.isEmpty()) {
        const QVariantList rows = models();
        QVariantMap current;
        for (const QVariant &v : rows) {
            if (v.toMap().value(QStringLiteral("id")).toString() == active)
                current = v.toMap();
        }
        const QStringList skipped = QSettings().value(settingKey("skipped")).toStringList();
        const QVariantMap up = current.isEmpty() ? QVariantMap() : findUpgrade(current, rows, skipped);
        if (!up.isEmpty()) {
            next = {{QStringLiteral("id"), up.value(QStringLiteral("id"))},
                    {QStringLiteral("name"), up.value(QStringLiteral("name"))},
                    {QStringLiteral("fromId"), active},
                    {QStringLiteral("fromName"), current.value(QStringLiteral("name"))},
                    {QStringLiteral("sizeBytes"), up.value(QStringLiteral("sizeBytes"))},
                    {QStringLiteral("use"), up.value(QStringLiteral("use"))},
                    {QStringLiteral("fit"), up.value(QStringLiteral("fit"))},
                    {QStringLiteral("fitText"), up.value(QStringLiteral("fitText"))}};
        }
    }
    const bool isNew = !next.isEmpty() && next.value(QStringLiteral("id")) != m_pending.value(QStringLiteral("id"));
    m_pending = next;
    emit updatesChanged();
    if (!isNew || !announce)
        return;
    if (!askBeforeDownload() && next.value(QStringLiteral("fit")).toString() == QLatin1String("good")) {
        applyUpdate();
        emit updateMessage(QStringLiteral("success"),
                           tr("Downloading %1, a newer AI model for this PC.").arg(next.value(QStringLiteral("name")).toString()));
        return;
    }
    emit updateFound(next);
}

void LocalLlm::checkForUpdates(bool manual)
{
    if (m_checking)
        return;
    m_checking = true;
    m_checkManual = manual;
    emit updatesChanged();
    QNetworkRequest request{QUrl(QString::fromLatin1(kModelListUrl))};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setRawHeader("User-Agent", QByteArray("Dafin/") + QCoreApplication::applicationVersion().toUtf8());
    request.setTransferTimeout(20000);
    QNetworkReply *reply = m_nam->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_checking = false;
        const bool manual = m_checkManual;
        QString error;
        QJsonObject list;
        if (reply->error() == QNetworkReply::NoError)
            list = drift::addon::direct::parseModelList(reply->readAll(), &error);
        else
            error = tr("Could not reach GitHub: %1").arg(reply->errorString());
        if (list.isEmpty()) {
            emit updatesChanged();
            if (manual)
                emit updateMessage(QStringLiteral("error"), tr("Could not check for AI model updates. %1").arg(error));
            return;
        }
        QSettings().setValue(settingKey("lastCheck"), QDateTime::currentDateTime());
        // Kept for the next start (a newer engine in it is used from then on).
        QDir().mkpath(QFileInfo(drift::addon::direct::modelListCachePath()).absolutePath());
        QFile cache(drift::addon::direct::modelListCachePath());
        if (cache.open(QIODevice::WriteOnly | QIODevice::Truncate))
            cache.write(QJsonDocument(list).toJson());
        if (!drift::addon::direct::addModelsFrom(list).isEmpty() && m_addons)
            m_addons->reloadDirect();
        m_dismissed = false;
        computePending(true);
        if (manual && m_pending.isEmpty())
            emit updateMessage(QStringLiteral("info"), anyModelInstalled()
                                                           ? tr("Your AI model is the newest one for this PC.")
                                                           : tr("The list of AI models is up to date."));
        emit modelsChanged();
    });
}

void LocalLlm::applyUpdate()
{
    if (m_pending.isEmpty() || !m_addons)
        return;
    m_updatingTo = m_pending.value(QStringLiteral("id")).toString();
    m_updatingFrom = m_pending.value(QStringLiteral("fromId")).toString();
    m_pending.clear();
    emit updatesChanged();
    // A newer engine (from the list read at start) comes along with the model.
    QStringList ids;
    for (const char *engine : {kGpuEngine, kCpuEngine}) {
        const QVariantMap row = m_addons->entry(QLatin1String(engine));
        if (row.value(QStringLiteral("state")).toString() == QLatin1String("update-available"))
            ids.append(QLatin1String(engine));
    }
    if (!ids.isEmpty())
        m_addons->installMany(ids);
    install(m_updatingTo);
}

void LocalLlm::finishUpdate(const QString &newId)
{
    const QString oldId = m_updatingFrom;
    m_updatingTo.clear();
    m_updatingFrom.clear();
    const auto nameOf = [this](const QString &id) {
        for (const QVariant &v : models()) {
            if (v.toMap().value(QStringLiteral("id")).toString() == id)
                return v.toMap().value(QStringLiteral("name")).toString();
        }
        return id;
    };
    // The old model stays in use until the new one has started once.
    setActiveModel(newId);
    ensureRunning([this, newId, oldId, nameOf](bool ok, const QString &error) {
        if (ok) {
            emit updateInstalled(nameOf(newId), oldId, nameOf(oldId));
            return;
        }
        setActiveModel(oldId);
        emit updateMessage(QStringLiteral("error"),
                           tr("%1 was downloaded but did not start (%2), so Dafin keeps using %3.")
                               .arg(nameOf(newId), error, nameOf(oldId)));
    });
}

void LocalLlm::skipUpdate()
{
    const QString id = m_pending.value(QStringLiteral("id")).toString();
    if (id.isEmpty())
        return;
    QStringList skipped = QSettings().value(settingKey("skipped")).toStringList();
    if (!skipped.contains(id))
        skipped.append(id);
    QSettings().setValue(settingKey("skipped"), skipped);
    m_pending.clear();
    emit updatesChanged();
}

void LocalLlm::dismissUpdate()
{
    m_dismissed = true;
    emit updatesChanged();
}

bool LocalLlm::introPending() const
{
    return !QSettings().value(settingKey("introShown"), false).toBool();
}

void LocalLlm::markIntroShown()
{
    QSettings().setValue(settingKey("introShown"), true);
}

} // namespace dafin::assistant

#include "moc_LocalLlm.cpp"
