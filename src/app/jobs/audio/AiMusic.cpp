#include "app/jobs/audio/AiMusic.h"

#include "engine/addons/AddonRegistry.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace dafin::music {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("AiMusic", text);
}

// The first file under `roots` whose name matches, searched in sorted order so the choice is stable.
QString findFile(const QStringList &roots, const QStringList &names)
{
    for (const QString &root : roots) {
        QStringList found;
        QDirIterator it(root, names, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            found.append(it.next());
        std::sort(found.begin(), found.end());
        if (!found.isEmpty())
            return found.first();
    }
    return {};
}

QString clockText(qint64 seconds)
{
    return QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

// How long YuE2's song will be, judged from the lyrics (it has no length setting): about five
// seconds a sung line, at least a minute.
int lyricSeconds(const QString &lyrics)
{
    int lines = 0;
    for (const QString &line : lyrics.split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        if (!t.isEmpty() && !t.startsWith(QLatin1Char('[')))
            ++lines;
    }
    return std::max(60, lines * 5);
}

} // namespace

const QList<ModelInfo> &models()
{
    static const QList<ModelInfo> list = [] {
        QList<ModelInfo> out;
        ModelInfo ace;
        ace.id = QStringLiteral("dafin.music.acestep15");
        ace.family = QStringLiteral("ace_step");
        ace.kind = QStringLiteral("music-acestep");
        ace.name = QStringLiteral("ACE-Step 1.5");
        ace.license = QStringLiteral("MIT");
        ace.instrumental = true;
        ace.chooseLength = true;
        ace.defaultSeconds = 60;
        ace.maxSeconds = 240;
        ace.minVramGb = 6;
        ace.goodVramGb = 12;
        ace.minRamGb = 12;
        ace.approxGb = 6.2;
        out.append(ace);

        ModelInfo heart;
        heart.id = QStringLiteral("dafin.music.heartmula");
        heart.family = QStringLiteral("heartmula");
        heart.kind = QStringLiteral("music-heartmula");
        heart.name = QStringLiteral("HeartMuLa");
        heart.license = QStringLiteral("Apache-2.0");
        heart.needsLyrics = true;
        heart.chooseLength = true;
        heart.defaultSeconds = 120;
        heart.maxSeconds = 300;
        heart.minVramGb = 8;
        heart.goodVramGb = 12;
        heart.minRamGb = 16;
        heart.approxGb = 7.7;
        out.append(heart);

        ModelInfo yue;
        yue.id = QStringLiteral("dafin.music.yue2");
        yue.family = QStringLiteral("yue2");
        yue.kind = QStringLiteral("music-yue2");
        yue.name = QStringLiteral("YuE2");
        yue.license = QStringLiteral("CC-BY-NC-4.0");
        yue.commercialUse = false;
        yue.needsLyrics = true;
        yue.minVramGb = 6;
        yue.goodVramGb = 10;
        yue.minRamGb = 12;
        yue.approxGb = 4.6;
        out.append(yue);
        return out;
    }();
    return list;
}

const ModelInfo *model(const QString &id)
{
    for (const ModelInfo &info : models()) {
        if (info.id == id)
            return &info;
    }
    return nullptr;
}

QString validate(const ModelInfo &info, const Request &request)
{
    const QString style = request.style.trimmed();
    const QString lyrics = request.lyrics.trimmed();
    if (style.isEmpty())
        return tr("Describe the music first: a genre, the mood, the instruments, a voice.");
    if (style.size() > 1000)
        return tr("The style description is too long; keep it under 1,000 characters.");
    if (lyrics.size() > 6000)
        return tr("The lyrics are too long; keep them under 6,000 characters (about a long song).");
    if (request.instrumental && !info.instrumental)
        return tr("%1 cannot make instrumentals. Use ACE-Step 1.5 for music without vocals.").arg(info.name);
    if (info.needsLyrics && lyrics.isEmpty())
        return tr("%1 needs lyrics. Write some, or use ACE-Step 1.5 for an instrumental.").arg(info.name);
    if (info.chooseLength && (request.seconds < 10 || request.seconds > info.maxSeconds))
        return tr("Pick a length between 10 seconds and %1 minutes.").arg(info.maxSeconds / 60);
    return {};
}

Placement placementFor(const ModelInfo &info, double vramGb, double ramGb, bool graphicsEngine, bool forceProcessor)
{
    // Unknown graphics memory (0) with the graphics build installed: try the card, with the memory saver.
    const bool onCard = graphicsEngine && !forceProcessor && (vramGb <= 0 || vramGb >= info.minVramGb);
    if (onCard)
        return vramGb >= info.goodVramGb ? Placement::GraphicsCard : Placement::GraphicsCardSaver;
    if (ramGb > 0 && ramGb < info.minRamGb)
        return Placement::TooBig;
    return Placement::Processor;
}

QString placementName(Placement placement)
{
    switch (placement) {
    case Placement::GraphicsCard:
        return QStringLiteral("gpu");
    case Placement::GraphicsCardSaver:
        return QStringLiteral("gpu-saver");
    case Placement::Processor:
        return QStringLiteral("cpu");
    case Placement::TooBig:
        break;
    }
    return QStringLiteral("too-big");
}

QStringList arguments(const ModelInfo &info, const Request &request, const QString &modelPath,
                      Placement placement, const QString &outPath, int threads)
{
    const bool onCard = placement == Placement::GraphicsCard || placement == Placement::GraphicsCardSaver;
    const bool saver = placement == Placement::GraphicsCardSaver;
    QStringList args{QStringLiteral("--task"), QStringLiteral("gen"),
                     QStringLiteral("--family"), info.family,
                     QStringLiteral("--model"), QDir::toNativeSeparators(modelPath),
                     QStringLiteral("--backend"), onCard ? QStringLiteral("vulkan") : QStringLiteral("cpu"),
                     QStringLiteral("--threads"), QString::number(std::max(1, threads)),
                     QStringLiteral("--seed"), QString::number(request.seed < 0 ? -1 : request.seed)};
    const QString style = request.style.simplified();
    const QString lyrics = request.lyrics.trimmed();
    if (info.family == QLatin1String("ace_step")) {
        // ACE-Step reads "[Instrumental]" as "no vocals"; with no lyrics it makes an instrumental too.
        args << QStringLiteral("--text") << style
             << QStringLiteral("--lyrics") << (request.instrumental || lyrics.isEmpty() ? QStringLiteral("[Instrumental]") : lyrics)
             << QStringLiteral("--duration-seconds") << QString::number(request.seconds);
        if (saver)
            args << QStringLiteral("--session-option") << QStringLiteral("ace_step.mem_saver=true");
    } else if (info.family == QLatin1String("heartmula")) {
        args << QStringLiteral("--lyrics") << lyrics
             << QStringLiteral("--request-option") << QStringLiteral("tags=") + style
             << QStringLiteral("--request-option") << QStringLiteral("duration_sec=%1").arg(request.seconds);
        // Past four minutes HeartMuLa makes the song in parts (audio.cpp's infinite mode).
        if (request.seconds > 240)
            args << QStringLiteral("--request-option") << QStringLiteral("infinite_mode=true");
        if (saver)
            args << QStringLiteral("--session-option") << QStringLiteral("heartmula.mem_saver=true");
    } else if (info.family == QLatin1String("yue2")) {
        args << QStringLiteral("--lyrics") << lyrics
             << QStringLiteral("--request-option") << QStringLiteral("style=") + style;
        if (saver)
            args << QStringLiteral("--session-option") << QStringLiteral("yue2.mem_saver=true");
    }
    args << QStringLiteral("--out") << QDir::toNativeSeparators(outPath) << QStringLiteral("--log");
    return args;
}

QString enginePath(bool *graphicsBuild)
{
#if defined(Q_OS_WIN)
    const QStringList names{QStringLiteral("audiocpp_cli.exe")};
#else
    const QStringList names{QStringLiteral("audiocpp_cli")};
#endif
    // The add-on unpacks into audiocpp/vulkan or audiocpp/cpu (DirectAddons.cpp, audioCppEngine).
    const auto isGraphics = [](const QString &path) {
        return QDir::fromNativeSeparators(path).toLower().contains(QLatin1String("vulkan"));
    };
    QString exe = qEnvironmentVariable("DAFIN_AUDIOCPP");
    if (exe.isEmpty() || !QFileInfo(exe).isFile()) {
        exe.clear();
        QStringList roots = drift::addon::addonRootsForKind(QStringLiteral("audiocpp"));
        // The graphics-card build first: it can also run on the processor.
        std::stable_sort(roots.begin(), roots.end(), [&](const QString &a, const QString &b) {
            return isGraphics(a) && !isGraphics(b);
        });
        exe = findFile(roots, names);
    }
    if (graphicsBuild)
        *graphicsBuild = !exe.isEmpty() && isGraphics(exe);
    return exe;
}

QString modelPathIn(const ModelInfo &info, const QStringList &roots)
{
    if (info.family == QLatin1String("ace_step"))
        return findFile(roots, {QStringLiteral("ace-step-1.5-*.gguf")});
    if (info.family == QLatin1String("heartmula"))
        return findFile(roots, {QStringLiteral("heartmula-*.gguf")});
    if (info.family == QLatin1String("yue2")) {
        const QString main = findFile(roots, {QStringLiteral("yue2-3b-q8_0.gguf")});
        if (main.isEmpty())
            return {};
        const QDir dir = QFileInfo(main).absoluteDir();
        for (const char *piece : {"yue2-vae-f16.gguf", "sidecars/yue2-model-config.json",
                                  "sidecars/yue2-generation-config.json", "sidecars/yue2-qwen.tiktoken",
                                  "sidecars/yue2-vae-config.json"}) {
            if (!QFileInfo::exists(dir.filePath(QLatin1String(piece))))
                return {};
        }
        return dir.absolutePath();
    }
    return {};
}

QString modelPath(const ModelInfo &info)
{
    return modelPathIn(info, drift::addon::addonRootsForKind(info.kind));
}

double estimateSeconds(const ModelInfo &info, const Request &request, Placement placement)
{
    const double length = info.chooseLength ? request.seconds : lyricSeconds(request.lyrics);
    double work = 0;
    if (info.family == QLatin1String("ace_step"))
        work = 25 + length * 0.3;
    else if (info.family == QLatin1String("heartmula"))
        work = 40 + length * 1.2;
    else
        work = 60 + length * 2.0; // YuE2 writes the score first
    if (placement == Placement::GraphicsCardSaver)
        work *= 1.3;
    else if (placement == Placement::Processor)
        work *= 12;
    return work;
}

QString statusFromLog(const QString &line)
{
    static const QRegularExpression ansi(QStringLiteral("\x1b\\[[0-9;]*[A-Za-z]"));
    QString text = QString(line).remove(ansi).trimmed();
    if (text.isEmpty() || !text.contains(QRegularExpression(QStringLiteral("[A-Za-z]{3}"))))
        return {};
    // ggml's own start-up chatter says nothing to a person.
    if (text.startsWith(QLatin1String("ggml_")) || text.startsWith(QLatin1String("load_backend")))
        return {};
    return text.size() > 110 ? text.left(107) + QStringLiteral("…") : text;
}

QString errorFromLog(const QString &tail, int exitCode)
{
    const QString lower = tail.toLower();
    if (lower.contains(QLatin1String("out of memory")) || lower.contains(QLatin1String("outofdevicememory"))
        || lower.contains(QLatin1String("failed to allocate")) || lower.contains(QLatin1String("bad_alloc")))
        return tr("The model ran out of memory. Try a shorter song, close other programs, or tick "
                  "\"Use the processor\" (much slower, but it uses the computer's memory).");
    if (lower.contains(QLatin1String("vulkan"))
        && (lower.contains(QLatin1String("no device")) || lower.contains(QLatin1String("incompatibledriver"))
            || lower.contains(QLatin1String("failed to initialize")) || lower.contains(QLatin1String("no vulkan"))))
        return tr("The graphics card could not be used (its driver may be too old). Update the graphics "
                  "driver, or tick \"Use the processor\".");
    QString last;
    const QStringList lines = tail.split(QLatin1Char('\n'));
    for (auto it = lines.crbegin(); it != lines.crend() && last.isEmpty(); ++it)
        last = statusFromLog(*it);
    return last.isEmpty() ? tr("The music engine stopped (code %1).").arg(exitCode)
                          : tr("The music engine stopped (code %1): %2").arg(exitCode).arg(last);
}

QString run(const QString &exe, const QStringList &args, const QString &outPath, double estimate,
            const std::function<void(double, const QString &)> &progress,
            const std::function<bool()> &cancelled)
{
    QFile::remove(outPath);
    QDir().mkpath(QFileInfo(outPath).absolutePath());
#if defined(Q_OS_UNIX)
    QFile::setPermissions(exe, QFile::permissions(exe) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
#endif
    QProcess process;
    process.setProgram(exe);
    process.setArguments(args);
    process.setWorkingDirectory(QFileInfo(exe).absolutePath());
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
#if defined(Q_OS_LINUX)
    // The release build keeps its ggml libraries beside the program.
    const QString libs = QFileInfo(exe).absolutePath();
    const QString old = env.value(QStringLiteral("LD_LIBRARY_PATH"));
    env.insert(QStringLiteral("LD_LIBRARY_PATH"), old.isEmpty() ? libs : libs + QLatin1Char(':') + old);
#endif
    process.setProcessEnvironment(env);
    process.setProcessChannelMode(QProcess::MergedChannels);
    qInfo("[aimusic] %s %s", qUtf8Printable(exe), qUtf8Printable(args.mid(0, 8).join(QLatin1Char(' '))));
    process.start();
    if (!process.waitForStarted(30000))
        return tr("The music engine could not start: %1").arg(process.errorString());

    QElapsedTimer clock;
    clock.start();
    QString tail;
    QString status = tr("Loading the model…");
    QByteArray pending;
    const auto readLines = [&] {
        pending += process.readAll();
        int newline = -1;
        while ((newline = pending.indexOf('\n')) >= 0) {
            const QString line = QString::fromLocal8Bit(pending.left(newline)).remove(QLatin1Char('\r'));
            pending.remove(0, newline + 1);
            tail = (tail + line + QLatin1Char('\n')).right(4000);
            if (const QString s = statusFromLog(line); !s.isEmpty())
                status = s;
        }
    };
    while (!process.waitForFinished(250)) {
        readLines();
        if (cancelled && cancelled()) {
            process.kill();
            process.waitForFinished(5000);
            QFile::remove(outPath);
            return QStringLiteral("cancelled");
        }
        if (process.state() == QProcess::NotRunning)
            break;
        const qint64 secs = clock.elapsed() / 1000;
        const double fraction = estimate > 0 ? std::min(0.95, double(secs) / estimate * 0.95) : 0.0;
        if (progress)
            progress(fraction, tr("%1 · %2").arg(clockText(secs), status));
    }
    readLines();
    tail += QString::fromLocal8Bit(pending);
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        qWarning("[aimusic] failed (%d): %s", process.exitCode(), qUtf8Printable(tail.right(600)));
        QFile::remove(outPath);
        return errorFromLog(tail, process.exitCode());
    }
    if (QFileInfo(outPath).size() < 1024) {
        qWarning("[aimusic] no output: %s", qUtf8Printable(tail.right(600)));
        QFile::remove(outPath);
        return tr("The music engine finished without writing a song. Try again, or try another model.");
    }
    if (progress)
        progress(1.0, tr("Done"));
    return {};
}

} // namespace dafin::music
