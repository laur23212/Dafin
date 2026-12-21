#include "app/jobs/audio/TtsEngine.h"

#include "app/jobs/audio/AiMusic.h"
#include "app/jobs/audio/VoiceLibrary.h"
#include "engine/addons/AddonRegistry.h"
#include "engine/ml/speech/SpeechAudio.h"
#include "engine/ml/speech/transcription/WhisperTranscriber.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QThread>

#include <algorithm>

// Dafin: Kitten TTS (Mini 0.8, TTS2 Mini, Kitten-TTS 2) and Audio8-TTS. Each runs on audio.cpp's
// command-line program, the one the AI music add-on installs: one run per piece of script, a WAV
// back. Nothing is loaded into Dafin itself, and the memory is free again when the run ends.
namespace dafin::speech {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("TtsEngine", text);
}

// The first file under the add-ons of `kind` whose name matches `pattern`.
QString findFile(const QString &kind, const QString &pattern)
{
    for (const QString &root : drift::addon::addonRootsForKind(kind)) {
        QDirIterator it(root, {pattern}, QDir::Files, QDirIterator::Subdirectories);
        QStringList found;
        while (it.hasNext())
            found.append(it.next());
        std::sort(found.begin(), found.end());
        if (!found.isEmpty())
            return found.first();
    }
    return {};
}

// Kitten TTS turns text into sounds with eSpeak NG. Its library and data, from the add-on; on
// Linux audio.cpp finds a system eSpeak NG by itself when the add-on is absent.
QStringList espeakOptions()
{
#ifdef Q_OS_WIN
    const QString library = findFile(QStringLiteral("espeak-ng"), QStringLiteral("*espeak-ng*.dll"));
#else
    const QString library = findFile(QStringLiteral("espeak-ng"), QStringLiteral("*espeak-ng*.so*"));
#endif
    if (library.isEmpty())
        return {};
    QStringList out{QStringLiteral("--session-option"),
                    QStringLiteral("kitten_tts.espeak_library_path=") + library};
    const QString data = QFileInfo(library).absoluteDir().filePath(QStringLiteral("espeak-ng-data"));
    if (QFileInfo(data).isDir())
        out << QStringLiteral("--session-option") << QStringLiteral("kitten_tts.espeak_data_path=") + data;
    return out;
}

struct VoiceRow
{
    const char *lang;
    const char *names; // separated by spaces
};

// Kitten-TTS 2's prepared voices (audio.cpp's package), by the language they speak.
const VoiceRow kKitten2Voices[] = {
        {"en", "Bruno Bella Jasper Luna Rosie Hugo Kiki Leo Matthew Elliot Willow Dolores Victor Dante Alfred Saoirse Claire Raven Marcus Herbert Diana Laurence Maeve Walter Edith Miles Grace Reginald Iris Frank Serena Julian Eleanor Otis Vincent Martha Sable Victoria AirportAnnouncer AudiobookNarratorFemale BoredTeenager CalmHostageNegotiator FairytaleNarratorWhimsical GrandmaBedtimeStory GriefEulogy LittleGirlExplaining NervousFirstDate NewsAnchorFemale PilotCabinAnnouncement SarcasticCoworker SchoolboyPresentation WeatherPresenterCheerful"},
        {"ar", "Arabic ArabicChildSchool ArabicFalconer ArabicMother ArabicNews"},
        {"zh", "Chinese ChineseKidSpringFestival ChineseLivestreamSeller ChineseNewsCctv ChineseXianxiaMaster"},
        {"fr", "French FrenchDocumentary FrenchGrandmereRecette FrenchTeacher FrenchWaiter"},
        {"de", "German GermanKidBirthday GermanKneipe GermanProfessor GermanTrainAnnouncement"},
        {"hi", "Hindi HindiBollywoodDrama HindiCollegeFriends HindiDadiKahani HindiYogaTeacher"},
        {"it", "Italian ItalianChildSchool ItalianFashionDesigner ItalianFootballFan ItalianGondolier ItalianNonnaKitchen ItalianOperaTenor"},
        {"pt", "Portuguese PortugueseBeach PortugueseBusiness PortugueseFado PortugueseGrandpaFarm PortugueseKidFutebol PortugueseNewsAnchor"},
        {"ru", "Russian RussianBabushka RussianFairyTale RussianHockeyCheer RussianLiteratureTeacher RussianSpaceControl RussianTaxiDriver"},
        {"es", "Spanish SpanishAbuela SpanishBreakupSad SpanishChildCuento SpanishNews SpanishTango"},
        {"nl", "DutchBaker DutchGrandpaStory DutchWeatherPresenter"},
        {"id", "IndonesianNewsAnchor IndonesianTourGuide"},
        {"ja", "JapaneseAnimeHeroine JapaneseGrandma JapaneseSalarymanApology JapaneseTrainConductor"},
        {"ko", "KoreanGrandpaAdvice KoreanKdramaConfession KoreanNewsAnchor"},
        {"pl", "PolishBabciaPierogi PolishMountainGuide PolishNewsAnchor PolishPoetryStudent"},
        {"tr", "TurkishFisherman TurkishGrandmaCooking TurkishNewsAnchor"},
};

// TTS2 Mini's voices; their ids in the package are "<language>.<name>".
const VoiceRow kKittenMini2Voices[] = {
        {"en", "eleanor martha serena iris grace edith diana otis vincent max danny"},
        {"de", "lena greta jonas felix eleanor martha serena iris grace edith diana otis vincent"},
        {"es", "lucia carmen javier diego eleanor martha serena iris grace edith diana otis vincent"},
        {"it", "giulia chiara marco luca eleanor martha serena iris grace edith diana otis vincent"},
        {"pt", "beatriz camila rafael thiago eleanor martha serena iris grace edith diana otis vincent"},
        {"ru", "anastasia natasha dmitri ivan eleanor martha serena iris grace edith diana otis vincent"},
        {"hi", "priya ananya arjun vikram"},
        {"da", "freja mads rasmus"},
        {"fi", "aino helmi eero juho ville"},
        {"fr", "camille chloe manon louis antoine julien mathis etienne"},
        {"ko", "seoyeon minjun jihoon"},
        {"nl", "sanne fenna daan bram joris"},
        {"sv", "astrid elsa oskar"},
        {"sw", "zawadi neema baraka juma"},
        {"tr", "elif zeynep"},
};

QStringList rowLanguages(const VoiceRow *rows, size_t count)
{
    QStringList out;
    for (size_t i = 0; i < count; ++i)
        out << QLatin1String(rows[i].lang);
    out.sort();
    return out;
}

QStringList rowNames(const VoiceRow *rows, size_t count, const QString &lang)
{
    QStringList out;
    for (size_t i = 0; i < count; ++i)
        if (lang.isEmpty() || lang == QLatin1String(rows[i].lang))
            out << QString::fromLatin1(rows[i].names).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    return out;
}

// "GermanTrainAnnouncement" -> "German Train Announcement".
QString spaced(const QString &name)
{
    QString out;
    for (const QChar c : name) {
        if (c.isUpper() && !out.isEmpty())
            out += QLatin1Char(' ');
        out += c;
    }
    if (!out.isEmpty())
        out[0] = out.at(0).toUpper();
    return out;
}

EngineOption seedOption()
{
    return intOption(QStringLiteral("seed"), tr("Seed"), 0, 0, 999999999,
                     tr("0: every take reads differently. Any other number repeats the same reading."));
}

EngineOption chunkSizeOption(int value, int min, int max)
{
    return intOption(QStringLiteral("text_chunk_size"), tr("Characters per piece"), value, min, max,
                     tr("Long scripts are read in pieces of at most this many characters."));
}

EngineOption chunkModeOption(const QString &value)
{
    return choiceOption(QStringLiteral("text_chunk_mode"), tr("Where to split long text"),
                        {QStringLiteral("default"), QStringLiteral("tag_aware"), QStringLiteral("japanese"),
                         QStringLiteral("endline")},
                        {tr("Automatic"), tr("Keep tags whole"), tr("Japanese"), tr("At line ends")}, value);
}

EngineOption deviceOption()
{
    return choiceOption(QStringLiteral("device"), tr("Run on"),
                        {QStringLiteral("auto"), QStringLiteral("cpu")},
                        {tr("Graphics card if there is one"), tr("Processor")}, QStringLiteral("auto"));
}

// --request-option name=value for each of `names` the user's settings hold.
void addRequestOptions(QStringList &args, const QVariantMap &options, const QStringList &names)
{
    for (const QString &name : names) {
        const QVariant v = options.value(name);
        if (!v.isValid())
            continue;
        args << QStringLiteral("--request-option")
             << name + QLatin1Char('=')
                    + (v.typeId() == QMetaType::Double ? QString::number(v.toDouble(), 'g', 6) : v.toString());
    }
}

class AudioCppEngine : public TtsEngine
{
public:
    bool isInstalled() const override
    {
        return !dafin::music::enginePath().isEmpty() && !modelFile().isEmpty();
    }

    SpeakResult speak(const SpeakRequest &r, const std::function<bool(double)> &progress,
                      QString *err) override
    {
        SpeakResult out;
        out.sampleRate = sampleRate();
        bool graphics = false;
        const QString exe = dafin::music::enginePath(&graphics);
        const QString model = modelFile();
        if (exe.isEmpty() || model.isEmpty()) {
            *err = tr("Install %1 and its engine from Add-ons for speech.").arg(name());
            return out;
        }
        QTemporaryDir dir;
        if (!dir.isValid()) {
            *err = tr("Could not create a temporary folder.");
            return out;
        }
        QStringList voice;
        if (!voiceArguments(r, dir.path(), &voice, err))
            return out;
        const bool onCard = graphics && r.options.value(QStringLiteral("device")).toString()
                                            != QLatin1String("cpu");
        // A fixed seed from the settings wins over the take's own.
        const qint64 fixed = r.options.value(QStringLiteral("seed")).toLongLong();
        const qint64 seed = fixed > 0 ? fixed : qint64(r.delivery.seed);

        int piece = 0;
        out.pcm = speakWithPauses(
            r, out.sampleRate, nativePace(),
            [&](const QString &text, double from, double span, QString *e) {
                const QString wav = QDir(dir.path()).filePath(QStringLiteral("%1.wav").arg(piece++));
                QStringList args{QStringLiteral("--family"), family(),
                                 QStringLiteral("--model"), model,
                                 QStringLiteral("--backend"), onCard ? QStringLiteral("vulkan") : QStringLiteral("cpu"),
                                 QStringLiteral("--threads"),
                                 QString::number(std::max(1, QThread::idealThreadCount() - 1))};
                args += voice;
                args += modelArguments(r);
                args << QStringLiteral("--text") << scriptText(r, text) << QStringLiteral("--out") << wav;
                if (seed > 0)
                    args << QStringLiteral("--seed") << QString::number(seed);
                args << QStringLiteral("--log");
                if (!run(exe, args, progress, from, span, e))
                    return std::vector<float>{};
                std::vector<float> pcm = drift::readMono(wav, 0, -1, sampleRate());
                if (pcm.empty() && e)
                    *e = tr("%1 finished without writing any speech.").arg(name());
                return pcm;
            },
            err);
        return out;
    }

protected:
    virtual QString family() const = 0;
    virtual QString modelFile() const = 0;
    virtual int sampleRate() const = 0;
    virtual bool nativePace() const { return false; }
    // --task and whatever says who reads.
    virtual bool voiceArguments(const SpeakRequest &r, const QString &tempDir, QStringList *args,
                                QString *err) = 0;
    virtual QStringList modelArguments(const SpeakRequest &r) const = 0;
    virtual QString scriptText(const SpeakRequest &r, const QString &text) const
    {
        Q_UNUSED(r)
        return text;
    }

    // Cloning needs the recording and the exact words in it: typed by the user, else heard by
    // Dafin's speech recognition once and remembered for that voice.
    bool cloneArguments(const SpeakRequest &r, const QString &tempDir, QStringList *args, QString *err)
    {
        const QString recording = VoiceLibrary::recordingFor(r.voiceId, r.tone);
        if (recording.isEmpty()) {
            *err = tr("That voice has no recording to copy.");
            return false;
        }
        const std::vector<float> pcm = drift::readMono(recording, 0, 20 * drift::kUsPerSecond, 24000);
        if (pcm.empty()) {
            *err = tr("The voice recording could not be read.");
            return false;
        }
        const QString wav = QDir(tempDir).filePath(QStringLiteral("reference.wav"));
        if (!writeReferenceWav(wav, pcm, 24000)) {
            *err = tr("Could not write the temporary voice file.");
            return false;
        }
        QString words = r.options.value(QStringLiteral("reference_text")).toString().simplified();
        if (words.isEmpty() || !r.tone.isEmpty()) {
            const QString key = QStringLiteral("tts/heard/") + r.voiceId
                + (r.tone.isEmpty() ? QString() : QLatin1Char('.') + r.tone);
            QSettings settings;
            words = settings.value(key).toString();
            if (words.isEmpty() && drift::WhisperTranscriber::modelPresent()) {
                const auto heard = drift::WhisperTranscriber::instance().transcribe(
                    drift::readMono(wav, 0, -1, 16000), {});
                QStringList lines;
                for (const auto &cue : heard.cues)
                    lines << cue.text.simplified();
                words = lines.join(QLatin1Char(' ')).simplified();
                if (heard.ok && !words.isEmpty())
                    settings.setValue(key, words);
            }
        }
        if (words.isEmpty()) {
            *err = tr("%1 needs the words said in the voice recording. Write them under Voice options, "
                      "or install speech recognition so Dafin can write them itself.")
                       .arg(name());
            return false;
        }
        *args = {QStringLiteral("--task"), QStringLiteral("clon"), QStringLiteral("--voice-ref"), wav,
                 QStringLiteral("--reference-text"), words};
        return true;
    }

private:
    static bool writeReferenceWav(const QString &path, const std::vector<float> &pcm, int rate);

    bool run(const QString &exe, const QStringList &args, const std::function<bool(double)> &progress,
             double from, double span, QString *err) const
    {
#if !QT_CONFIG(process)
        *err = tr("This device cannot run the voice engine.");
        return false;
#else
        QProcess process;
        process.setProgram(exe);
        process.setArguments(args);
        process.setWorkingDirectory(QFileInfo(exe).absolutePath());
#ifdef Q_OS_LINUX
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        const QString libs = QFileInfo(exe).absolutePath();
        const QString old = env.value(QStringLiteral("LD_LIBRARY_PATH"));
        env.insert(QStringLiteral("LD_LIBRARY_PATH"), old.isEmpty() ? libs : libs + QLatin1Char(':') + old);
        process.setProcessEnvironment(env);
        QFile::setPermissions(exe, QFile::permissions(exe) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
#endif
        process.setProcessChannelMode(QProcess::MergedChannels);
        process.start();
        if (!process.waitForStarted(30000)) {
            *err = tr("The voice engine could not start: %1").arg(process.errorString());
            return false;
        }
        QElapsedTimer clock;
        clock.start();
        QByteArray tail;
        while (!process.waitForFinished(200)) {
            tail = (tail + process.readAll()).right(4000);
            // No real progress to read: move slowly towards the end of this piece.
            const double done = double(clock.elapsed()) / double(clock.elapsed() + 20000);
            if (progress && !progress(from + span * done)) {
                process.kill();
                process.waitForFinished(5000);
                return false; // cancelled: *err stays empty
            }
            if (process.state() == QProcess::NotRunning)
                break;
        }
        tail = (tail + process.readAll()).right(4000);
        if (process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0)
            return true;
        const QString log = QString::fromLocal8Bit(tail);
        qWarning("[tts] %s failed (%d): %s", qUtf8Printable(family()), process.exitCode(),
                 qUtf8Printable(log.right(800)));
        const QStringList lines = log.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        *err = tr("The voice engine stopped (code %1): %2")
                   .arg(process.exitCode())
                   .arg(lines.isEmpty() ? QString() : lines.last().trimmed().left(160));
        return false;
#endif
    }
};

bool AudioCppEngine::writeReferenceWav(const QString &path, const std::vector<float> &pcm, int rate)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    const quint32 dataBytes = quint32(pcm.size() * 2);
    out.writeRawData("RIFF", 4);
    out << quint32(36 + dataBytes);
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(16) << quint16(1) << quint16(1) << quint32(rate) << quint32(rate * 2) << quint16(2)
        << quint16(16);
    out.writeRawData("data", 4);
    out << dataBytes;
    for (const float v : pcm)
        out << qint16(std::clamp(v, -1.0f, 1.0f) * 32767.0f);
    return out.status() == QDataStream::Ok;
}

// ---- Audio8-TTS ------------------------------------------------------------------------------

const QString kAudio8Own = QStringLiteral("audio8:own");

class Audio8Engine final : public AudioCppEngine
{
public:
    QString id() const override { return QStringLiteral("audio8"); }
    QString name() const override { return QStringLiteral("Audio8-TTS"); }
    QString blurb() const override
    {
        return tr("Copies a voice from a short recording, or speaks in a voice of its own. 23 languages, "
                  "not Romanian.");
    }
    QStringList addonIds() const override
    {
        return {QStringLiteral("dafin.tts.audio8"), QStringLiteral("dafin.audiocpp.vulkan")};
    }
    QStringList languages() const override
    {
        return QStringLiteral("ar de en es fi fr hi id it ja ko ms nl no pl pt ru sv th tr vi zh")
            .split(QLatin1Char(' '));
    }
    QList<EngineVoice> presetVoices(const QString &) const override
    {
        return {{kAudio8Own, tr("Audio8's own voice")}};
    }
    bool canCopyVoices() const override { return true; }
    bool canUseToneSamples() const override { return true; }
    QList<EngineOption> options(const QString &) const override
    {
        EngineOption words = textOption(QStringLiteral("reference_text"), tr("Words in the voice recording"),
                                        tr("Only when copying a voice. Left empty, Dafin writes them with "
                                           "speech recognition."));
        words.perVoice = true;
        return {words,
                numberOption(QStringLiteral("temperature"), tr("Temperature"), 0.8, 0.05, 2.0, 0.05,
                             tr("Higher varies the reading more.")),
                numberOption(QStringLiteral("top_p"), tr("Top P"), 0.8, 0.05, 1.0, 0.05),
                intOption(QStringLiteral("top_k"), tr("Top K"), 30, 1, 200),
                seedOption(),
                intOption(QStringLiteral("max_tokens"), tr("Longest piece (tokens)"), 1024, 128, 4096),
                chunkSizeOption(200, 50, 800),
                chunkModeOption(QStringLiteral("default")),
                deviceOption()};
    }

protected:
    QString family() const override { return QStringLiteral("audio8_tts"); }
    QString modelFile() const override
    {
        return findFile(QStringLiteral("tts-audio8"), QStringLiteral("audio8-tts-*.gguf"));
    }
    int sampleRate() const override { return 44100; }
    bool voiceArguments(const SpeakRequest &r, const QString &tempDir, QStringList *args,
                        QString *err) override
    {
        if (r.voiceId == kAudio8Own || r.voiceId == QLatin1String("default") || r.voiceId.isEmpty()) {
            *args = {QStringLiteral("--task"), QStringLiteral("tts")};
            return true;
        }
        return cloneArguments(r, tempDir, args, err);
    }
    QStringList modelArguments(const SpeakRequest &r) const override
    {
        QStringList args{QStringLiteral("--language"), r.lang};
        QVariantMap o = r.options;
        // "default" is Audio8's word_budget splitting.
        if (o.value(QStringLiteral("text_chunk_mode")).toString() == QLatin1String("default"))
            o.insert(QStringLiteral("text_chunk_mode"), QStringLiteral("word_budget"));
        addRequestOptions(args, o,
                          {QStringLiteral("temperature"), QStringLiteral("top_p"), QStringLiteral("top_k"),
                           QStringLiteral("max_tokens"), QStringLiteral("text_chunk_size"),
                           QStringLiteral("text_chunk_mode")});
        return args;
    }
};

// ---- Kitten-TTS 2 (1.7B) ---------------------------------------------------------------------

const QString kKitten2Prefix = QStringLiteral("kitten2:");

class KittenTts2Engine final : public AudioCppEngine
{
public:
    QString id() const override { return QStringLiteral("kitten2"); }
    QString name() const override { return QStringLiteral("Kitten-TTS 2"); }
    QString blurb() const override
    {
        return tr("Over 100 prepared voices and voice copying, with emotions, laughs and stress. "
                  "16 languages. Large: best with a graphics card.");
    }
    QStringList addonIds() const override
    {
        return {QStringLiteral("dafin.tts.kitten2"), QStringLiteral("dafin.audiocpp.vulkan")};
    }
    QStringList languages() const override { return rowLanguages(kKitten2Voices, std::size(kKitten2Voices)); }
    QList<EngineVoice> presetVoices(const QString &lang) const override
    {
        QList<EngineVoice> out;
        for (const QString &n : rowNames(kKitten2Voices, std::size(kKitten2Voices), lang))
            out.append({kKitten2Prefix + n, spaced(n)});
        return out;
    }
    bool canCopyVoices() const override { return true; }
    bool canUseToneSamples() const override { return true; }
    bool actsTone(const QString &tone) const override { return !emotionFor(tone).isEmpty(); }
    QList<ScriptTag> scriptTags() const override
    {
        QList<ScriptTag> out;
        for (const char *t : {"laugh", "giggle", "sigh", "gasp", "sob", "growl", "gulp", "scoff", "um", "pause"})
            out.append({QLatin1String(t), QLatin1Char('<') + QLatin1String(t) + QLatin1Char('>')});
        out.append({tr("stress"), QStringLiteral("(((word)))")});
        return out;
    }
    QList<EngineOption> options(const QString &) const override
    {
        EngineOption words = textOption(QStringLiteral("reference_text"), tr("Words in the voice recording"),
                                        tr("Only when copying a voice. Left empty, Dafin writes them with "
                                           "speech recognition."));
        words.perVoice = true;
        return {choiceOption(QStringLiteral("emotion"), tr("Emotion"),
                             {QStringLiteral("none"), QStringLiteral("joyful"), QStringLiteral("excited"),
                              QStringLiteral("surprised"), QStringLiteral("tender"), QStringLiteral("contemplative"),
                              QStringLiteral("mundane"), QStringLiteral("nervous"), QStringLiteral("sad"),
                              QStringLiteral("stern"), QStringLiteral("angry")},
                             {tr("None"), tr("Joyful"), tr("Excited"), tr("Surprised"), tr("Tender"),
                              tr("Contemplative"), tr("Everyday"), tr("Nervous"), tr("Sad"), tr("Stern"),
                              tr("Angry")},
                             QStringLiteral("none"), tr("For the whole script. Coloured words in the script win.")),
                words,
                choiceOption(QStringLiteral("preset"), tr("Sampling preset"),
                             {QStringLiteral("stable"), QStringLiteral("expressive")},
                             {tr("Stable"), tr("Expressive")}, QStringLiteral("stable")),
                toggleOption(QStringLiteral("custom_sampling"), tr("Set the sampling myself"), false,
                             tr("Off: the preset above decides the next four.")),
                numberOption(QStringLiteral("temperature"), tr("Temperature"), 0.8, 0.0, 2.0, 0.05),
                numberOption(QStringLiteral("top_p"), tr("Top P"), 0.9, 0.05, 1.0, 0.05),
                intOption(QStringLiteral("top_k"), tr("Top K"), 50, 0, 200),
                numberOption(QStringLiteral("min_p"), tr("Min P"), 0.05, 0.0, 1.0, 0.01),
                numberOption(QStringLiteral("repetition_penalty"), tr("Repetition penalty"), 1.1, 1.0, 2.0, 0.05),
                seedOption(),
                intOption(QStringLiteral("max_tokens"), tr("Longest piece (tokens, 0: by length)"), 0, 0, 8192),
                chunkSizeOption(380, 32, 1000),
                chunkModeOption(QStringLiteral("tag_aware")),
                deviceOption()};
    }

protected:
    QString family() const override { return QStringLiteral("kitten_tts2"); }
    QString modelFile() const override
    {
        return findFile(QStringLiteral("tts-kitten2"), QStringLiteral("kitten-tts2-*.gguf"));
    }
    int sampleRate() const override { return 24000; }
    bool voiceArguments(const SpeakRequest &r, const QString &tempDir, QStringList *args,
                        QString *err) override
    {
        const bool preset = r.voiceId.startsWith(kKitten2Prefix);
        if (preset || r.voiceId == QLatin1String("default") || r.voiceId.isEmpty()) {
            QString voice = preset ? r.voiceId.mid(kKitten2Prefix.size()) : QString();
            if (voice.isEmpty())
                voice = rowNames(kKitten2Voices, std::size(kKitten2Voices), r.lang).value(0, QStringLiteral("Bruno"));
            *args = {QStringLiteral("--task"), QStringLiteral("tts"), QStringLiteral("--voice-id"), voice};
            return true;
        }
        return cloneArguments(r, tempDir, args, err);
    }
    QStringList modelArguments(const SpeakRequest &r) const override
    {
        QStringList args;
        QStringList names{QStringLiteral("preset"), QStringLiteral("repetition_penalty"),
                          QStringLiteral("text_chunk_size"), QStringLiteral("text_chunk_mode")};
        if (r.options.value(QStringLiteral("custom_sampling")).toBool())
            names << QStringLiteral("temperature") << QStringLiteral("top_p") << QStringLiteral("top_k")
                  << QStringLiteral("min_p");
        if (r.options.value(QStringLiteral("max_tokens")).toInt() > 0)
            names << QStringLiteral("max_tokens");
        addRequestOptions(args, r.options, names);
        return args;
    }
    QString scriptText(const SpeakRequest &r, const QString &text) const override
    {
        QString emotion = emotionFor(r.tone);
        if (emotion.isEmpty())
            emotion = r.options.value(QStringLiteral("emotion")).toString();
        if (emotion.isEmpty() || emotion == QLatin1String("none"))
            return text;
        return QLatin1Char('[') + emotion + QStringLiteral("] ") + text;
    }

private:
    static QString emotionFor(const QString &tone)
    {
        static const QHash<QString, QString> map{
            {QStringLiteral("cheerful"), QStringLiteral("joyful")},
            {QStringLiteral("excited"), QStringLiteral("excited")},
            {QStringLiteral("calm"), QStringLiteral("tender")},
            {QStringLiteral("wistful"), QStringLiteral("contemplative")},
            {QStringLiteral("sad"), QStringLiteral("sad")},
            {QStringLiteral("irritated"), QStringLiteral("stern")},
            {QStringLiteral("furious"), QStringLiteral("angry")},
            {QStringLiteral("nervous"), QStringLiteral("nervous")},
            {QStringLiteral("scared"), QStringLiteral("nervous")},
            {QStringLiteral("surprised"), QStringLiteral("surprised")}};
        return map.value(tone);
    }
};

// ---- Kitten TTS Mini 0.8 and TTS2 Mini -------------------------------------------------------

class KittenSmallEngine : public AudioCppEngine
{
public:
    bool canCopyVoices() const override { return false; }
    bool canUseToneSamples() const override { return false; }
    QString toneLimitation() const override
    {
        return tr("%1 reads with its own voices and has no emotions.").arg(name());
    }
    QList<EngineOption> options(const QString &) const override
    {
        return {seedOption(), chunkSizeOption(400, 50, 1000), chunkModeOption(QStringLiteral("default")),
                deviceOption()};
    }

protected:
    QString family() const override { return QStringLiteral("kitten_tts"); }
    int sampleRate() const override { return 24000; }
    bool nativePace() const override { return true; }
    QStringList modelArguments(const SpeakRequest &r) const override
    {
        QStringList args = espeakOptions();
        args << QStringLiteral("--request-option")
             << QStringLiteral("speed=%1").arg(std::clamp(r.delivery.pace, 0.5, 2.0), 0, 'f', 2);
        addRequestOptions(args, r.options,
                          {QStringLiteral("text_chunk_size"), QStringLiteral("text_chunk_mode")});
        return args;
    }
};

const QString kMiniPrefix = QStringLiteral("kitten:");

class KittenMiniEngine final : public KittenSmallEngine
{
public:
    QString id() const override { return QStringLiteral("kittenmini"); }
    QString name() const override { return QStringLiteral("Kitten TTS Mini"); }
    QString blurb() const override { return tr("Small and quick, runs on any computer. English, eight voices."); }
    QStringList addonIds() const override
    {
        return {QStringLiteral("dafin.tts.kitten-mini"), QStringLiteral("dafin.audiocpp.vulkan")};
    }
    QStringList languages() const override { return {QStringLiteral("en")}; }
    QList<EngineVoice> presetVoices(const QString &) const override
    {
        QList<EngineVoice> out;
        for (const char *n : {"Bella", "Jasper", "Luna", "Bruno", "Rosie", "Hugo", "Kiki", "Leo"})
            out.append({kMiniPrefix + QLatin1String(n), QLatin1String(n)});
        return out;
    }

protected:
    QString modelFile() const override
    {
        return findFile(QStringLiteral("tts-kitten-mini"), QStringLiteral("kitten-tts-mini-*.gguf"));
    }
    bool voiceArguments(const SpeakRequest &r, const QString &, QStringList *args, QString *) override
    {
        const QString voice = r.voiceId.startsWith(kMiniPrefix) ? r.voiceId.mid(kMiniPrefix.size())
                                                                : QStringLiteral("Bella");
        *args = {QStringLiteral("--task"), QStringLiteral("tts"), QStringLiteral("--voice-id"), voice};
        return true;
    }
};

const QString kMini2Prefix = QStringLiteral("kittenmini2:");

class KittenTts2MiniEngine final : public KittenSmallEngine
{
public:
    QString id() const override { return QStringLiteral("kittenmini2"); }
    QString name() const override { return QStringLiteral("Kitten TTS2 Mini"); }
    QString blurb() const override { return tr("Small, runs on any computer. 15 languages with preset voices."); }
    QStringList addonIds() const override
    {
        return {QStringLiteral("dafin.tts.kitten2-mini"), QStringLiteral("dafin.audiocpp.vulkan")};
    }
    QStringList languages() const override
    {
        return rowLanguages(kKittenMini2Voices, std::size(kKittenMini2Voices));
    }
    QList<EngineVoice> presetVoices(const QString &lang) const override
    {
        QList<EngineVoice> out;
        const QStringList codes = lang.isEmpty() ? languages() : QStringList{lang};
        for (const QString &code : codes)
            for (const QString &n : rowNames(kKittenMini2Voices, std::size(kKittenMini2Voices), code))
                out.append({kMini2Prefix + code + QLatin1Char('.') + n, spaced(n)});
        return out;
    }

protected:
    QString modelFile() const override
    {
        return findFile(QStringLiteral("tts-kitten-mini2"), QStringLiteral("kitten-tts-2-mini-*.gguf"));
    }
    bool voiceArguments(const SpeakRequest &r, const QString &, QStringList *args, QString *) override
    {
        // A voice belongs to one language; one left over from another language is replaced.
        const QString wanted = kMini2Prefix + r.lang + QLatin1Char('.');
        const QString voice = r.voiceId.startsWith(wanted)
            ? r.voiceId.mid(kMini2Prefix.size())
            : r.lang + QLatin1Char('.')
                  + rowNames(kKittenMini2Voices, std::size(kKittenMini2Voices), r.lang).value(0);
        *args = {QStringLiteral("--task"), QStringLiteral("tts"), QStringLiteral("--voice-id"), voice,
                 QStringLiteral("--language"), r.lang};
        return true;
    }
};

} // namespace

std::unique_ptr<TtsEngine> makeAudio8Engine()
{
    return std::make_unique<Audio8Engine>();
}

std::unique_ptr<TtsEngine> makeKittenTts2Engine()
{
    return std::make_unique<KittenTts2Engine>();
}

std::unique_ptr<TtsEngine> makeKittenTts2MiniEngine()
{
    return std::make_unique<KittenTts2MiniEngine>();
}

std::unique_ptr<TtsEngine> makeKittenMiniEngine()
{
    return std::make_unique<KittenMiniEngine>();
}

} // namespace dafin::speech
