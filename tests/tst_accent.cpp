// Dafin: AI › Improve accent. The engine's own work (cutting at pauses, phrases, the reader's speed,
// picking a reading voice and a voice sample, putting everything back on its own time) and the
// editor side (a clip, a track cut from one recording, words, another accent, back to the original,
// one undo step). The models are gigabytes, so this program plays audio.cpp's itself: started with
// --request-sequence it reads the batch and answers with sound that shows where it ends up.
#include "app/bin/AssetLibrary.h"
#include "app/editor/AppController.h"
#include "app/jobs/audio/AccentController.h"
#include "app/jobs/audio/AccentEngine.h"
#include "app/jobs/audio/AccentIntonation.h"
#include "app/online/addons/DirectAddons.h"
#include "engine/decode/readers/ClipReaderPool.h"
#include "engine/encode/writers/AudioFileWriter.h"
#include "engine/ml/speech/SpeechAudio.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>

using namespace dafin::accent;

namespace {

constexpr double kPi = 3.14159265358979323846;

// A buzz with a voice's harmonics.
void addVoice(std::vector<float> &pcm, double from, double to, double pitch, float gain = 0.3f)
{
    for (size_t i = size_t(from * kRate); i < std::min(pcm.size(), size_t(to * kRate)); ++i) {
        const double t = double(i) / kRate;
        double v = 0;
        for (int h = 1; h <= 6; ++h)
            v += std::sin(2 * kPi * pitch * h * t) / h;
        pcm[i] = gain * float(v) * 0.5f;
    }
}

std::vector<float> silence(double seconds)
{
    return std::vector<float>(size_t(seconds * kRate), 0.0f);
}

bool speaks(const std::vector<float> &pcm, double from, double to)
{
    float peak = 0;
    for (size_t i = size_t(from * kRate); i < std::min(pcm.size(), size_t(to * kRate)); ++i)
        peak = std::max(peak, std::abs(pcm[i]));
    return peak > 0.01f;
}

// ---- the stand-in for audiocpp_cli -------------------------------------------------------------

std::vector<float> readWav(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray bytes = file.readAll().mid(44);
    std::vector<float> out(size_t(bytes.size() / 2));
    for (size_t i = 0; i < out.size(); ++i) {
        qint16 v;
        std::memcpy(&v, bytes.constData() + i * 2, 2);
        out[i] = float(v) / 32767.0f;
    }
    return out;
}

int standIn(const QStringList &args)
{
    const auto value = [&args](const char *name) { return args.value(args.indexOf(QLatin1String(name)) + 1); };
    if (qEnvironmentVariableIsSet("DAFIN_FAKE_NO_CARD") && value("--backend") == QLatin1String("vulkan"))
        return 3;
    if (qEnvironmentVariableIsSet("DAFIN_FAKE_SLOW"))
        QThread::sleep(30);
    QFile file(value("--request-sequence"));
    if (!file.open(QIODevice::ReadOnly))
        return 4;
    const QString family = value("--family");
    const QJsonArray requests =
        QJsonDocument::fromJson(file.readAll()).object().value(QStringLiteral("requests")).toArray();
    for (const QJsonValue &v : requests) {
        const QJsonObject r = v.toObject();
        std::vector<float> out;
        if (family == QLatin1String("kokoro_tts")) {
            // 0.3 s a word, with silence around it as a real reading has.
            const int words = int(r.value(QStringLiteral("text")).toString().split(QLatin1Char(' ')).size());
            const double spoken = words * 0.3 / r.value(QStringLiteral("speaking_rate")).toDouble(1.0);
            out = silence(spoken + 0.4);
            addVoice(out, 0.2, 0.2 + spoken, 300, 0.1f);
            QFile log(qEnvironmentVariable("DAFIN_FAKE_LOG"));
            if (log.open(QIODevice::Append))
                log.write(QJsonDocument(r).toJson(QJsonDocument::Compact) + '\n');
        } else if (family == QLatin1String("chatterbox")) {
            if (readWav(r.value(QStringLiteral("voice_ref")).toString()).empty())
                return 5;
            out = readWav(r.value(QStringLiteral("audio")).toString());
            out.resize(out.size() + 300); // a real one is a few samples off
            for (float &s : out)
                s *= 0.5f;
        } else if (family == QLatin1String("vevo2")) {
            // The phrase itself, a third longer, with everything it needs beside it.
            for (const char *file : {"style_ref", "target_voice"}) {
                if (readWav(r.value(QLatin1String(file)).toString()).empty())
                    return 8;
            }
            if (r.value(QStringLiteral("task_route")).toString() != QLatin1String("style_converted_vc")
                || r.value(QStringLiteral("target_text")).toString().isEmpty()
                || r.value(QStringLiteral("style_ref_text")).toString().isEmpty())
                return 9;
            const std::vector<float> in = readWav(r.value(QStringLiteral("source_audio")).toString());
            out.resize(in.size() * 4 / 3);
            for (size_t i = 0; i < out.size(); ++i)
                out[i] = 0.3f * in[i * 3 / 4];
        } else if (family == QLatin1String("auk")) {
            if (!r.value(QStringLiteral("text")).toString().startsWith(QLatin1String("Remove the regional accent")))
                return 6;
            out = readWav(r.value(QStringLiteral("audio")).toString());
            for (float &s : out)
                s *= -0.5f; // upside down, so what was edited can be told from what was not
        }
        if (out.empty()
            || !writeWav(QDir(value("--out-dir")).filePath(r.value(QStringLiteral("id")).toString() + QStringLiteral(".wav")),
                         out, kRate))
            return 7;
    }
    return 0;
}

Tools fakeTools()
{
    Tools t;
    t.exe = QCoreApplication::applicationFilePath();
    t.graphics = true;
    t.reader = QStringLiteral("kokoro.gguf");
    t.matcher = QStringLiteral("chatterbox.gguf");
    t.editor = QStringLiteral("auk");
    t.performer = QStringLiteral("vevo2.gguf");
    t.espeakLibrary = QStringLiteral("espeak-ng");
    return t;
}

QString writeFlac(const QString &path, const std::vector<float> &mono, int channels = 2)
{
    std::vector<float> frames(mono.size() * size_t(channels));
    for (size_t i = 0; i < frames.size(); ++i)
        frames[i] = mono[i / size_t(channels)];
    drift::AudioFileWriter writer;
    QString error;
    if (!writer.open(path, kRate, channels, &error) || !writer.writeFrames(frames.data(), int(mono.size()), &error)
        || !writer.finish(&error))
        return error;
    return {};
}

drift::Clip soundClip(const char *id, const QString &path, double at, double in, double out)
{
    drift::Clip clip;
    clip.id = QLatin1String(id);
    clip.type = drift::ClipType::Audio;
    clip.path = path;
    clip.name = QLatin1String(id);
    clip.timelineStart = drift::secondsToUs(at);
    clip.timelineDuration = drift::secondsToUs(out - in);
    clip.srcIn = drift::secondsToUs(in);
    clip.srcOut = drift::secondsToUs(out);
    return clip;
}

} // namespace

class AccentTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_settingsDir;

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        // The accent settings (intonation) go through QSettings(). On Windows that is the registry,
        // which keeps nothing without an organisation name, so use a throwaway ini file everywhere.
        QCoreApplication::setOrganizationName(QStringLiteral("DafinTest"));
        QCoreApplication::setApplicationName(QStringLiteral("tst_accent"));
        QVERIFY(m_settingsDir.isValid());
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
        QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, m_settingsDir.path());
    }

    void cleanup()
    {
        for (const char *name : {"DAFIN_FAKE_NO_CARD", "DAFIN_FAKE_SLOW", "DAFIN_FAKE_LOG"})
            qunsetenv(name);
    }

    void cutsInPauses()
    {
        // Ten seconds of speech with a pause at 3.4 and one at 7.0.
        std::vector<float> pcm = silence(10);
        addVoice(pcm, 0, 3.3, 150);
        addVoice(pcm, 3.6, 6.9, 150);
        addVoice(pcm, 7.1, 10, 150);
        const QList<Span> spans = splitAtPauses(pcm, kRate, 4.0, 1.0);
        QCOMPARE(spans.size(), 3);
        QCOMPARE(spans.first().from, qint64(0));
        QCOMPARE(spans.last().to, qint64(pcm.size()));
        for (int i = 1; i < spans.size(); ++i)
            QCOMPARE(spans.at(i).from, spans.at(i - 1).to);
        QVERIFY(spans.at(0).to > 3.3 * kRate && spans.at(0).to < 3.6 * kRate);
        QVERIFY(spans.at(1).to > 6.9 * kRate && spans.at(1).to < 7.1 * kRate);
        // Never longer than asked, never a sliver left over, whatever the length.
        for (const double seconds : {0.5, 4.0, 4.1, 5.0, 8.2, 61.3}) {
            std::vector<float> steady = silence(seconds);
            addVoice(steady, 0, seconds, 150);
            const QList<Span> all = splitAtPauses(steady, kRate, 4.0, 1.0);
            QCOMPARE(all.last().to, qint64(steady.size()));
            for (const Span &s : all) {
                QVERIFY(s.to - s.from <= 4 * kRate);
                QVERIFY(all.size() == 1 || s.to - s.from >= kRate);
            }
        }
        QVERIFY(splitAtPauses({}, kRate, 4.0, 1.0).isEmpty());
    }

    void joinsCuesIntoPhrases()
    {
        const auto cue = [](double from, double to, const char *text) {
            drift::SubtitleCue c;
            c.startUs = drift::secondsToUs(from);
            c.endUs = drift::secondsToUs(to);
            c.text = QString::fromUtf8(text);
            return c;
        };
        const QList<Phrase> phrases = phrasesFromCues(
            {cue(0.5, 2.0, "Hello and"), cue(2.0, 3.0, "welcome back."), cue(3.0, 4.0, "Today"),
             cue(4.8, 6.0, "after a pause"), cue(6.0, 7.0, "[Music]"), cue(7.0, 15.0, "a long one that")});
        QCOMPARE(phrases.size(), 4);
        QCOMPARE(phrases.at(0).text, QStringLiteral("Hello and welcome back."));
        QCOMPARE(phrases.at(0).start, 0.5);
        QCOMPARE(phrases.at(0).end, 3.0);
        QCOMPARE(phrases.at(1).text, QStringLiteral("Today"));
        QCOMPARE(phrases.at(2).text, QStringLiteral("after a pause"));
        QCOMPARE(phrases.at(3).start, 7.0);
    }

    void readsAtTheSpeakersPace()
    {
        QCOMPARE(readingSpeed(2.0, 2.0, 3.0), 1.0);
        QCOMPARE(readingSpeed(2.2, 2.0, 3.0), 1.1);
        QCOMPARE(readingSpeed(2.0, 4.0, 4.0), 0.8);  // not drawn out further than this
        QCOMPARE(readingSpeed(4.0, 2.0, 5.0), 1.25); // nor rushed, when there is a pause to run into
        QCOMPARE(readingSpeed(3.0, 2.0, 2.0), 1.5);  // but over before the next phrase
        QCOMPARE(readingSpeed(0.0, 2.0, 2.0), 1.0);
    }

    void hearsManOrWoman()
    {
        for (const double pitch : {95.0, 120.0, 210.0, 260.0}) {
            std::vector<float> pcm = silence(4);
            addVoice(pcm, 0.5, 3.5, pitch);
            const double heard = medianPitch(pcm, kRate);
            QVERIFY2(std::abs(heard - pitch) < pitch * 0.05, qPrintable(QStringLiteral("%1 -> %2").arg(pitch).arg(heard)));
        }
        QCOMPARE(medianPitch(silence(2), kRate), 0.0);
    }

    void copiesTheVoiceFromWhereItSpeaks()
    {
        std::vector<float> pcm = silence(30);
        addVoice(pcm, 1, 2, 150);
        addVoice(pcm, 12, 23, 150);
        const std::vector<float> sample = voiceSample(pcm, kRate, 10);
        QCOMPARE(sample.size(), size_t(10 * kRate));
        QVERIFY(speaks(sample, 0.0, 0.2) && speaks(sample, 9.8, 10.0));
        QCOMPARE(voiceSample(silence(3), kRate, 10).size(), size_t(3 * kRate));
    }

    void chosenAccentKeepsLengthAndTiming()
    {
        QTemporaryDir dir;
        qputenv("DAFIN_FAKE_LOG", dir.filePath(QStringLiteral("log")).toUtf8());
        // A man; three phrases, the last one with more words than its time holds.
        Recording r;
        r.pcm = silence(12);
        addVoice(r.pcm, 1.0, 2.5, 110);
        addVoice(r.pcm, 5.0, 6.2, 110);
        addVoice(r.pcm, 10.5, 12.0, 110);
        r.phrases = {{1.0, 2.5, QStringLiteral("one two three four five")},
                     {5.0, 6.2, QStringLiteral("one two three")},
                     {10.5, 12.0, QStringLiteral("a b c d e f g h i j")}};
        QList<Recording> recordings{r};
        const QString error = convert(*accent(QStringLiteral("en-gb")), Melody::Reader, fakeTools(), Place::Card, recordings, {}, {});
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const std::vector<float> &made = recordings.first().made;
        QCOMPARE(made.size(), r.pcm.size());
        QVERIFY(!speaks(made, 0.0, 0.95));
        QVERIFY(speaks(made, 1.0, 1.1));
        QVERIFY(speaks(made, 2.3, 2.45));
        QVERIFY(!speaks(made, 2.7, 4.95));
        QVERIFY(speaks(made, 5.0, 5.1));
        QVERIFY(!speaks(made, 6.5, 10.4));
        QVERIFY(speaks(made, 10.55, 10.65));
        QVERIFY(speaks(made, 11.7, 11.85));
        // As loud as it was, though the stand-in answered at a sixth of it.
        const double loud = speechLevel(made, kRate) / speechLevel(r.pcm, kRate);
        QVERIFY2(std::abs(loud - 1.0) < 0.15, qPrintable(QString::number(loud)));

        QFile log(dir.filePath(QStringLiteral("log")));
        QVERIFY(log.open(QIODevice::ReadOnly));
        const QJsonObject first = QJsonDocument::fromJson(log.readLine()).object();
        QCOMPARE(first.value(QStringLiteral("voice_id")).toString(), QStringLiteral("bm_george"));
        QCOMPARE(first.value(QStringLiteral("language")).toString(), QStringLiteral("en-gb"));
    }

    // The same three "words", said slower and on another melody.
    void takesOnTheMelody()
    {
        // Each word its own colour (harmonics), so they can be told apart; pitch as a function of time.
        const auto say = [](const std::vector<double> &edges, const std::function<double(double)> &pitch) {
            std::vector<float> pcm = silence(edges.back() + 0.3);
            const double colours[3][8] = {{1, .8, .2, .1, .05, .05, .02, .02},
                                          {.2, .3, 1, .9, .1, .05, .05, .02},
                                          {.6, .1, .1, .1, .3, 1, .9, .5}};
            double phase = 0;
            for (size_t i = 0; i < pcm.size(); ++i) {
                const double t = double(i) / kRate;
                phase += 2 * kPi * pitch(t) / kRate;
                for (size_t w = 0; w < 3; ++w) {
                    if (t < edges[w * 2] || t >= edges[w * 2 + 1])
                        continue;
                    for (int h = 0; h < 8; ++h)
                        pcm[i] += float(0.08 * colours[w][h] * std::sin(phase * (h + 1)));
                }
            }
            return pcm;
        };
        // I went up on the second word and down on the third; the reader is flat, and later each time.
        const auto mine = [](double t) { return t < 0.9 ? 120.0 : t < 1.5 ? 120 + (t - 0.9) * 80 : 130 - (t - 1.5) * 40; };
        const std::vector<float> spoken = say({0.3, 0.8, 0.9, 1.4, 1.5, 2.0}, mine);
        const std::vector<double> later{0.1, 0.8, 0.9, 1.6, 1.7, 2.4};
        const std::vector<float> made = say(later, [](double) { return 140.0; });
        const std::vector<float> out = withIntonation(made, spoken, kRate);
        QCOMPARE(out.size(), made.size());

        const std::vector<float> heard = pitchTrack(out, kRate);
        const double starts[] = {0.3, 0.9, 1.5};
        for (int w = 0; w < 3; ++w) {
            for (const double part : {0.25, 0.5, 0.75}) {
                const double t = later[size_t(w) * 2] + part * 0.7;
                const double wanted = mine(starts[w] + part * 0.5);
                const double got = heard.at(size_t(t / kPitchHop));
                QVERIFY2(got > 0 && std::abs(12 * std::log2(got / wanted)) < 1.0,
                         qPrintable(QStringLiteral("word %1 at %2: %3 Hz, wanted %4").arg(w).arg(part).arg(got).arg(wanted)));
            }
        }
        QVERIFY(!speaks(out, 2.45, 2.65));
        // Nothing to follow: left as it was.
        QCOMPARE(withIntonation(made, silence(2), kRate), made);
        // A ratio of one changes nothing that can be heard.
        const std::vector<float> same = reshapePitch(made, kRate, std::vector<float>(made.size(), 1.0f));
        double off = 0, all = 0;
        for (size_t i = 0; i < made.size(); ++i) {
            off += (double(same[i]) - made[i]) * (double(same[i]) - made[i]);
            all += double(made[i]) * made[i];
        }
        QVERIFY2(off < 0.02 * all, qPrintable(QString::number(off / all)));
    }

    void ownMelodyInTheWholeChain()
    {
        // The stand-in reads at 300 Hz; the speaker is at 200.
        Recording r;
        r.pcm = silence(5);
        addVoice(r.pcm, 1.0, 2.5, 200);
        addVoice(r.pcm, 3.0, 4.2, 200);
        r.phrases = {{1.0, 2.5, QStringLiteral("one two three four five")}, {3.0, 4.2, QStringLiteral("one two three four")}};
        for (const Melody melody : {Melody::Reader, Melody::Own}) {
            QList<Recording> recordings{r};
            const QString error =
                convert(*accent(QStringLiteral("en-us")), melody, fakeTools(), Place::Card, recordings, {}, {});
            QVERIFY2(error.isEmpty(), qPrintable(error));
            const std::vector<float> &made = recordings.first().made;
            QCOMPARE(made.size(), r.pcm.size());
            QVERIFY(speaks(made, 1.0, 1.1) && !speaks(made, 2.65, 2.95) && speaks(made, 3.05, 3.2));
            const double pitch = medianPitch(made, kRate);
            QVERIFY2(std::abs(pitch - (melody == Melody::Own ? 200 : 300)) < 6, qPrintable(QString::number(pitch)));
        }
    }

    void performedPhrasesKeepTheirPlace()
    {
        Recording r;
        r.pcm = silence(6);
        addVoice(r.pcm, 1.0, 2.5, 200);
        addVoice(r.pcm, 3.0, 4.2, 200);
        r.phrases = {{1.0, 2.5, QStringLiteral("one two")}, {3.0, 4.2, QStringLiteral("three")}};
        QList<Recording> recordings{r};
        const QString error = convert(*accent(QStringLiteral("en-us")), Melody::Performed, fakeTools(), Place::Card,
                                      recordings, {}, {});
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const std::vector<float> &made = recordings.first().made;
        QCOMPARE(made.size(), r.pcm.size());
        QVERIFY(!speaks(made, 0, 0.95) && speaks(made, 1.0, 1.1) && speaks(made, 2.3, 2.45));
        QVERIFY(speaks(made, 3.0, 3.1) && speaks(made, 4.0, 4.15) && !speaks(made, 4.8, 6.0));
        QVERIFY(std::abs(speechLevel(made, kRate) / speechLevel(r.pcm, kRate) - 1.0) < 0.15);
        QVERIFY(performs(*accent(QStringLiteral("fr"))) && !performs(*accent(QStringLiteral("hi"))));
    }

    void neutralEditsTheRecordingItself()
    {
        Recording r;
        r.pcm = silence(45);
        addVoice(r.pcm, 0.5, 20, 200);
        addVoice(r.pcm, 21, 40, 200);
        QList<Recording> recordings{r};
        const QString error = convert(*accent(QStringLiteral("neutral")), Melody::Own, fakeTools(), Place::Card, recordings, {}, {});
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const std::vector<float> &made = recordings.first().made;
        QCOMPARE(made.size(), r.pcm.size());
        // Sample for sample where it was (upside down), and back at its loudness.
        double worst = 0;
        int far = 0;
        for (size_t i = 0; i < made.size(); ++i) {
            const double off = std::abs(double(made[i]) + r.pcm[i]);
            worst = std::max(worst, off);
            far += off > 0.02;
        }
        // Only the few milliseconds faded at each cut may differ.
        QVERIFY2(far < kRate / 10, qPrintable(QStringLiteral("%1 samples off, worst %2").arg(far).arg(worst)));
    }

    void processorTakesOverFromTheCard()
    {
        qputenv("DAFIN_FAKE_NO_CARD", "1");
        Recording r;
        r.pcm = silence(3);
        addVoice(r.pcm, 0.5, 2.5, 200);
        r.phrases = {{0.5, 2.5, QStringLiteral("one two three four five six")}};
        QList<Recording> recordings{r};
        QCOMPARE(convert(*accent(QStringLiteral("en-us")), Melody::Own, fakeTools(), Place::Card, recordings, {}, {}), QString());
        QVERIFY(speaks(recordings.first().made, 0.5, 0.7));
        // AuK has nowhere else to go.
        QVERIFY(!convert(*accent(QStringLiteral("neutral")), Melody::Own, fakeTools(), Place::Card, recordings, {}, {}).isEmpty());
    }

    void cancelStopsTheProgram()
    {
        qputenv("DAFIN_FAKE_SLOW", "1");
        Recording r;
        r.pcm = silence(3);
        addVoice(r.pcm, 0.5, 2.5, 200);
        QList<Recording> recordings{r};
        QElapsedTimer clock;
        clock.start();
        QCOMPARE(convert(*accent(QStringLiteral("neutral")), Melody::Own, fakeTools(), Place::Card, recordings, {},
                         [&clock] { return clock.elapsed() > 500; }),
                 QStringLiteral("cancelled"));
        QVERIFY(clock.elapsed() < 10000);
    }

    void placesOnTheRightHardware()
    {
        const Accent &american = *accent(QStringLiteral("en-us"));
        const Accent &neutral = *accent(QStringLiteral("neutral"));
        QCOMPARE(placeFor(american, Melody::Own, true, 8, 16), Place::Card);
        QCOMPARE(placeFor(american, Melody::Own, true, 4, 16), Place::CardSaver);
        QCOMPARE(placeFor(american, Melody::Own, false, 8, 16), Place::Processor);
        QCOMPARE(placeFor(american, Melody::Own, false, 0, 4), Place::TooSmall);
        QCOMPARE(placeFor(american, Melody::Performed, true, 8, 16), Place::Card);
        QCOMPARE(placeFor(american, Melody::Performed, true, 4, 16), Place::Processor);
        QCOMPARE(placeFor(american, Melody::Performed, true, 4, 4), Place::TooSmall);
        QCOMPARE(placeFor(neutral, Melody::Own, true, 12, 32), Place::Card);
        QCOMPARE(placeFor(neutral, Melody::Own, true, 8, 32), Place::CardSaver);
        QCOMPARE(placeFor(neutral, Melody::Own, true, 4, 32), Place::TooSmall);
        QCOMPARE(placeFor(neutral, Melody::Own, false, 24, 64), Place::TooSmall);
    }

    // Every piece AccentEngine looks for is one the add-ons download.
    void addonsBringEveryPiece()
    {
        using namespace drift::addon::direct;
        const Addon *neutral = find(QStringLiteral("dafin.accent.neutral"));
        const Addon *voices = find(QStringLiteral("dafin.accent.voices"));
        const Addon *performer = find(QStringLiteral("dafin.accent.performer"));
        if (!neutral || !voices || !performer)
            QSKIP("no accent engine for this platform");
        QTemporaryDir dir;
        const auto fetch = [&dir](const Addon &addon, const QStringList &listing) {
            QJsonArray siblings;
            for (const QString &name : listing)
                siblings.append(QJsonObject{{QStringLiteral("rfilename"), name}, {QStringLiteral("size"), 10},
                                            {QStringLiteral("lfs"), QJsonObject{{QStringLiteral("sha256"), QString(64, QLatin1Char('a'))},
                                                                                {QStringLiteral("size"), 10}}}});
            QString error;
            const QList<File> files = resolveFiles(
                addon, QJsonDocument(QJsonObject{{QStringLiteral("sha"), QString(40, QLatin1Char('b'))},
                                                 {QStringLiteral("siblings"), siblings}}).toJson(), &error);
            for (const File &f : files) {
                QDir(dir.path()).mkpath(QFileInfo(f.path).path());
                QFile file(dir.filePath(f.path));
                if (file.open(QIODevice::WriteOnly))
                    file.write("x");
            }
            return error;
        };
        // The repositories' listings on 2026-12-27.
        QCOMPARE(fetch(*neutral, {QStringLiteral("README.md"), QStringLiteral("auk-base-f16.gguf"),
                                  QStringLiteral("auk-flash-f16.gguf"), QStringLiteral("auk-flash-q8_0.gguf"),
                                  QStringLiteral("auk-vae-f32.gguf"), QStringLiteral("config/auk-base.yaml"),
                                  QStringLiteral("config/auk-flash.yaml"), QStringLiteral("qwen2.5-omni-3b-bf16.gguf"),
                                  QStringLiteral("qwen2.5-omni-3b-q8_0.gguf"), QStringLiteral("tokenizer/tokenizer.json"),
                                  QStringLiteral("tokenizer/tokenizer_config.json")}),
                 QString());
        QVERIFY(editorComplete(dir.filePath(neutral->root)));
        QCOMPARE(fetch(*voices, {QStringLiteral("Chatterbox-GGUF/chatterbox-f16.gguf"),
                                 QStringLiteral("Chatterbox-GGUF/chatterbox-q8_0.gguf"),
                                 QStringLiteral("Kokoro-82M-GGUF/kokoro-82m-bf16.gguf"),
                                 QStringLiteral("Kokoro-82M-GGUF/kokoro-82m-multilingual-q8_0.gguf"),
                                 QStringLiteral("Kokoro-82M-GGUF/kokoro-82m-q8_0.gguf")}),
                 QString());
        QVERIFY(QFileInfo::exists(dir.filePath(voices->root + QStringLiteral("/Kokoro-82M-GGUF/kokoro-82m-q8_0.gguf"))));
        QVERIFY(QFileInfo::exists(dir.filePath(voices->root + QStringLiteral("/Chatterbox-GGUF/chatterbox-q8_0.gguf"))));
        QCOMPARE(fetch(*performer, {QStringLiteral("Vevo2-GGUF/vevo2-f16.gguf"), QStringLiteral("Vevo2-GGUF/vevo2-orig.gguf"),
                                    QStringLiteral("Vevo2-GGUF/vevo2-q8_0.gguf")}),
                 QString());
        QVERIFY(QFileInfo::exists(dir.filePath(performer->root + QStringLiteral("/Vevo2-GGUF/vevo2-q8_0.gguf"))));
        // Its licence is accepted before it downloads.
        QVERIFY(performer->terms.contains(QStringLiteral("non-commercial")));
    }

    void aTrackCutFromOneRecording()
    {
        QTemporaryDir dir;
        const QString source = dir.filePath(QStringLiteral("voice.flac"));
        std::vector<float> voice = silence(20);
        addVoice(voice, 1, 4, 200);
        addVoice(voice, 4.5, 8, 200);
        addVoice(voice, 12, 15, 200);
        QCOMPARE(writeFlac(source, voice), QString());
        qputenv("DAFIN_FAKE_LOG", dir.filePath(QStringLiteral("log")).toUtf8());

        AssetLibrary library;
        AppController state(&library);
        drift::Project &project = *state.project();
        project.tracks().clear();
        drift::Track track{.type = drift::TrackType::Audio};
        // The pause at 4.0–4.4 was cut out; the third piece is far away in the file.
        track.clips = {soundClip("a", source, 0, 1.0, 4.0), soundClip("b", source, 3, 4.4, 8.0),
                       soundClip("c", source, 8, 12.0, 15.0)};
        track.clips[1].fadeOutUs = drift::secondsToUs(0.2);
        project.tracks().append(track);

        AccentController &accents = *state.accent();
        int heard = 0;
        accents.setForTesting(fakeTools(), [&heard](const std::vector<float> &pcm, const auto &, const QString &language) {
            ++heard;
            drift::WhisperResult r;
            r.ok = true;
            r.language = language.isEmpty() ? QStringLiteral("en") : language;
            drift::SubtitleCue cue;
            cue.endUs = drift::speechSamplesToUs(pcm.size());
            cue.text = QStringLiteral("helo there everybody.");
            r.cues = {cue};
            return r;
        });
        // The selected clip and the track it is on.
        state.selectClip(0, 1);
        QTRY_COMPARE(accents.targets().size(), 2);
        QCOMPARE(accents.targets().first().toMap().value(QStringLiteral("value")).toString(), QStringLiteral("clip"));
        const QString target = accents.targets().last().toMap().value(QStringLiteral("value")).toString();
        QCOMPARE(target, QStringLiteral("track:0"));
        QCOMPARE(accents.targets().last().toMap().value(QStringLiteral("clips")).toInt(), 3);

        // The words first, corrected, and only then the accent.
        QSignalSpy finished(&accents, &AccentController::finished);
        QVERIFY(accents.readWords(target, QStringLiteral("en-us")));
        QVERIFY(finished.wait(30000));
        QVERIFY2(finished.takeFirst().at(0).toBool(), qPrintable(accents.message()));
        QCOMPARE(heard, 2); // two stretches: a and b together, c alone
        QCOMPARE(accents.words().size(), 2);
        QCOMPARE(project.tracks().at(0).clips.at(0).path, source);
        QVERIFY(!state.undoAvailable());
        accents.setWord(0, QStringLiteral("hello there everybody."));

        QVERIFY(accents.improve(target, QStringLiteral("en-us")));
        QVERIFY(accents.running());
        QVERIFY(finished.wait(60000));
        QVERIFY2(finished.takeFirst().at(0).toBool(), qPrintable(accents.message()));
        QCOMPARE(heard, 2);
        QFile log(dir.filePath(QStringLiteral("log")));
        QVERIFY(log.open(QIODevice::ReadOnly));
        QVERIFY(log.readAll().contains("hello there everybody."));

        const QList<drift::Clip> made = project.tracks().at(0).clips;
        QCOMPARE(made.size(), 3);
        QCOMPARE(made.at(0).path, made.at(1).path);
        QVERIFY(made.at(2).path != made.at(0).path);
        QVERIFY(made.at(0).path.endsWith(QStringLiteral("-accent.flac")));
        QCOMPARE(made.at(0).srcIn, drift::TimeUs(0));
        QCOMPARE(made.at(0).srcOut, drift::secondsToUs(3.0));
        QCOMPARE(made.at(1).srcIn, drift::secondsToUs(3.4));
        QCOMPARE(made.at(1).srcOut, drift::secondsToUs(7.0));
        QCOMPARE(made.at(2).srcIn, drift::TimeUs(0));
        QCOMPARE(made.at(1).fadeOutUs, drift::secondsToUs(0.2));
        for (int i = 0; i < 3; ++i) {
            QCOMPARE(made.at(i).timelineStart, track.clips.at(i).timelineStart);
            QCOMPARE(made.at(i).timelineDuration, track.clips.at(i).timelineDuration);
        }
        QVERIFY(drift::readMono(made.at(0).path, 0, -1, kRate).size() >= size_t(7 * kRate));

        // Another accent starts from the recording, not from the first result.
        QVERIFY(accents.canRestore(target));
        QVERIFY(accents.improve(target, QStringLiteral("neutral")));
        QVERIFY(finished.wait(60000));
        QVERIFY2(finished.takeFirst().at(0).toBool(), qPrintable(accents.message()));
        const drift::Clip again = project.tracks().at(0).clips.at(0);
        QVERIFY(again.path != made.at(0).path);
        QCOMPARE(again.srcOut, drift::secondsToUs(3.0));
        const std::vector<float> edited = drift::readMono(again.path, 0, -1, kRate);
        double agree = 0;
        for (size_t i = size_t(1 * kRate); i < size_t(2 * kRate); ++i)
            agree += double(edited.at(i)) * voice.at(i + size_t(kRate));
        // Plays as loud as it did.
        const double loud = speechLevel(edited, kRate) / speechLevel(voice, kRate);
        QVERIFY2(std::abs(loud - 1.0) < 0.1, qPrintable(QString::number(loud)));
        QVERIFY(agree < 0); // the stand-in turns AuK's upside down: this is the original voice

        QVERIFY(accents.restore(target));
        for (int i = 0; i < 3; ++i) {
            QCOMPARE(project.tracks().at(0).clips.at(i).path, source);
            QCOMPARE(project.tracks().at(0).clips.at(i).srcIn, track.clips.at(i).srcIn);
            QCOMPARE(project.tracks().at(0).clips.at(i).srcOut, track.clips.at(i).srcOut);
        }
        QVERIFY(!accents.canRestore(target));

        // Three edits, three undo steps.
        state.undo();
        QCOMPARE(project.tracks().at(0).clips.at(0).path, again.path);
        state.undo();
        QCOMPARE(project.tracks().at(0).clips.at(0).path, made.at(0).path);
        state.undo();
        QCOMPARE(project.tracks().at(0).clips.at(0).path, source);
        QVERIFY(!state.undoAvailable());
        for (const QString &path : {made.at(0).path, made.at(2).path, again.path}) {
            QFile::remove(path);
            QFile::remove(path + QStringLiteral(".json"));
        }
    }

    void refusesAnotherLanguageUnlessTold()
    {
        QTemporaryDir dir;
        const QString source = dir.filePath(QStringLiteral("voice.flac"));
        std::vector<float> voice = silence(4);
        addVoice(voice, 0.5, 3.5, 120);
        QCOMPARE(writeFlac(source, voice, 1), QString());

        AssetLibrary library;
        AppController state(&library);
        drift::Project &project = *state.project();
        project.tracks().clear();
        drift::Track track{.type = drift::TrackType::Audio};
        track.clips = {soundClip("a", source, 0, 0.0, 4.0)};
        project.tracks().append(track);
        AccentController &accents = *state.accent();
        accents.setForTesting(fakeTools(), [](const std::vector<float> &, const auto &, const QString &language) {
            drift::WhisperResult r;
            r.ok = true;
            r.language = language.isEmpty() ? QStringLiteral("ro") : language;
            drift::SubtitleCue cue;
            cue.startUs = drift::secondsToUs(0.5);
            cue.endUs = drift::secondsToUs(3.5);
            cue.text = QStringLiteral("one two three four five six seven eight nine ten");
            r.cues = {cue};
            return r;
        });
        QSignalSpy finished(&accents, &AccentController::finished);
        QVERIFY(accents.improveClip(0, 0, QStringLiteral("en-us")));
        QVERIFY(finished.wait(30000));
        QVERIFY(!finished.takeFirst().at(0).toBool());
        QVERIFY(accents.otherLanguage());
        QVERIFY2(accents.message().contains(QStringLiteral("Romanian")), qPrintable(accents.message()));
        QCOMPARE(project.tracks().at(0).clips.at(0).path, source);

        QVERIFY(accents.improveClip(0, 0, QStringLiteral("en-us"), true));
        QVERIFY(finished.wait(30000));
        QVERIFY2(finished.takeFirst().at(0).toBool(), qPrintable(accents.message()));
        const QString made = project.tracks().at(0).clips.at(0).path;
        QVERIFY(made != source);
        // A mono recording plays as loud as it did, too.
        const double loud = speechLevel(drift::readMono(made, 0, -1, kRate), kRate)
                            / speechLevel(drift::readMono(source, 0, -1, kRate), kRate);
        QVERIFY2(std::abs(loud - 1.0) < 0.1, qPrintable(QString::number(loud)));

        // Trimmed while a run is on: the clip is left alone.
        QVERIFY(accents.improveClip(0, 0, QStringLiteral("neutral")));
        project.tracks()[0].clips[0].srcOut -= drift::secondsToUs(1.0);
        QVERIFY(finished.wait(30000));
        QVERIFY(!finished.takeFirst().at(0).toBool());
        QCOMPARE(project.tracks().at(0).clips.at(0).path, made);

        // Locked: nothing to offer.
        project.tracks()[0].locked = true;
        QVERIFY(!accents.canImprove(0, 0));
        QVERIFY(!accents.improveClip(0, 0, QStringLiteral("neutral")));
        QFile::remove(made);
        QFile::remove(made + QStringLiteral(".json"));
    }

    void saysWhatToInstall()
    {
        AssetLibrary library;
        AppController state(&library);
        AccentController &accents = *state.accent();
        Tools none;
        accents.setForTesting(none, {});
        accents.setHardware([] { return 8.0; }, [] { return 32.0; });
        QVERIFY(!accents.anyReady());
        QCOMPARE(accents.installIds(QStringLiteral("neutral")),
                 QStringList({QStringLiteral("dafin.audiocpp.vulkan"), QStringLiteral("dafin.accent.neutral")}));
        QCOMPARE(accents.installIds(QStringLiteral("en-us")).mid(0, 3),
                 QStringList({QStringLiteral("dafin.audiocpp.vulkan"), QStringLiteral("dafin.espeak-ng"),
                              QStringLiteral("dafin.accent.voices")}));
        accents.setHardware([] { return 2.0; }, [] { return 16.0; });
        QCOMPARE(accents.installIds(QStringLiteral("en-us")).first(), QStringLiteral("dafin.audiocpp.cpu"));
        accents.setForTesting(fakeTools(), [](const auto &, const auto &, const QString &) { return drift::WhisperResult{}; });
        QVERIFY(accents.anyReady());
        QCOMPARE(accents.installIds(QStringLiteral("en-us")), QStringList());

        // The AI intonation is one more download, only where the accent has it.
        Tools some = fakeTools();
        some.performer.clear();
        accents.setForTesting(some, [](const auto &, const auto &, const QString &) { return drift::WhisperResult{}; });
        QCOMPARE(accents.intonation(), QStringLiteral("mine"));
        accents.setIntonation(QStringLiteral("mine-ai"));
        QCOMPARE(accents.installIds(QStringLiteral("en-us")), QStringList(QStringLiteral("dafin.accent.performer")));
        QVERIFY(!accents.isReady(QStringLiteral("en-us")));
        QVERIFY(accents.isReady(QStringLiteral("es")));
        QCOMPARE(accents.intonations(QStringLiteral("en-us")).size(), 3);
        QCOMPARE(accents.intonations(QStringLiteral("es")).size(), 2);
        QVERIFY(accents.intonations(QStringLiteral("neutral")).isEmpty());
        accents.setIntonation(QStringLiteral("mine"));
    }
};

int main(int argc, char **argv)
{
    QStringList args;
    for (int i = 0; i < argc; ++i)
        args << QString::fromLocal8Bit(argv[i]);
    if (args.contains(QStringLiteral("--request-sequence")))
        return standIn(args);
    QGuiApplication app(argc, argv);
    AccentTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_accent.moc"
