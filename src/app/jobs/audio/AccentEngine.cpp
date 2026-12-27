#include "app/jobs/audio/AccentEngine.h"

#include "app/jobs/audio/AccentIntonation.h"
#include "app/jobs/audio/AiMusic.h"
#include "engine/addons/AddonRegistry.h"
#include "engine/audio/dsp/FfmpegAudioFilter.h"
#include "engine/ml/speech/SpeechAudio.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <numeric>

namespace dafin::accent {

namespace {

// AuK's own words for this edit (its cookbook, 4.3). It was trained on these; don't reword them.
constexpr char kEditorInstruction[] =
    "Remove the regional accent while preserving the speaker's voice and content.";
// AuK learned on pieces of 1 to 35 s and Chatterbox listens to 30 s at once.
constexpr double kEditorPieceSeconds = 18.0;
constexpr double kMatcherPieceSeconds = 24.0;
constexpr double kPieceMinSeconds = 2.0;
// Chatterbox copies a voice from the first ten seconds it is given.
constexpr double kSampleSeconds = 10.0;
constexpr double kPhraseSeconds = 8.0;

QString tr(const char *text)
{
    return QCoreApplication::translate("AccentEngine", text);
}

QString findFile(const QStringList &roots, const QString &pattern)
{
    for (const QString &root : roots) {
        QStringList found;
        QDirIterator it(root, {pattern}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            found.append(it.next());
        std::sort(found.begin(), found.end());
        if (!found.isEmpty())
            return found.first();
    }
    return {};
}

// Loudness of each 20 ms of [from, to).
std::vector<double> frameLevels(const std::vector<float> &pcm, int rate, qint64 from, qint64 to)
{
    const qint64 frame = std::max(1, rate / 50);
    std::vector<double> out;
    for (qint64 at = from; at < to; at += frame) {
        const qint64 end = std::min(to, at + frame);
        double sum = 0;
        for (qint64 i = at; i < end; ++i)
            sum += double(pcm[size_t(i)]) * pcm[size_t(i)];
        out.push_back(std::sqrt(sum / double(end - at)));
    }
    return out;
}

// Quieter than this is a pause: a tenth of the loudest moment, and never less than a faint hiss.
double pauseLevel(const std::vector<double> &levels)
{
    const double loudest = levels.empty() ? 0.0 : *std::max_element(levels.begin(), levels.end());
    return std::max(0.0015, loudest * 0.1);
}

void fadeEnds(std::vector<float> &pcm, int rate)
{
    const size_t n = std::min<size_t>(size_t(rate / 200), pcm.size() / 2);
    for (size_t i = 0; i < n; ++i) {
        const float g = float(i) / float(n);
        pcm[i] *= g;
        pcm[pcm.size() - 1 - i] *= g;
    }
}

// Pitch kept, `factor` times as fast.
bool stretch(std::vector<float> &pcm, int rate, double factor, QString *error)
{
    if (pcm.empty() || std::abs(factor - 1.0) < 0.005)
        return true;
    drift::FfmpegAudioFilter tempo;
    std::vector<float> out;
    if (!tempo.open(rate, 1, QStringLiteral("atempo=%1").arg(std::clamp(factor, 0.5, 2.0), 0, 'f', 4), error)
        || !tempo.push(pcm.data(), int(pcm.size()), out, error) || !tempo.finish(out, error))
        return false;
    pcm = std::move(out);
    return true;
}

// Puts `made` at `from` in `whole`, exactly `length` samples, as loud as the recording was there.
void place(std::vector<float> &whole, std::vector<float> made, qint64 from, qint64 length, double level)
{
    made.resize(size_t(length), 0.0f);
    const double now = speechLevel(made, kRate);
    double gain = level > 0 && now > 0 ? std::clamp(level / now, 0.1, 16.0) : 1.0;
    float peak = 0;
    for (const float v : made)
        peak = std::max(peak, std::abs(v));
    if (peak * gain > 0.98)
        gain = 0.98 / peak;
    for (float &v : made)
        v = float(v * gain);
    fadeEnds(made, kRate);
    std::copy(made.begin(), made.end(), whole.begin() + std::ptrdiff_t(from));
}

QString statusLine(const QString &line)
{
    return dafin::music::statusFromLog(line);
}

QString errorFrom(const QString &tail, int code)
{
    const QString lower = tail.toLower();
    if (lower.contains(QLatin1String("out of memory")) || lower.contains(QLatin1String("outofdevicememory"))
        || lower.contains(QLatin1String("failed to allocate")) || lower.contains(QLatin1String("bad_alloc")))
        return tr("The accent model ran out of memory. Close other programs and try again.");
    if (lower.contains(QLatin1String("espeak")))
        return tr("The pronunciation add-on (eSpeak NG) is missing or damaged. Install it again from Extras.");
    if (lower.contains(QLatin1String("vulkan"))
        && (lower.contains(QLatin1String("no device")) || lower.contains(QLatin1String("incompatibledriver"))
            || lower.contains(QLatin1String("failed to initialize")) || lower.contains(QLatin1String("no vulkan"))))
        return tr("The graphics card could not be used. Updating its driver usually helps.");
    QString last;
    const QStringList lines = tail.split(QLatin1Char('\n'));
    for (auto it = lines.crbegin(); it != lines.crend() && last.isEmpty(); ++it)
        last = statusLine(*it);
    return last.isEmpty() ? tr("The accent engine stopped (code %1).").arg(code)
                          : tr("The accent engine stopped (code %1): %2").arg(code).arg(last);
}

// One run of audiocpp_cli over a whole batch: the model is loaded once and writes out/<id>.wav for
// each request. It works in the batch's own folder with relative names, so a user name with letters
// outside the system's code page (C:\Users\Laurențiu) never reaches the program inside the JSON.
QString runBatch(const Tools &tools, const QStringList &args, const QString &dir, const QStringList &ids,
                 const Progress &progress, const Cancelled &cancelled)
{
    const QFileInfo exe(tools.exe);
#if defined(Q_OS_UNIX)
    QFile::setPermissions(tools.exe,
                          QFile::permissions(tools.exe) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
#endif
    QProcess process;
    process.setProgram(exe.absoluteFilePath());
    process.setArguments(args);
    process.setWorkingDirectory(dir);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
#if defined(Q_OS_LINUX)
    const QString old = env.value(QStringLiteral("LD_LIBRARY_PATH"));
    env.insert(QStringLiteral("LD_LIBRARY_PATH"),
               old.isEmpty() ? exe.absolutePath() : exe.absolutePath() + QLatin1Char(':') + old);
#endif
    if (!tools.espeakLibrary.isEmpty()) {
        env.insert(QStringLiteral("AUDIOCPP_ESPEAK_LIBRARY"), QDir::toNativeSeparators(tools.espeakLibrary));
        if (!tools.espeakData.isEmpty())
            env.insert(QStringLiteral("AUDIOCPP_ESPEAK_DATA"), QDir::toNativeSeparators(tools.espeakData));
    }
    process.setProcessEnvironment(env);
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.start();
    if (!process.waitForStarted(30000))
        return tr("The accent engine could not start: %1").arg(process.errorString());

    const QDir out(QDir(dir).filePath(QStringLiteral("out")));
    QElapsedTimer clock;
    clock.start();
    QByteArray tail;
    int done = 0;
    double lastDoneAt = 0;
    while (!process.waitForFinished(200)) {
        tail = (tail + process.readAll()).right(6000);
        if (cancelled && cancelled()) {
            process.kill();
            process.waitForFinished(5000);
            return QStringLiteral("cancelled");
        }
        if (process.state() == QProcess::NotRunning)
            break;
        while (done < ids.size() && QFileInfo::exists(out.filePath(ids.at(done) + QStringLiteral(".wav")))) {
            ++done;
            lastDoneAt = double(clock.elapsed());
        }
        // Real progress is the pieces written; within one, creep towards its end.
        const double inside = double(clock.elapsed()) - lastDoneAt;
        if (progress)
            progress(std::min(1.0, (done + 0.9 * inside / (inside + 15000.0)) / double(ids.size())), {});
    }
    tail = (tail + process.readAll()).right(6000);
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        const QString log = QString::fromLocal8Bit(tail);
        qWarning("[accent] failed (%d): %s", process.exitCode(), qUtf8Printable(log.right(1200)));
        return errorFrom(log, process.exitCode());
    }
    for (const QString &id : ids) {
        if (QFileInfo(out.filePath(id + QStringLiteral(".wav"))).size() < 100) {
            qWarning("[accent] no output for %s: %s", qUtf8Printable(id),
                     qUtf8Printable(QString::fromLocal8Bit(tail).right(800)));
            return tr("The accent engine finished without writing any speech. Try again.");
        }
    }
    if (progress)
        progress(1.0, {});
    return {};
}

// Writes requests.json and an empty out folder into `dir`, and runs the batch.
QString batch(const Tools &tools, const QStringList &args, const QString &dir, const QJsonArray &requests,
              const Progress &progress, const Cancelled &cancelled)
{
    QStringList ids;
    for (const QJsonValue &r : requests)
        ids << r.toObject().value(QStringLiteral("id")).toString();
    QDir(QDir(dir).filePath(QStringLiteral("out"))).removeRecursively();
    QDir(dir).mkpath(QStringLiteral("out"));
    QFile file(QDir(dir).filePath(QStringLiteral("requests.json")));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        || file.write(QJsonDocument(QJsonObject{{QStringLiteral("requests"), requests}}).toJson()) <= 0)
        return tr("Could not write a temporary file.");
    file.close();
    return runBatch(tools, args, dir, ids, progress, cancelled);
}

std::vector<float> readOut(const QString &dir, const QString &id)
{
    return drift::readMono(QDir(dir).filePath(QStringLiteral("out/%1.wav").arg(id)), 0, -1, kRate);
}

int workerThreads()
{
    return std::max(1, QThread::idealThreadCount() - 1);
}

// A stretch of a recording that goes through a model on its own.
struct Piece
{
    int recording = 0;
    Span span;
    QString id;
    double level = 0; // how loud the recording is there
};

// The pieces of every recording that have speech in them; what is left out stays as it was.
QList<Piece> piecesOf(const QList<Recording> &recordings, double maxSeconds, bool ofMade)
{
    QList<Piece> out;
    for (int r = 0; r < recordings.size(); ++r) {
        const std::vector<float> &audio = ofMade ? recordings.at(r).made : recordings.at(r).pcm;
        for (const Span &span : splitAtPauses(audio, kRate, maxSeconds, kPieceMinSeconds)) {
            if (speechLevel(audio, kRate, span.from, span.to) <= 0)
                continue;
            out.append(Piece{r, span, QStringLiteral("piece_%1").arg(out.size()),
                             speechLevel(recordings.at(r).pcm, kRate, span.from, span.to)});
        }
    }
    return out;
}

QString writePieces(const QList<Piece> &pieces, const QList<Recording> &recordings, bool ofMade, const QString &dir)
{
    for (const Piece &piece : pieces) {
        const std::vector<float> &audio =
            ofMade ? recordings.at(piece.recording).made : recordings.at(piece.recording).pcm;
        std::vector<float> part(audio.begin() + std::ptrdiff_t(piece.span.from),
                                audio.begin() + std::ptrdiff_t(piece.span.to));
        // AuK was not taught anything shorter than a second.
        part.resize(std::max(part.size(), size_t(kRate)), 0.0f);
        if (!writeWav(QDir(dir).filePath(piece.id + QStringLiteral(".wav")), part, kRate))
            return tr("Could not write a temporary file.");
    }
    return {};
}

QString placePieces(const QList<Piece> &pieces, QList<Recording> &recordings, const QString &dir)
{
    for (const Piece &piece : pieces) {
        std::vector<float> made = readOut(dir, piece.id);
        if (speechLevel(made, kRate) <= 0)
            return tr("The accent engine wrote silence. Try again.");
        place(recordings[piece.recording].made, std::move(made), piece.span.from,
              piece.span.to - piece.span.from, piece.level);
    }
    return {};
}

Progress part(const Progress &progress, double from, double span, const QString &status)
{
    return [progress, from, span, status](double f, const QString &line) {
        if (progress)
            progress(from + span * std::clamp(f, 0.0, 1.0), line.isEmpty() ? status : line);
    };
}

// AuK: the recording itself, edited piece by piece.
QString neutralise(const Tools &tools, Place where, QList<Recording> &recordings, const QString &dir,
                   const Progress &progress, const Cancelled &cancelled)
{
    for (Recording &r : recordings)
        r.made = r.pcm;
    const QList<Piece> pieces = piecesOf(recordings, kEditorPieceSeconds, false);
    if (pieces.isEmpty())
        return tr("No speech was found in this recording.");
    if (const QString error = writePieces(pieces, recordings, false, dir); !error.isEmpty())
        return error;
    QJsonArray requests;
    for (const Piece &piece : pieces) {
        requests.append(QJsonObject{{QStringLiteral("id"), piece.id},
                                    {QStringLiteral("text"), QLatin1String(kEditorInstruction)},
                                    {QStringLiteral("audio"), piece.id + QStringLiteral(".wav")},
                                    {QStringLiteral("seed"), 42}});
    }
    const QStringList args = editorArguments(tools, where, QStringLiteral("requests.json"), QStringLiteral("out"),
                                             workerThreads());
    const QString error = batch(tools, args, dir, requests,
                                part(progress, 0.02, 0.95, tr("Softening the accent…")), cancelled);
    return error.isEmpty() ? placePieces(pieces, recordings, dir) : error;
}

// Kokoro reads every phrase; the readings land on the phrases' own starts in `made`.
QString readAloud(const Accent &accent, const Tools &tools, QList<Recording> &recordings, const QString &dir,
                  const Progress &progress, const Cancelled &cancelled)
{
    struct Line
    {
        int recording;
        double start;
        double wanted;
        double room;
        QString voice;
        QString text;
        QString id;
        std::vector<float> reading;
    };
    QList<Line> lines;
    for (int r = 0; r < recordings.size(); ++r) {
        const Recording &rec = recordings.at(r);
        const double length = double(rec.pcm.size()) / kRate;
        // One reading voice for the whole recording, near the speaker's own pitch.
        const double pitch = medianPitch(rec.pcm, kRate);
        const QString voice = pitch > 0 && pitch < 160 ? accent.man : accent.woman;
        for (int p = 0; p < rec.phrases.size(); ++p) {
            const Phrase &phrase = rec.phrases.at(p);
            const QString text = phrase.text.simplified();
            const double start = std::clamp(phrase.start, 0.0, length);
            const double next = p + 1 < rec.phrases.size() ? rec.phrases.at(p + 1).start : length;
            const double room = std::min(next, length) - start - 0.04;
            if (text.isEmpty() || room < 0.1)
                continue;
            lines.append(Line{r, start, std::max(0.1, phrase.end - phrase.start), room, voice, text,
                              QStringLiteral("line_%1").arg(lines.size()), {}});
        }
    }
    if (lines.isEmpty())
        return tr("No words were found in this recording.");

    const QStringList args = readerArguments(tools, QStringLiteral("requests.json"), QStringLiteral("out"),
                                             workerThreads());
    const auto request = [&](const Line &line, double speed) {
        QJsonObject o{{QStringLiteral("id"), line.id},
                      {QStringLiteral("text"), line.text},
                      {QStringLiteral("language"), accent.reader},
                      {QStringLiteral("voice_id"), line.voice},
                      {QStringLiteral("seed"), 7}};
        if (speed != 1.0)
            o.insert(QStringLiteral("speaking_rate"), speed);
        return o;
    };
    QJsonArray first;
    for (const Line &line : lines)
        first.append(request(line, 1.0));
    QString error = batch(tools, args, dir, first, part(progress, 0.0, 0.5, tr("Reading in the new accent…")),
                          cancelled);
    if (!error.isEmpty())
        return error;
    // Heard once unhurried, each phrase is read again at the speed the speaker said it.
    QJsonArray second;
    QList<int> again;
    for (int i = 0; i < lines.size(); ++i) {
        Line &line = lines[i];
        line.reading = trimmed(readOut(dir, line.id), kRate);
        const double speed = readingSpeed(double(line.reading.size()) / kRate, line.wanted, line.room);
        if (!line.reading.empty() && std::abs(speed - 1.0) > 0.04) {
            second.append(request(line, std::round(speed * 100) / 100));
            again.append(i);
        }
    }
    if (!second.isEmpty()) {
        error = batch(tools, args, dir, second, part(progress, 0.5, 0.5, tr("Matching your timing…")), cancelled);
        if (!error.isEmpty())
            return error;
        for (const int i : again) {
            if (std::vector<float> read = trimmed(readOut(dir, lines.at(i).id), kRate); !read.empty())
                lines[i].reading = std::move(read);
        }
    }
    for (Recording &r : recordings)
        r.made.assign(r.pcm.size(), 0.0f);
    for (Line &line : lines) {
        const double seconds = double(line.reading.size()) / kRate;
        if (seconds > line.room && !stretch(line.reading, kRate, seconds / line.room, &error))
            return error;
        std::vector<float> &made = recordings[line.recording].made;
        const qint64 from = qint64(line.start * kRate);
        const qint64 room = std::min<qint64>(qint64(line.room * kRate), qint64(made.size()) - from);
        if (room <= 0)
            continue;
        line.reading.resize(std::min(line.reading.size(), size_t(room)));
        fadeEnds(line.reading, kRate);
        std::copy(line.reading.begin(), line.reading.end(), made.begin() + std::ptrdiff_t(from));
    }
    return {};
}

// A model that also runs without a graphics card: when the card fails (an old driver, too little free
// memory) the processor does it, only slower.
QString onCardOrProcessor(Place where, const std::function<QString(Place)> &run)
{
    const QString error = run(where);
    if (error.isEmpty() || error == QLatin1String("cancelled") || where == Place::Processor)
        return error;
    qWarning("[accent] graphics card failed, using the processor");
    return run(Place::Processor);
}

QString writeVoiceSamples(const QList<Recording> &recordings, const QString &dir)
{
    for (int r = 0; r < recordings.size(); ++r) {
        const Recording &rec = recordings.at(r);
        const std::vector<float> sample =
            voiceSample(rec.sample.empty() ? rec.pcm : rec.sample, kRate, kSampleSeconds);
        if (!writeWav(QDir(dir).filePath(QStringLiteral("voice_%1.wav").arg(r)), sample, kRate))
            return tr("Could not write a temporary file.");
    }
    return {};
}

// Chatterbox: the reading, in the speaker's own voice.
QString giveVoiceBack(const Tools &tools, Place where, QList<Recording> &recordings, const QString &dir,
                      const Progress &progress, const Cancelled &cancelled)
{
    const QList<Piece> pieces = piecesOf(recordings, kMatcherPieceSeconds, true);
    if (pieces.isEmpty())
        return tr("The accent engine wrote silence. Try again.");
    if (const QString error = writePieces(pieces, recordings, true, dir); !error.isEmpty())
        return error;
    if (const QString error = writeVoiceSamples(recordings, dir); !error.isEmpty())
        return error;
    QJsonArray requests;
    for (const Piece &piece : pieces) {
        requests.append(QJsonObject{{QStringLiteral("id"), piece.id},
                                    {QStringLiteral("audio"), piece.id + QStringLiteral(".wav")},
                                    {QStringLiteral("voice_ref"), QStringLiteral("voice_%1.wav").arg(piece.recording)},
                                    {QStringLiteral("seed"), 7}});
    }
    const QString error = onCardOrProcessor(where, [&](Place at) {
        const QStringList args = matcherArguments(tools, at, QStringLiteral("requests.json"), QStringLiteral("out"),
                                                  workerThreads());
        return batch(tools, args, dir, requests, part(progress, 0.0, 1.0, tr("Giving it your voice…")), cancelled);
    });
    if (!error.isEmpty())
        return error;
    for (Recording &r : recordings)
        std::fill(r.made.begin(), r.made.end(), 0.0f);
    return placePieces(pieces, recordings, dir);
}

// Each phrase of the reading, now in the speaker's voice, takes on how the speaker said it.
void giveMelodyBack(QList<Recording> &recordings, const Progress &progress, const Cancelled &cancelled)
{
    int all = 0, done = 0;
    for (const Recording &r : std::as_const(recordings))
        all += int(r.phrases.size());
    for (Recording &r : recordings) {
        const qint64 length = qint64(r.pcm.size());
        for (int p = 0; p < r.phrases.size(); ++p) {
            if (cancelled && cancelled())
                return;
            if (progress)
                progress(double(done++) / std::max(1, all), tr("Following your intonation…"));
            const qint64 from = std::clamp<qint64>(qint64(r.phrases.at(p).start * kRate), 0, length);
            const qint64 next = p + 1 < r.phrases.size()
                                    ? std::clamp<qint64>(qint64(r.phrases.at(p + 1).start * kRate), from, length)
                                    : length;
            // Recognition's times are a little loose at the end; the pause is trimmed off again there.
            const qint64 said = std::clamp<qint64>(qint64((r.phrases.at(p).end + 0.15) * kRate), from, next);
            if (said - from < kRate / 5)
                continue;
            const auto piece = [](const std::vector<float> &x, qint64 a, qint64 b) {
                return std::vector<float>(x.begin() + std::ptrdiff_t(a), x.begin() + std::ptrdiff_t(b));
            };
            const std::vector<float> spoken = piece(r.pcm, from, said);
            place(r.made, withIntonation(piece(r.made, from, next), spoken, kRate), from, next - from,
                  speechLevel(spoken, kRate));
        }
    }
}

// What the reader says for Vevo2 to hear the accent; nobody hears it otherwise.
QString accentSample(const Accent &accent)
{
    if (accent.language == QLatin1String("fr"))
        return QStringLiteral("Bonjour. Cet après-midi, je suis descendu au port pour regarder les vieux bateaux, "
                              "et l'eau était calme et claire.");
    if (accent.language == QLatin1String("zh"))
        return QStringLiteral("你好，今天下午我去港口看了看那些老船，水面很平静，也很清澈。");
    return QStringLiteral("Good morning. This afternoon I walked down to the harbour to look at the old boats, "
                          "and the water was calm and clear.");
}

// Vevo2: every phrase said again in the speaker's voice, on the speaker's melody, with the accent of
// a sample Kokoro reads for it.
QString performAgain(const Accent &accent, const Tools &tools, Place where, QList<Recording> &recordings,
                     const QString &dir, const Progress &progress, const Cancelled &cancelled)
{
    const QString spoken = accentSample(accent);
    QJsonArray samples;
    for (const QString &voice : {accent.woman, accent.man}) {
        samples.append(QJsonObject{{QStringLiteral("id"), QStringLiteral("accent_%1").arg(samples.size())},
                                   {QStringLiteral("text"), spoken},
                                   {QStringLiteral("language"), accent.reader},
                                   {QStringLiteral("voice_id"), voice},
                                   {QStringLiteral("seed"), 7}});
    }
    QString error = batch(tools, readerArguments(tools, QStringLiteral("requests.json"), QStringLiteral("out"),
                                                 workerThreads()),
                          dir, samples, part(progress, 0.0, 0.06, tr("Preparing the accent…")), cancelled);
    if (!error.isEmpty())
        return error;
    for (int i = 0; i < 2; ++i) {
        if (!writeWav(QDir(dir).filePath(QStringLiteral("accent_%1.wav").arg(i)),
                      trimmed(readOut(dir, QStringLiteral("accent_%1").arg(i)), kRate), kRate))
            return tr("Could not write a temporary file.");
    }
    if (error = writeVoiceSamples(recordings, dir); !error.isEmpty())
        return error;

    struct Line
    {
        int recording;
        qint64 from;
        qint64 said; // samples the speaker took
        qint64 room;
        QString id;
        double level;
    };
    QList<Line> lines;
    QJsonArray requests;
    for (int r = 0; r < recordings.size(); ++r) {
        const Recording &rec = recordings.at(r);
        const qint64 length = qint64(rec.pcm.size());
        const double pitch = medianPitch(rec.pcm, kRate);
        const int voice = pitch > 0 && pitch < 160 ? 1 : 0;
        for (int p = 0; p < rec.phrases.size(); ++p) {
            const Phrase &phrase = rec.phrases.at(p);
            const QString text = phrase.text.simplified();
            const qint64 from = std::clamp<qint64>(qint64(phrase.start * kRate), 0, length);
            const qint64 next = p + 1 < rec.phrases.size()
                                    ? std::clamp<qint64>(qint64(rec.phrases.at(p + 1).start * kRate), from, length)
                                    : length;
            const qint64 to = std::clamp<qint64>(qint64((phrase.end + 0.1) * kRate), from, next);
            const double level = speechLevel(rec.pcm, kRate, from, to);
            if (text.isEmpty() || to - from < kRate / 5 || level <= 0)
                continue;
            const Line line{r, from, to - from, next - from - kRate / 25, QStringLiteral("line_%1").arg(lines.size()),
                            level};
            if (!writeWav(QDir(dir).filePath(line.id + QStringLiteral(".wav")),
                          std::vector<float>(rec.pcm.begin() + std::ptrdiff_t(from), rec.pcm.begin() + std::ptrdiff_t(to)),
                          kRate))
                return tr("Could not write a temporary file.");
            requests.append(QJsonObject{
                {QStringLiteral("id"), line.id},
                {QStringLiteral("task_route"), QStringLiteral("style_converted_vc")},
                {QStringLiteral("source_audio"), line.id + QStringLiteral(".wav")},
                {QStringLiteral("target_text"), text},
                {QStringLiteral("style_ref"), QStringLiteral("accent_%1.wav").arg(voice)},
                {QStringLiteral("style_ref_text"), spoken},
                {QStringLiteral("target_voice"), QStringLiteral("voice_%1.wav").arg(r)},
                {QStringLiteral("seed"), 7}});
            lines.append(line);
        }
    }
    if (lines.isEmpty())
        return tr("No words were found in this recording.");
    error = onCardOrProcessor(where, [&](Place at) {
        return batch(tools, performerArguments(tools, at, QStringLiteral("requests.json"), QStringLiteral("out"),
                                               workerThreads()),
                     dir, requests, part(progress, 0.06, 0.94, tr("Saying it again on your melody…")), cancelled);
    });
    if (!error.isEmpty())
        return error;
    for (Recording &r : recordings)
        r.made.assign(r.pcm.size(), 0.0f);
    for (const Line &line : std::as_const(lines)) {
        std::vector<float> made = trimmed(readOut(dir, line.id), kRate);
        if (speechLevel(made, kRate) <= 0)
            return tr("The accent engine wrote silence. Try again.");
        const double speed = readingSpeed(double(made.size()) / kRate, double(line.said) / kRate,
                                          double(line.room) / kRate);
        if (!stretch(made, kRate, speed, &error))
            return error;
        const qint64 length = std::min<qint64>(qint64(made.size()), line.room);
        if (length > 0)
            place(recordings[line.recording].made, std::move(made), line.from, length, line.level);
    }
    return {};
}

} // namespace

bool performs(const Accent &a)
{
    return a.language == QLatin1String("en") || a.language == QLatin1String("fr") || a.language == QLatin1String("zh");
}

const QList<Accent> &accents()
{
    static const QList<Accent> list = [] {
        const auto native = [](const char *id, const QString &name, const char *language, const char *reader,
                               const char *woman, const char *man) {
            Accent a;
            a.id = QLatin1String(id);
            a.name = name;
            a.language = QLatin1String(language);
            a.reader = QLatin1String(reader);
            a.woman = QLatin1String(woman);
            a.man = QLatin1String(man);
            a.hint = tr("Your words read by a native speaker, in your voice and at your pace. For recordings in "
                        "that language.");
            return a;
        };
        QList<Accent> out{
            native("en-us", tr("American English"), "en", "en-us", "af_heart", "am_michael"),
            native("en-gb", tr("British English"), "en", "en-gb", "bf_emma", "bm_george"),
            native("es", tr("Spanish"), "es", "es", "ef_dora", "em_alex"),
            native("fr", tr("French"), "fr", "fr", "ff_siwis", "ff_siwis"),
            native("it", tr("Italian"), "it", "it", "if_sara", "im_nicola"),
            native("pt-br", tr("Brazilian Portuguese"), "pt", "pt-br", "pf_dora", "pm_alex"),
            native("hi", tr("Hindi"), "hi", "hi", "hf_alpha", "hm_omega"),
            native("zh", tr("Mandarin Chinese"), "zh", "zh", "zf_xiaoxiao", "zm_yunxi"),
        };
        Accent neutral;
        neutral.id = QStringLiteral("neutral");
        neutral.name = tr("Neutral (softer accent)");
        neutral.hint = tr("Softens the accent and keeps your own delivery, pauses and timing. For English and "
                          "Chinese; how much it changes depends on the recording.");
        neutral.neutral = true;
        out.append(neutral);
        return out;
    }();
    return list;
}

const Accent *accent(const QString &id)
{
    for (const Accent &a : accents()) {
        if (a.id == id)
            return &a;
    }
    return nullptr;
}

bool editorComplete(const QString &folder)
{
    if (folder.isEmpty())
        return false;
    const QDir dir(folder);
    for (const char *piece : {"config/auk-base.yaml", "config/auk-flash.yaml", "tokenizer/tokenizer.json",
                              "tokenizer/tokenizer_config.json", "auk-flash-f16.gguf",
                              "qwen2.5-omni-3b-q8_0.gguf", "auk-vae-f32.gguf"}) {
        if (!QFileInfo(dir.filePath(QLatin1String(piece))).isFile())
            return false;
    }
    return true;
}

Tools installedTools()
{
    using drift::addon::addonRootsForKind;
    Tools t;
    t.exe = dafin::music::enginePath(&t.graphics);
    const QStringList native = addonRootsForKind(QStringLiteral("accent-voices"));
    t.reader = findFile(native, QStringLiteral("kokoro-82m-*.gguf"));
    t.matcher = findFile(native, QStringLiteral("chatterbox-*.gguf"));
    t.performer = findFile(addonRootsForKind(QStringLiteral("accent-performer")), QStringLiteral("vevo2-*.gguf"));
    const QString flow = findFile(addonRootsForKind(QStringLiteral("accent-editor")),
                                  QStringLiteral("auk-flash-*.gguf"));
    if (!flow.isEmpty()) {
        const QString folder = QFileInfo(flow).absolutePath();
        if (editorComplete(folder))
            t.editor = folder;
    }
#if defined(Q_OS_WIN)
    t.espeakLibrary = findFile(addonRootsForKind(QStringLiteral("espeak-ng")), QStringLiteral("*espeak-ng*.dll"));
#else
    t.espeakLibrary = findFile(addonRootsForKind(QStringLiteral("espeak-ng")), QStringLiteral("*espeak-ng*.so*"));
#endif
    if (!t.espeakLibrary.isEmpty()) {
        const QString data = QFileInfo(t.espeakLibrary).absoluteDir().filePath(QStringLiteral("espeak-ng-data"));
        if (QFileInfo(data).isDir())
            t.espeakData = data;
    }
    return t;
}

bool ready(const Accent &a, Melody melody, const Tools &tools)
{
    if (tools.exe.isEmpty())
        return false;
    if (a.neutral)
        return tools.graphics && !tools.editor.isEmpty();
    if (melody == Melody::Performed && tools.performer.isEmpty())
        return false;
    return !tools.reader.isEmpty() && !tools.matcher.isEmpty()
           && (!tools.espeakLibrary.isEmpty() || a.language == QLatin1String("zh"));
}

Place placeFor(const Accent &a, Melody melody, bool graphicsBuild, double vramGb, double ramGb)
{
    if (a.neutral) {
        // AuK does not run on the processor. Its largest part, 4.3 GB, has to fit at once.
        if (!graphicsBuild || (vramGb > 0 && vramGb < 5.5))
            return Place::TooSmall;
        return vramGb >= 11.5 ? Place::Card : Place::CardSaver;
    }
    if (melody == Melody::Performed) {
        // 3.2 GB of weights with nothing to unload in between.
        if (graphicsBuild && (vramGb <= 0 || vramGb >= 5.5))
            return Place::Card;
        return ramGb > 0 && ramGb < 7.5 ? Place::TooSmall : Place::Processor;
    }
    if (graphicsBuild && (vramGb <= 0 || vramGb >= 3.5))
        return vramGb >= 5.5 ? Place::Card : Place::CardSaver;
    return ramGb > 0 && ramGb < 5.5 ? Place::TooSmall : Place::Processor;
}

QList<Phrase> phrasesFromCues(const QList<drift::SubtitleCue> &cues)
{
    static const QRegularExpression noise(QStringLiteral("\\[[^\\]]*\\]|\\([^)]*\\)|[♪♫]+"));
    static const QRegularExpression ending(QStringLiteral("[.!?…。！？।][\"'”’»)]*$"));
    QList<Phrase> out;
    bool open = false;
    for (const drift::SubtitleCue &cue : cues) {
        // Chinese is written without spaces between lines; everything else needs one.
        const QString text = QString(cue.text).remove(noise).simplified();
        if (text.isEmpty())
            continue;
        const double start = drift::usToSeconds(cue.startUs);
        const double end = std::max(start, drift::usToSeconds(cue.endUs));
        if (open && start - out.last().end < 0.35 && end - out.last().start <= kPhraseSeconds) {
            out.last().text += QLatin1Char(' ') + text;
            out.last().end = end;
        } else {
            out.append(Phrase{start, end, text});
        }
        open = !ending.match(text).hasMatch();
    }
    return out;
}

QList<Span> splitAtPauses(const std::vector<float> &pcm, int rate, double maxSeconds, double minSeconds)
{
    QList<Span> out;
    const qint64 n = qint64(pcm.size());
    const qint64 most = std::max<qint64>(1, qint64(maxSeconds * rate));
    const qint64 least = std::min(most / 2, qint64(minSeconds * rate));
    const qint64 window = std::max(1, rate / 20);
    qint64 from = 0;
    while (n - from > most) {
        // Look for a pause in the second half of the longest piece allowed, leaving enough behind.
        const qint64 last = std::min(from + most, n - least);
        const qint64 first = std::max(from + least, from + most / 2);
        qint64 best = last;
        double quietest = -1;
        for (qint64 at = first; at + window <= last; at += window) {
            double sum = 0;
            for (qint64 i = at; i < at + window; ++i)
                sum += double(pcm[size_t(i)]) * pcm[size_t(i)];
            // Of equally quiet moments the last one, so pieces stay long.
            if (quietest < 0 || sum <= quietest) {
                quietest = sum;
                best = at + window / 2;
            }
        }
        out.append(Span{from, best});
        from = best;
    }
    if (n > from)
        out.append(Span{from, n});
    return out;
}

double speechLevel(const std::vector<float> &pcm, int rate, qint64 from, qint64 to)
{
    if (to < 0)
        to = qint64(pcm.size());
    const std::vector<double> levels = frameLevels(pcm, rate, from, to);
    const double pause = pauseLevel(levels);
    double sum = 0;
    int count = 0;
    for (const double level : levels) {
        if (level > pause) {
            sum += level * level;
            ++count;
        }
    }
    return count > 0 ? std::sqrt(sum / count) : 0.0;
}

double medianPitch(const std::vector<float> &pcm, int rate)
{
    // A minute is plenty for a voice's usual pitch.
    const size_t most = std::min(pcm.size(), size_t(60) * size_t(rate));
    std::vector<float> track = pitchTrack({pcm.begin(), pcm.begin() + std::ptrdiff_t(most)}, rate);
    track.erase(std::remove(track.begin(), track.end(), 0.0f), track.end());
    if (track.size() < 10)
        return 0;
    std::nth_element(track.begin(), track.begin() + std::ptrdiff_t(track.size() / 2), track.end());
    return track[track.size() / 2];
}

std::vector<float> voiceSample(const std::vector<float> &pcm, int rate, double seconds)
{
    const size_t want = size_t(seconds * rate);
    if (pcm.size() <= want)
        return pcm;
    const std::vector<double> levels = frameLevels(pcm, rate, 0, qint64(pcm.size()));
    const double pause = pauseLevel(levels);
    const size_t frame = size_t(std::max(1, rate / 50));
    const size_t span = std::max<size_t>(1, want / frame);
    int speaking = 0, best = -1;
    size_t bestAt = 0;
    for (size_t i = 0; i < levels.size(); ++i) {
        speaking += levels[i] > pause;
        if (i >= span)
            speaking -= levels[i - span] > pause;
        if (i + 1 >= span && speaking > best) {
            best = speaking;
            bestAt = i + 1 - span;
        }
    }
    const size_t from = std::min(bestAt * frame, pcm.size() - want);
    return {pcm.begin() + std::ptrdiff_t(from), pcm.begin() + std::ptrdiff_t(from + want)};
}

std::vector<float> trimmed(const std::vector<float> &pcm, int rate)
{
    float peak = 0;
    for (const float v : pcm)
        peak = std::max(peak, std::abs(v));
    const float quiet = std::max(0.001f, peak * 0.01f);
    size_t from = 0, to = pcm.size();
    while (from < to && std::abs(pcm[from]) < quiet)
        ++from;
    while (to > from && std::abs(pcm[to - 1]) < quiet)
        --to;
    const size_t edge = size_t(rate / 50);
    from = from > edge ? from - edge : 0;
    to = std::min(pcm.size(), to + edge);
    return from < to ? std::vector<float>(pcm.begin() + std::ptrdiff_t(from), pcm.begin() + std::ptrdiff_t(to))
                     : std::vector<float>();
}

double readingSpeed(double natural, double wanted, double room)
{
    if (natural <= 0 || wanted <= 0)
        return 1.0;
    // A native reading outside these sounds rushed or drawn out; past them, timing gives way...
    double speed = std::clamp(natural / wanted, 0.8, 1.25);
    // ...except that it has to be over before the next phrase begins.
    if (room > 0 && natural / speed > room)
        speed = std::min(2.0, natural / room);
    return speed;
}

bool writeWav(const QString &path, const std::vector<float> &pcm, int rate)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    const quint32 bytes = quint32(pcm.size() * 2);
    out.writeRawData("RIFF", 4);
    out << quint32(36 + bytes);
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(16) << quint16(1) << quint16(1) << quint32(rate) << quint32(rate * 2) << quint16(2) << quint16(16);
    out.writeRawData("data", 4);
    out << bytes;
    for (const float v : pcm)
        out << qint16(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f));
    return out.status() == QDataStream::Ok && file.flush();
}

QStringList readerArguments(const Tools &tools, const QString &requests, const QString &outDir, int threads)
{
    // 82M weights: quicker on the processor than a graphics card takes to get ready.
    return {QStringLiteral("--task"), QStringLiteral("tts"), QStringLiteral("--family"), QStringLiteral("kokoro_tts"),
            QStringLiteral("--model"), QDir::toNativeSeparators(tools.reader),
            QStringLiteral("--backend"), QStringLiteral("cpu"),
            QStringLiteral("--threads"), QString::number(threads),
            QStringLiteral("--request-sequence"), requests, QStringLiteral("--out-dir"), outDir,
            QStringLiteral("--log")};
}

QStringList matcherArguments(const Tools &tools, Place where, const QString &requests, const QString &outDir,
                             int threads)
{
    const bool card = where == Place::Card || where == Place::CardSaver;
    QStringList args{QStringLiteral("--task"), QStringLiteral("vc"),
                     QStringLiteral("--family"), QStringLiteral("chatterbox"),
                     QStringLiteral("--model"), QDir::toNativeSeparators(tools.matcher),
                     QStringLiteral("--backend"), card ? QStringLiteral("vulkan") : QStringLiteral("cpu"),
                     QStringLiteral("--threads"), QString::number(threads)};
    if (where == Place::CardSaver)
        args << QStringLiteral("--session-option") << QStringLiteral("chatterbox.mem_saver=true");
    args << QStringLiteral("--request-sequence") << requests << QStringLiteral("--out-dir") << outDir
         << QStringLiteral("--log");
    return args;
}

QStringList editorArguments(const Tools &tools, Place where, const QString &requests, const QString &outDir,
                            int threads)
{
    QStringList args{QStringLiteral("--task"), QStringLiteral("gen"), QStringLiteral("--family"), QStringLiteral("auk"),
                     QStringLiteral("--model"), QDir::toNativeSeparators(tools.editor),
                     QStringLiteral("--backend"), QStringLiteral("vulkan"),
                     QStringLiteral("--threads"), QString::number(threads)};
    for (const char *option : {"auk.variant=flash", "auk.model_gguf=auk-flash-f16.gguf",
                               "auk.qwen_gguf=qwen2.5-omni-3b-q8_0.gguf"})
        args << QStringLiteral("--session-option") << QLatin1String(option);
    if (where == Place::CardSaver)
        args << QStringLiteral("--session-option") << QStringLiteral("auk.mem_saver=true");
    args << QStringLiteral("--request-sequence") << requests << QStringLiteral("--out-dir") << outDir
         << QStringLiteral("--log");
    return args;
}

QStringList performerArguments(const Tools &tools, Place where, const QString &requests, const QString &outDir,
                               int threads)
{
    return {QStringLiteral("--task"), QStringLiteral("vc"), QStringLiteral("--family"), QStringLiteral("vevo2"),
            QStringLiteral("--model"), QDir::toNativeSeparators(tools.performer),
            QStringLiteral("--backend"),
            where == Place::Processor ? QStringLiteral("cpu") : QStringLiteral("vulkan"),
            QStringLiteral("--threads"), QString::number(threads),
            QStringLiteral("--request-sequence"), requests, QStringLiteral("--out-dir"), outDir,
            QStringLiteral("--log")};
}

QString convert(const Accent &a, Melody melody, const Tools &tools, Place where, QList<Recording> &recordings,
                const Progress &progress, const Cancelled &cancelled)
{
    if (!ready(a, melody, tools))
        return tr("Download the %1 accent first.").arg(a.name);
    if (where == Place::TooSmall)
        return tr("This accent is too big for this computer.");
#if !QT_CONFIG(process)
    return tr("This device cannot run the accent engine.");
#else
    QTemporaryDir dir;
    if (!dir.isValid())
        return tr("Could not create a temporary folder.");
    if (a.neutral)
        return neutralise(tools, where, recordings, dir.path(), progress, cancelled);
    const auto stage = [&progress](double from, double span) -> Progress {
        return [&progress, from, span](double f, const QString &status) {
            if (progress)
                progress(from + span * f, status);
        };
    };
    if (melody == Melody::Performed)
        return performAgain(a, tools, where, recordings, dir.path(), stage(0.0, 0.99), cancelled);
    QString error = readAloud(a, tools, recordings, dir.path(), stage(0.0, 0.35), cancelled);
    if (error.isEmpty())
        error = giveVoiceBack(tools, where, recordings, dir.path(), stage(0.35, 0.6), cancelled);
    if (error.isEmpty() && melody == Melody::Own) {
        giveMelodyBack(recordings, stage(0.95, 0.05), cancelled);
        if (cancelled && cancelled())
            error = QStringLiteral("cancelled");
    }
    return error;
#endif
}

} // namespace dafin::accent
