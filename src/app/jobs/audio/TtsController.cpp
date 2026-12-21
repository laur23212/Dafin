#include "app/jobs/audio/TtsController.h"

#include "app/editor/AppController.h"
#include "app/jobs/JobRegistry.h"
#include "app/jobs/audio/MossTts.h"
#include "app/jobs/audio/VoiceLibrary.h"
#include "engine/addons/AddonRegistry.h"
#include "engine/encode/writers/AudioFileWriter.h"
#include "engine/ml/runtime/OrtRuntime.h"
#include "engine/ml/speech/SpeechAudio.h"
#include "engine/ml/speech/transcription/CtcAligner.h"
#include "engine/ml/speech/tts/SpeechEmphasis.h"

#include <QCoreApplication>
#include <QDir>
#include <QSaveFile>
#include <QDataStream>
#include <QFileInfo>
#include <QFile>
#include <QLocale>
#include <QPointer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QRandomGenerator>
#include <QSettings>
#include <QUrl>
#include <QUuid>

#include <memory>

namespace {

QString slugFor(const QString &text)
{
    QString slug;
    for (const QChar c : text.toLower()) {
        if (c.isLetterOrNumber())
            slug.append(c);
        else if (!slug.isEmpty() && !slug.endsWith(QLatin1Char('-')))
            slug.append(QLatin1Char('-'));
        if (slug.size() >= 24)
            break;
    }
    while (slug.endsWith(QLatin1Char('-')))
        slug.chop(1);
    return slug.isEmpty() ? QStringLiteral("speech") : slug;
}

QString speechPath(const QString &text, const QString &engine = QStringLiteral("speech"))
{
    return QDir(drift::generatedAudioDir())
        .filePath(QStringLiteral("tts-%1-%2-%3.flac")
                      .arg(engine, slugFor(text), QUuid::createUuid().toString(QUuid::Id128).left(8)));
}

// Sample rate of a take saved as WAV (the engines answer at 24 to 48 kHz).
constexpr int kSavedWavRate = 48000;

bool writeWav16(const QString &path, const std::vector<float> &pcm, int rate, QString *err)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        *err = file.errorString();
        return false;
    }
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
        out << qint16(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f));
    if (out.status() != QDataStream::Ok || !file.commit()) {
        *err = file.errorString();
        return false;
    }
    return true;
}

// Mid-sentence joins between parts read from different samples (a tone mark inside a sentence).
// The pieces are generated separately, so each edge is faded and a short gap left between them:
// shorter than the 80 ms used before, which made marked words sound cut off. Judged by ear later.
constexpr int kPartGapMs = 40;
constexpr int kPartFadeMs = 12;

// Dafin: [stress] prototypes, compared by ear before either gets a switch in the UI:
// "aligned" (the default where a word aligner for the language is installed) or "separate".
// DAFIN_EMPHASIS overrides the setting tts/emphasis.
QString emphasisPreference()
{
    const QString env = qEnvironmentVariable("DAFIN_EMPHASIS").toLower();
    if (env == QLatin1String("aligned") || env == QLatin1String("separate"))
        return env;
    const QString saved = QSettings().value(QStringLiteral("tts/emphasis"), QStringLiteral("aligned")).toString();
    return saved == QLatin1String("separate") ? saved : QStringLiteral("aligned");
}

// Separate: the stressed words are their own generation, a little more expressive and louder.
constexpr double kSeparateExtraExpressiveness = 0.35;
constexpr double kSeparateGainDb = 2.0;

// Aligned: finds the stressed words of `text` in `pcm` with the forced aligner and makes them
// louder and slower in place. `ranges` are character ranges of `text`. False with *why set when
// the words could not be found (the audio is then unchanged).
bool stressAligned(std::vector<float> &pcm, int rate, const QString &text,
                   const QList<QPair<qsizetype, qsizetype>> &ranges, const QString &lang, QString *why)
{
    // Pause marks are not spoken: blank them, keeping the offsets.
    QString clean = text;
    static const QRegularExpression pause(QStringLiteral("\\[\\s*pause[^\\]]*\\]"),
                                          QRegularExpression::CaseInsensitiveOption);
    for (auto it = pause.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        clean.replace(m.capturedStart(), m.capturedLength(), QString(m.capturedLength(), QLatin1Char(' ')));
    }
    QStringList words;
    QList<bool> stressed;
    static const QRegularExpression word(QStringLiteral("\\S+"));
    for (auto it = word.globalMatch(clean); it.hasNext();) {
        const auto m = it.next();
        words << m.captured();
        bool hit = false;
        for (const auto &r : ranges)
            hit = hit || (m.capturedStart() < r.second && m.capturedEnd() > r.first);
        stressed << hit;
    }
    if (words.isEmpty() || !stressed.contains(true))
        return true;
    // The aligner wants 16 kHz: round-trip through a temporary file, as the captions do.
    const QString tmp = QDir(QDir::tempPath()).filePath(
        QStringLiteral("dafin-stress-%1.flac").arg(QUuid::createUuid().toString(QUuid::Id128).left(8)));
    QString err;
    if (!VoiceLibrary::writeFlac(tmp, pcm, rate, &err)) {
        *why = err;
        return false;
    }
    const std::vector<float> pcm16 = drift::readMono16k(tmp, 0, -1);
    QFile::remove(tmp);
    if (pcm16.empty() || pcm16.size() > size_t(30 * 16000)) {
        *why = TtsController::tr("Emphasis: the line is too long to find its words (over 30 s); split it.");
        return false;
    }
    const QList<drift::AlignedWord> found = drift::CtcAligner::instance().align(pcm16.data(), pcm16.size(), words, lang);
    if (found.size() != words.size()) {
        *why = TtsController::tr("Emphasis: the stressed words could not be found in the speech.");
        return false;
    }
    // Neighbouring stressed words become one span; applied from the end so offsets stay right.
    QList<QPair<size_t, size_t>> spans;
    for (qsizetype i = 0; i < words.size(); ++i) {
        if (!stressed.at(i) || !found.at(i).aligned)
            continue;
        const size_t a = size_t(drift::usToSeconds(found.at(i).startUs) * rate);
        const size_t b = size_t(drift::usToSeconds(found.at(i).endUs) * rate);
        if (!spans.isEmpty() && a <= spans.last().second + size_t(rate) / 6)
            spans.last().second = std::max(spans.last().second, b);
        else
            spans.append({a, b});
    }
    if (spans.isEmpty()) {
        *why = TtsController::tr("Emphasis: the stressed words could not be found in the speech.");
        return false;
    }
    for (qsizetype i = spans.size() - 1; i >= 0; --i) {
        if (!drift::speech::emphasizeSpan(pcm, rate, spans.at(i).first, spans.at(i).second, {}, &err)) {
            *why = err;
            return false;
        }
    }
    return true;
}

void fadeEdges(std::vector<float> &pcm, int rate, bool in, bool out)
{
    const size_t n = std::min(pcm.size() / 2, size_t(kPartFadeMs) * size_t(rate) / 1000);
    for (size_t i = 0; i < n; ++i) {
        const float g = float(i) / float(n);
        if (in)
            pcm[i] *= g;
        if (out)
            pcm[pcm.size() - 1 - i] *= g;
    }
}

QString jobError(const QJsonObject &job)
{
    const QJsonObject error = job.value(QStringLiteral("error")).toObject();
    return error.value(QStringLiteral("code")).toString() == QLatin1String("cancelled")
               ? QString()
               : error.value(QStringLiteral("message")).toString();
}


struct CueSpeech
{
    QString path;
    QString text;
    drift::TimeUs startUs = 0;
    double cueSeconds = 0.0;
    double speechSeconds = 0.0;
};

} // namespace

TtsController::TtsController(AppController *app, QObject *parent)
    : QObject(parent)
    , m_app(app)
{
    // Chatterbox first: it is the default where it speaks the language.
    m_moss = new dafin::speech::MossServer(this);
    m_engines.push_back(dafin::speech::makeChatterboxEngine(
        &m_engine, [this](QString *err) { return ensureLoaded(err); },
        [this](const QString &voiceId, const QString &tone, QString *err) {
            return m_voices->conditioning(voiceId, err, tone);
        }));
    m_engines.push_back(dafin::speech::makeSupertonicEngine());
    m_engines.push_back(dafin::speech::makeMossEngine(m_moss));
    m_engines.push_back(dafin::speech::makeAudio8Engine());
    m_engines.push_back(dafin::speech::makeKittenTts2Engine());
    m_engines.push_back(dafin::speech::makeKittenTts2MiniEngine());
    m_engines.push_back(dafin::speech::makeKittenMiniEngine());
    m_poll.setInterval(150);
    connect(&m_poll, &QTimer::timeout, this, &TtsController::pollJob);
    refreshAvailability();
}

void TtsController::refreshAvailability()
{
    // Any engine will do.
    bool now = false;
    for (const auto &e : m_engines)
        now = now || e->isInstalled();
    ++m_engineRevision;
    emit enginesChanged();
    if (now == m_available)
        return;
    m_available = now;
    emit availableChanged();
}

void TtsController::setGraphicsMemory(std::function<double()> vramGb)
{
    m_moss->setGraphicsMemory(std::move(vramGb));
}

QStringList TtsController::spokenLanguages() const
{
    QStringList out;
    for (const auto &e : m_engines)
        out.append(e->languages());
    out.removeDuplicates();
    return out;
}

QString TtsController::presetEngine(const QString &voiceId, const QString &lang) const
{
    for (const auto &e : m_engines) {
        const auto presets = e->presetVoices(lang);
        for (const auto &p : presets) {
            if (p.id == voiceId)
                return e->id();
        }
    }
    return {};
}

QVariantList TtsController::engineSummaries(const QString &lang) const
{
    QVariantList out;
    for (const auto &e : m_engines) {
        if (!e->isInstalled() || !e->languages().contains(lang))
            continue;
        QVariantList settings;
        const auto options = e->options(lang);
        for (const dafin::speech::EngineOption &o : options) {
            QVariantMap row{{QStringLiteral("id"), o.id}, {QStringLiteral("default"), o.value}};
            if (!o.choices.isEmpty())
                row.insert(QStringLiteral("choices"), o.choices);
            else if (o.max > o.min) {
                row.insert(QStringLiteral("min"), o.min);
                row.insert(QStringLiteral("max"), o.max);
            }
            settings.append(row);
        }
        QStringList presets;
        const auto voices = e->presetVoices(lang);
        for (const auto &p : voices)
            presets << p.id;
        out.append(QVariantMap{{QStringLiteral("id"), e->id()},
                               {QStringLiteral("name"), e->name()},
                               {QStringLiteral("preset_voices"), presets},
                               {QStringLiteral("options"), settings}});
    }
    return out;
}

QList<dafin::speech::TtsEngine *> TtsController::engineList() const
{
    QList<dafin::speech::TtsEngine *> out;
    for (const auto &e : m_engines)
        out.append(e.get());
    return out;
}

dafin::speech::TtsEngine *TtsController::engineById(const QString &id) const
{
    for (const auto &e : m_engines)
        if (e->id() == id)
            return e.get();
    return nullptr;
}

dafin::speech::TtsEngine *TtsController::engineForLanguage(const QString &lang) const
{
    const QString chosen = QSettings().value(QStringLiteral("tts/engine/") + lang).toString();
    return dafin::speech::pickEngine(engineList(), lang, chosen);
}

void TtsController::setVoices(VoiceLibrary *voices)
{
    m_voices = voices;
    const auto changed = [this] {
        ++m_voiceRevision;
        emit voiceListChanged();
    };
    connect(voices, &QAbstractItemModel::rowsInserted, this, changed);
    connect(voices, &QAbstractItemModel::rowsRemoved, this, changed);
    connect(voices, &QAbstractItemModel::modelReset, this, changed);
    connect(voices, &QAbstractItemModel::dataChanged, this, changed);
}

QVariantList TtsController::voiceChoices(const QString &lang) const
{
    QVariantList out;
    const dafin::speech::TtsEngine *engine = engineForLanguage(lang);
    if (!engine)
        return out;
    for (const dafin::speech::EngineVoice &v : engine->presetVoices(lang))
        out.append(QVariantMap{{QStringLiteral("id"), v.id}, {QStringLiteral("name"), v.name}});
    if (!engine->canCopyVoices() || !m_voices)
        return out;
    for (int row = 0; row < m_voices->rowCount(); ++row) {
        const QModelIndex index = m_voices->index(row);
        const QString id = m_voices->data(index, VoiceLibrary::IdRole).toString();
        // "Default" is Chatterbox's own voice; these engines bring theirs.
        if (!out.isEmpty() && id == QLatin1String("default"))
            continue;
        out.append(QVariantMap{{QStringLiteral("id"), id},
                               {QStringLiteral("name"), m_voices->data(index, VoiceLibrary::NameRole)}});
    }
    return out;
}

namespace {

QString optionKey(const dafin::speech::TtsEngine *engine, const dafin::speech::EngineOption &o,
                  const QString &voiceId)
{
    QString key = QStringLiteral("tts/options/%1/%2").arg(engine->id(), o.id);
    if (o.perVoice)
        key += QLatin1Char('/') + (voiceId.isEmpty() ? QStringLiteral("default") : voiceId);
    return key;
}

} // namespace

QVariantMap TtsController::storedOptions(const dafin::speech::TtsEngine *engine, const QString &lang,
                                         const QString &voiceId) const
{
    if (!engine)
        return {};
    const QSettings settings;
    const QList<dafin::speech::EngineOption> options = engine->options(lang);
    QVariantMap stored;
    for (const dafin::speech::EngineOption &o : options) {
        const QString key = optionKey(engine, o, voiceId);
        if (settings.contains(key))
            stored.insert(o.id, settings.value(key));
    }
    return dafin::speech::optionValues(options, stored);
}

QVariantList TtsController::engineOptions(const QString &lang, const QString &voiceId) const
{
    using Type = dafin::speech::EngineOption::Type;
    QVariantList out;
    const dafin::speech::TtsEngine *engine = engineForLanguage(lang);
    if (!engine)
        return out;
    const QVariantMap values = storedOptions(engine, lang, voiceId);
    for (const dafin::speech::EngineOption &o : engine->options(lang)) {
        static const char *const names[] = {"number", "int", "toggle", "choice", "text"};
        QVariantList choices;
        for (qsizetype i = 0; i < o.choices.size(); ++i)
            choices.append(QVariantMap{{QStringLiteral("value"), o.choices.at(i)},
                                       {QStringLiteral("label"), o.choiceLabels.value(i, o.choices.at(i))}});
        QVariantMap row{{QStringLiteral("id"), o.id},
                        {QStringLiteral("label"), o.label},
                        {QStringLiteral("hint"), o.hint},
                        {QStringLiteral("type"), QLatin1String(names[int(o.type)])},
                        {QStringLiteral("value"), values.value(o.id)},
                        {QStringLiteral("def"), o.value},
                        {QStringLiteral("choices"), choices}};
        if (o.type == Type::Number || o.type == Type::Integer) {
            row.insert(QStringLiteral("min"), o.min);
            row.insert(QStringLiteral("max"), o.max);
            row.insert(QStringLiteral("step"), o.step);
        }
        out.append(row);
    }
    return out;
}

void TtsController::setEngineOption(const QString &lang, const QString &id, const QVariant &value,
                                    const QString &voiceId)
{
    const dafin::speech::TtsEngine *engine = engineForLanguage(lang);
    if (!engine)
        return;
    for (const dafin::speech::EngineOption &o : engine->options(lang)) {
        if (o.id != id)
            continue;
        const QVariant valid = dafin::speech::optionValue(o, value);
        const QString key = optionKey(engine, o, voiceId);
        QSettings settings;
        if (valid == settings.value(key, o.value))
            return;
        // The default is not stored, so a better default later reaches whoever never changed it.
        if (valid == o.value)
            settings.remove(key);
        else
            settings.setValue(key, valid);
        ++m_optionsRevision;
        emit optionsChanged();
        return;
    }
}

void TtsController::resetEngineOptions(const QString &lang, const QString &voiceId)
{
    const dafin::speech::TtsEngine *engine = engineForLanguage(lang);
    if (!engine)
        return;
    QSettings settings;
    for (const dafin::speech::EngineOption &o : engine->options(lang))
        settings.remove(optionKey(engine, o, voiceId));
    ++m_optionsRevision;
    emit optionsChanged();
}

QVariantMap TtsController::engineRow(const dafin::speech::TtsEngine *engine, const QString &lang) const
{
    if (!engine)
        return {};
    QVariantList presets;
    for (const dafin::speech::EngineVoice &v : engine->presetVoices(lang))
        presets.append(QVariantMap{{QStringLiteral("id"), v.id}, {QStringLiteral("name"), v.name}});
    QVariantList tags;
    // Tones the engine performs itself, so the script editor does not ask for a sample of them.
    QStringList acted;
    for (const drift::SpeechTone &tone : drift::speechTones()) {
        if (engine->actsTone(QString::fromUtf8(tone.id)))
            acted << QString::fromUtf8(tone.id);
    }
    for (const dafin::speech::ScriptTag &t : engine->scriptTags())
        tags.append(QVariantMap{{QStringLiteral("label"), t.label}, {QStringLiteral("text"), t.text}});
    return {{QStringLiteral("id"), engine->id()},
            {QStringLiteral("name"), engine->name()},
            {QStringLiteral("blurb"), engine->blurb()},
            {QStringLiteral("installed"), engine->isInstalled()},
            {QStringLiteral("languages"), engine->languages()},
            {QStringLiteral("canCopyVoices"), engine->canCopyVoices()},
            {QStringLiteral("canUseToneSamples"), engine->canUseToneSamples()},
            {QStringLiteral("toneLimitation"), engine->toneLimitation()},
            {QStringLiteral("presets"), presets},
            {QStringLiteral("usesExpressiveness"), engine->usesExpressiveness()},
            {QStringLiteral("scriptTags"), tags},
            {QStringLiteral("actedTones"), acted},
            {QStringLiteral("addonIds"), engine->addonIds()}};
}

QVariantList TtsController::engines() const
{
    QVariantList out;
    for (const auto &e : m_engines)
        out.append(engineRow(e.get()));
    return out;
}

QVariantList TtsController::enginesFor(const QString &lang) const
{
    QVariantList out;
    for (dafin::speech::TtsEngine *e : dafin::speech::enginesFor(engineList(), lang))
        out.append(engineRow(e, lang));
    return out;
}

QVariantMap TtsController::engineFor(const QString &lang) const
{
    return engineRow(engineForLanguage(lang), lang);
}

void TtsController::setEngineFor(const QString &lang, const QString &engineId)
{
    if (lang.isEmpty() || !engineById(engineId))
        return;
    QSettings().setValue(QStringLiteral("tts/engine/") + lang, engineId);
    ++m_engineRevision;
    emit enginesChanged();
}

bool TtsController::moreLanguagesAvailable() const
{
    for (const auto &e : m_engines)
        if (!e->isInstalled())
            return true;
    return false;
}

namespace {

QString speechSamplesDir()
{
    QStringList dirs;
    if (const QString env = qEnvironmentVariable("DAFIN_SPEECH_SAMPLES_DIR"); !env.isEmpty())
        dirs << env;
    const QString app = QCoreApplication::applicationDirPath();
    dirs << app + QStringLiteral("/speech-samples") << app + QStringLiteral("/../Resources/speech-samples");
#ifdef DAFIN_SPEECH_SAMPLES_SOURCE_DIR
    dirs << QStringLiteral(DAFIN_SPEECH_SAMPLES_SOURCE_DIR);
#endif
    for (const QString &dir : std::as_const(dirs))
        if (QFile::exists(QDir(dir).filePath(QStringLiteral("samples.json"))))
            return dir;
    return {};
}

} // namespace

QVariantList TtsController::voiceSamples(const QString &engineId) const
{
    const QString dir = speechSamplesDir();
    if (dir.isEmpty())
        return {};
    QFile f(QDir(dir).filePath(QStringLiteral("samples.json")));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    const QJsonObject texts = root.value(QStringLiteral("text")).toObject();
    // Names in samples.json are English; the presets' own names are translated.
    const auto localName = [](const QString &voice, const QString &fallback) {
        static const QRegularExpression preset(QStringLiteral("^([FM])(\\d+)$"));
        const auto m = preset.match(voice);
        if (!m.hasMatch())
            return voice == QLatin1String("copied") ? tr("Copied voice") : fallback;
        return m.captured(1) == QLatin1String("F") ? tr("Female %1").arg(m.captured(2))
                                                   : tr("Male %1").arg(m.captured(2));
    };
    // Only files inside the folder, whatever the list says.
    const auto inside = [&dir](const QString &rel) -> QString {
        if (rel.isEmpty() || rel.contains(QLatin1String("..")) || QDir::isAbsolutePath(rel))
            return {};
        const QString path = QDir(dir).filePath(rel);
        return QFileInfo(path).isFile() ? path : QString();
    };
    QVariantList out;
    for (const QJsonValue &v : root.value(engineId).toArray()) {
        const QJsonObject o = v.toObject();
        const QString path = inside(o.value(QStringLiteral("file")).toString());
        if (path.isEmpty())
            continue;
        const QString lang = o.value(QStringLiteral("lang")).toString();
        const QString reference = inside(o.value(QStringLiteral("reference")).toString());
        out.append(QVariantMap{
            {QStringLiteral("voice"), o.value(QStringLiteral("voice")).toString()},
            {QStringLiteral("name"), localName(o.value(QStringLiteral("voice")).toString(),
                                               o.value(QStringLiteral("name")).toString())},
            {QStringLiteral("lang"), lang},
            {QStringLiteral("languageName"), QLocale::languageToString(QLocale(lang).language())},
            {QStringLiteral("text"), texts.value(lang).toString()},
            {QStringLiteral("url"), QUrl::fromLocalFile(path).toString()},
            {QStringLiteral("referenceUrl"), reference.isEmpty() ? QString() : QUrl::fromLocalFile(reference).toString()}});
    }
    return out;
}

QString TtsController::noEngineMessage(const QString &lang) const
{
    QStringList could;
    for (const auto &e : m_engines)
        if (e->languages().contains(lang))
            could << e->name();
    const QString language = QLocale::languageToString(QLocale(lang).language());
    return could.isEmpty() ? tr("No voice engine speaks %1.").arg(language)
                           : tr("Install %1 from Add-ons for speech to speak %2.")
                                 .arg(could.join(tr(" or ")), language);
}

QString TtsController::voiceNameFor(const dafin::speech::TtsEngine *engine, const QString &voiceId) const
{
    if (engine)
        for (const dafin::speech::EngineVoice &v : engine->presetVoices())
            if (v.id == voiceId)
                return engine->name() + QStringLiteral(" · ") + v.name;
    return m_voices->nameFor(voiceId);
}

QString TtsController::notesText(const SpeakNotes &notes)
{
    QString out;
    if (!notes.missing.isEmpty())
        out += tr(" Read plainly where this voice has no sample: %1.").arg(notes.missing.join(QStringLiteral(", ")));
    for (const QString &n : notes.notices)
        out += QLatin1Char(' ') + n;
    return out;
}

QString TtsController::lastVoice() const
{
    return QSettings().value(QStringLiteral("tts/voice"), QStringLiteral("default")).toString();
}

QString TtsController::lastLanguage() const
{
    return QSettings().value(QStringLiteral("tts/language"), QStringLiteral("en")).toString();
}

double TtsController::lastExaggeration() const
{
    return QSettings().value(QStringLiteral("tts/exaggeration"), 0.5).toDouble();
}

void TtsController::remember(const QString &voiceId, const QString &lang, double exaggeration)
{
    QSettings settings;
    settings.setValue(QStringLiteral("tts/voice"), voiceId);
    settings.setValue(QStringLiteral("tts/language"), lang);
    settings.setValue(QStringLiteral("tts/exaggeration"), exaggeration);
    emit lastUsedChanged();
}

TtsController::~TtsController()
{
    for (const Take &take : std::as_const(m_takes))
        QFile::remove(take.path);
}

double TtsController::lastPace() const
{
    return QSettings().value(QStringLiteral("tts/pace"), 1.0).toDouble();
}

int TtsController::lastLinePauseMs() const
{
    return QSettings().value(QStringLiteral("tts/linePauseMs"), drift::SpeechOptions{}.linePauseMs).toInt();
}

QString TtsController::pronunciations() const
{
    return QSettings().value(QStringLiteral("tts/pronunciations")).toString();
}

void TtsController::setPronunciations(const QString &rules)
{
    if (rules == pronunciations())
        return;
    QSettings().setValue(QStringLiteral("tts/pronunciations"), rules);
    emit pronunciationsChanged();
}

QStringList TtsController::takes() const
{
    QStringList out;
    for (const Take &take : m_takes)
        out << QUrl::fromLocalFile(take.path).toString();
    return out;
}

drift::SpeechOptions TtsController::speechOptions(const QVariantMap &options)
{
    drift::SpeechOptions out;
    out.pace = std::clamp(options.value(QStringLiteral("pace"), out.pace).toDouble(), 0.5, 2.0);
    out.linePauseMs = std::clamp(options.value(QStringLiteral("linePauseMs"), out.linePauseMs).toInt(), 0, 10000);
    return out;
}

void TtsController::rememberDelivery(const drift::SpeechOptions &options)
{
    QSettings settings;
    settings.setValue(QStringLiteral("tts/pace"), options.pace);
    settings.setValue(QStringLiteral("tts/linePauseMs"), options.linePauseMs);
    emit lastUsedChanged();
}

QVariantList TtsController::languageOptions() const
{
    QVariantList out;
    QStringList codes = dafin::speech::installedLanguages(engineList());
    if (codes.isEmpty())
        codes = drift::ChatterboxTts::supportedLanguages(); // nothing installed yet: what the default speaks
    for (const QString &code : std::as_const(codes)) {
        out.append(QVariantMap{{QStringLiteral("code"), code},
                               {QStringLiteral("label"), QLocale::languageToString(QLocale(code).language())}});
    }
    return out;
}

bool TtsController::ensureLoaded(QString *err)
{
    if (m_loaded.load())
        return true;
    m_loading.store(true);
    const bool ok = m_engine.load(err);
    m_loaded.store(ok);
    m_loading.store(false);
    return ok;
}

void TtsController::setStatus(const QString &status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void TtsController::pollJob()
{
    if (m_shownLoaded != m_loaded.load() || m_shownLoading != m_loading.load()) {
        m_shownLoaded = m_loaded.load();
        m_shownLoading = m_loading.load();
        emit loadStateChanged();
    }
    if (!m_jobId.isEmpty()) {
        const QJsonObject job = m_app->m_jobs->job(m_jobId);
        const double progress = job.value(QStringLiteral("progress")).toDouble();
        if (!qFuzzyCompare(1.0 + progress, 1.0 + m_progress)) {
            m_progress = progress;
            emit progressChanged();
        }
        const QString status = job.value(QStringLiteral("status")).toString();
        if (!status.isEmpty())
            setStatus(status);
    }
    if (m_jobId.isEmpty() && m_loadJobId.isEmpty() && !m_loading.load())
        m_poll.stop();
}

void TtsController::endJob()
{
    m_jobId.clear();
    m_running = false;
    m_progress = 0.0;
    emit runningChanged();
    emit progressChanged();
    pollJob();
}

void TtsController::warmUp()
{
    // Only Chatterbox takes a minute to load; the others start when first used.
    const dafin::speech::TtsEngine *chatterbox = engineById(QStringLiteral("chatterbox"));
    if (!chatterbox || !chatterbox->isInstalled() || m_loaded.load() || m_loading.load() || !m_loadJobId.isEmpty())
        return;
    m_loading.store(true);
    const QPointer<TtsController> self(this);
    m_loadJobId = m_app->m_jobs->start(
        QStringLiteral("tts-load"), QStringLiteral("chatterbox"), JobRegistry::Lane::Model,
        [this](JobContext &ctx) {
            ctx.progress(0.0, QStringLiteral("Loading voice model…"));
            QString err;
            if (!ensureLoaded(&err))
                return ctx.fail(QStringLiteral("internal"), err);
            ctx.succeed({});
        },
        [self](const QJsonObject &job) {
            if (!self)
                return QJsonObject{};
            self->m_loadJobId.clear();
            self->pollJob();
            if (!job.value(QStringLiteral("ok")).toBool())
                emit self->finished(false, jobError(job));
            return QJsonObject{};
        });
    m_poll.start();
    pollJob();
}

void TtsController::cancel()
{
    if (!m_jobId.isEmpty())
        m_app->m_jobs->cancel(m_jobId);
}

std::vector<float> TtsController::speak(JobContext &ctx, dafin::speech::TtsEngine *engine, const QString &script,
                                        const QString &voiceId, const QString &lang, double exaggeration,
                                        const drift::SpeechOptions &options, const QString &rules,
                                        double base, double span, const QString &status, SpeakNotes *notes,
                                        int *rate, QString *err)
{
    if (!engine) {
        *err = noEngineMessage(lang);
        return {};
    }
    const QList<drift::ScriptPart> parts = drift::splitByTone(script);
    if (parts.isEmpty()) {
        *err = QStringLiteral("There is nothing to say in this script.");
        return {};
    }
    // Emphasis: aligned only where an aligner for the language is installed.
    bool anyStress = false;
    for (const drift::ScriptPart &part : parts)
        anyStress = anyStress || part.stress;
    const bool aligned = anyStress && emphasisPreference() == QLatin1String("aligned")
                      && drift::CtcAligner::modelPresent(lang);
    if (anyStress && !aligned && emphasisPreference() == QLatin1String("aligned") && notes) {
        notes->notices.append(tr("Emphasis: there is no word aligner for %1, so stressed words were read on their own.")
                                  .arg(QLocale::languageToString(QLocale(lang).language())));
    }
    // What is generated in one go. Aligned: stressed words stay inside their sentence and are
    // marked by character range; separate: they are their own piece.
    struct Piece
    {
        QString text;   // pronunciations applied
        QString sample;
        bool stress = false;
        QList<QPair<qsizetype, qsizetype>> stressed;
    };
    QList<Piece> pieces;
    for (const drift::ScriptPart &part : parts) {
        const QString text = drift::applyPronunciations(part.text, rules);
        if (aligned && !pieces.isEmpty() && pieces.last().sample == part.sample) {
            Piece &p = pieces.last();
            if (part.stress)
                p.stressed.append({p.text.size(), p.text.size() + text.size()});
            p.text += text;
            continue;
        }
        Piece p{text, part.sample, !aligned && part.stress, {}};
        if (aligned && part.stress)
            p.stressed.append({0, text.size()});
        pieces.append(p);
    }

    std::vector<float> out;
    const int count = int(pieces.size());
    for (int i = 0; i < count; ++i) {
        const Piece &piece = pieces.at(i);
        // A mark is read from its sample when the engine takes samples and the voice has one.
        QString tone = piece.sample;
        if (!tone.isEmpty() && !engine->actsTone(tone)
            && (!engine->canUseToneSamples() || VoiceLibrary::recordingFor(voiceId, tone).isEmpty())) {
            const int index = drift::speechToneIndex(tone);
            const QString label = index >= 0 ? drift::speechToneLabel(drift::speechTones()[size_t(index)]) : tone;
            if (notes && !notes->missing.contains(label))
                notes->missing.append(label);
            tone.clear();
        }
        ctx.progress(base + span * i / count, status);
        dafin::speech::SpeakRequest request;
        request.text = piece.text;
        request.lang = lang;
        request.voiceId = voiceId;
        request.tone = tone;
        request.delivery = options;
        request.options = options.engine;
        // Each piece of a take reads differently but repeatably.
        if (options.seed != 0)
            request.delivery.seed = std::max<quint32>(1, options.seed + quint32(i) * 7919u);
        request.expressiveness = piece.stress ? std::min(2.0, exaggeration + kSeparateExtraExpressiveness) : exaggeration;
        dafin::speech::SpeakResult result = engine->speak(
            request,
            [&ctx, base, span, i, count, &status](double p) {
                ctx.progress(base + span * (i + p) / count, status);
                return !ctx.cancelled();
            },
            err);
        if (ctx.cancelled() || result.pcm.empty())
            return {};
        if (notes && !result.notice.isEmpty() && !notes->notices.contains(result.notice))
            notes->notices.append(result.notice);
        if (piece.stress)
            drift::speech::applyGainDb(result.pcm, kSeparateGainDb);
        if (!piece.stressed.isEmpty()) {
            QString why;
            if (!stressAligned(result.pcm, result.sampleRate, piece.text, piece.stressed, lang, &why) && notes
                && !why.isEmpty() && !notes->notices.contains(why))
                notes->notices.append(why);
        }
        *rate = result.sampleRate;
        if (count > 1)
            fadeEdges(result.pcm, result.sampleRate, i > 0, i + 1 < count);
        if (!out.empty())
            out.insert(out.end(), size_t(kPartGapMs) * size_t(result.sampleRate) / 1000, 0.0f);
        out.insert(out.end(), result.pcm.begin(), result.pcm.end());
    }
    return out;
}

void TtsController::synthesize(JobContext &ctx, dafin::speech::TtsEngine *engine, const QString &script,
                               const QString &voiceId, const QString &lang, double exaggeration,
                               const drift::SpeechOptions &options, const QString &rules,
                               const QString &path, SpeakNotes *notes)
{
    QString err;
    ctx.progress(0.0, engine && engine->id() == QLatin1String("chatterbox") ? QStringLiteral("Loading voice model…")
                                                                            : QStringLiteral("Starting the voice engine…"));
    if (ctx.cancelled())
        return;
    int rate = 0;
    const std::vector<float> pcm = speak(ctx, engine, script, voiceId, lang, exaggeration, options, rules, 0.02,
                                         0.95, QStringLiteral("Generating speech…"), notes, &rate, &err);
    if (ctx.cancelled())
        return;
    if (pcm.empty())
        return ctx.fail(QStringLiteral("internal"), err.isEmpty() ? QStringLiteral("No speech was produced") : err);
    if (!VoiceLibrary::writeFlac(path, pcm, rate, &err))
        return ctx.fail(QStringLiteral("internal"), err);
    ctx.succeed({});
}

QString TtsController::generate(const QString &text, const QString &voiceId, const QString &lang,
                                double exaggeration, bool place, double atSeconds, int track,
                                const QVariantMap &options)
{
    const QString script = text.trimmed();
    if (m_running || script.isEmpty())
        return {};
    dafin::speech::TtsEngine *engine = engineForLanguage(lang);
    // The assistant may name an engine for this one reading; the user's choice stays.
    if (dafin::speech::TtsEngine *named = engineById(options.value(QStringLiteral("engineId")).toString());
        named && named->isInstalled() && named->languages().contains(lang))
        engine = named;
    if (!engine) {
        emit finished(false, m_available ? noEngineMessage(lang) : tr("Install a voice model first"));
        return {};
    }
    remember(voiceId, lang, exaggeration);
    // An empty map (the assistant's tools) reads with the defaults and leaves the sliders alone.
    drift::SpeechOptions delivery = speechOptions(options);
    if (options.contains(QStringLiteral("pace")) || options.contains(QStringLiteral("linePauseMs")))
        rememberDelivery(delivery);
    // The user's engine settings, unless the caller (the assistant) names others.
    delivery.engine = storedOptions(engine, lang, voiceId);
    const QVariantMap asked = options.value(QStringLiteral("engine")).toMap();
    if (!asked.isEmpty()) {
        QVariantMap merged = delivery.engine;
        for (auto it = asked.cbegin(); it != asked.cend(); ++it)
            merged.insert(it.key(), it.value());
        delivery.engine = dafin::speech::optionValues(engine->options(lang), merged);
    }
    const QString rules = pronunciations();
    const QString plain = drift::plainSpeechText(script).trimmed();
    const QString path = speechPath(plain, engine->id());
    const QString voiceName = voiceNameFor(engine, voiceId);
    QJsonObject generator{{QStringLiteral("engine"), engine->id()},
                          {QStringLiteral("voice"), voiceName},
                          {QStringLiteral("lang"), lang},
                          {QStringLiteral("exaggeration"), exaggeration},
                          {QStringLiteral("pace"), delivery.pace},
                          {QStringLiteral("text"), plain}};
    if (plain != script)
        generator.insert(QStringLiteral("script"), script);
    if (!delivery.engine.isEmpty())
        generator.insert(QStringLiteral("options"), QJsonObject::fromVariantMap(delivery.engine));
    auto notes = std::make_shared<SpeakNotes>();
    m_running = true;
    m_progress = 0.0;
    emit runningChanged();
    emit progressChanged();
    setStatus(tr("Queued"));
    const QPointer<TtsController> self(this);
    m_jobId = m_app->m_jobs->start(
        QStringLiteral("tts"), engine->id(), JobRegistry::Lane::Model,
        [this, engine, script, voiceId, lang, exaggeration, delivery, rules, path, notes](JobContext &ctx) {
            synthesize(ctx, engine, script, voiceId, lang, exaggeration, delivery, rules, path, notes.get());
        },
        [self, path, generator, place, atSeconds, track, notes](const QJsonObject &job) {
            if (!self)
                return QJsonObject{};
            self->endJob();
            if (!job.value(QStringLiteral("ok")).toBool()) {
                QFile::remove(path);
                const QString message = jobError(job);
                self->setStatus(message.isEmpty() ? tr("Cancelled") : message);
                emit self->finished(false, self->m_status);
                return QJsonObject{};
            }
            const AppController::GeneratedAudioImport imported = self->m_app->importGeneratedAudio(
                path, generator, place, atSeconds >= 0.0 ? atSeconds : self->m_app->playheadSeconds(), track);
            if (!imported.ok) {
                self->setStatus(imported.error);
                emit self->finished(false, imported.error);
                return QJsonObject{};
            }
            self->setStatus((place ? tr("Speech added to the timeline") : tr("Speech added to the media bin"))
                            + notesText(*notes));
            emit self->finished(true, self->m_status);
            QJsonObject result{{QStringLiteral("asset"), imported.assetId}, {QStringLiteral("path"), path}};
            if (imported.durationSeconds >= 0.0)
                result.insert(QStringLiteral("duration"), imported.durationSeconds);
            if (!imported.clipId.isEmpty())
                result.insert(QStringLiteral("clip"), imported.clipId);
            return result;
        });
    m_poll.start();
    return m_jobId;
}

QString TtsController::voiceoverFromSubtitles(int trackIndex, int clipIndex, const QString &voiceId,
                                              const QString &lang, double exaggeration,
                                              const QVariantMap &options)
{
    if (m_running)
        return {};
    dafin::speech::TtsEngine *engine = engineForLanguage(lang);
    if (!engine) {
        emit finished(false, m_available ? noEngineMessage(lang) : tr("Install a voice model first"));
        return {};
    }
    if (!m_app->isValidClipIndex(trackIndex, clipIndex)
        || m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex).type != drift::ClipType::Subtitle) {
        emit finished(false, tr("Select a subtitle clip first"));
        return {};
    }
    const drift::Clip &clip = m_app->m_project.tracks().at(trackIndex).clips.at(clipIndex);
    const drift::TimeUs clipStartUs = clip.timelineStart;
    auto lines = std::make_shared<QList<CueSpeech>>();
    for (const drift::SubtitleCue &cue : clip.subtitleCues) {
        // Line breaks inside a caption are layout, not pauses; tone marks and [pause] still count.
        const QString text = cue.text.simplified();
        if (drift::plainSpeechText(text).trimmed().isEmpty())
            continue;
        lines->append({speechPath(drift::plainSpeechText(text), engine->id()), text, cue.startUs,
                       drift::usToSeconds(cue.endUs - cue.startUs), 0.0});
    }
    if (lines->isEmpty()) {
        emit finished(false, tr("This subtitle clip has no text to speak"));
        return {};
    }
    remember(voiceId, lang, exaggeration);
    // Dafin: style, pace and line pauses as in the Speech tab (the defaults when none are given).
    drift::SpeechOptions delivery = speechOptions(options);
    delivery.engine = storedOptions(engine, lang, voiceId);
    const QString voiceName = voiceNameFor(engine, voiceId);
    const QString engineId = engine->id();
    auto notes = std::make_shared<SpeakNotes>();
    m_running = true;
    m_progress = 0.0;
    emit runningChanged();
    emit progressChanged();
    setStatus(tr("Queued"));
    const QPointer<TtsController> self(this);
    const QString rules = pronunciations();
    m_jobId = m_app->m_jobs->start(
        QStringLiteral("tts"), engineId, JobRegistry::Lane::Model,
        [this, engine, lines, voiceId, lang, exaggeration, delivery, rules, notes](JobContext &ctx) {
            QString err;
            const int count = static_cast<int>(lines->size());
            for (int i = 0; i < count; ++i) {
                CueSpeech &line = (*lines)[i];
                int rate = 0;
                const std::vector<float> pcm = speak(
                    ctx, engine, line.text, voiceId, lang, exaggeration, delivery, rules,
                    0.02 + 0.97 * i / count, 0.97 / count,
                    QStringLiteral("Speaking line %1 of %2…").arg(i + 1).arg(count), notes.get(), &rate, &err);
                if (ctx.cancelled())
                    return;
                if (pcm.empty())
                    return ctx.fail(QStringLiteral("internal"),
                                    err.isEmpty() ? QStringLiteral("No speech was produced") : err);
                if (!VoiceLibrary::writeFlac(line.path, pcm, rate, &err))
                    return ctx.fail(QStringLiteral("internal"), err);
                line.speechSeconds = static_cast<double>(pcm.size()) / rate;
            }
            ctx.succeed({});
        },
        [self, lines, lang, exaggeration, voiceName, engineId, clipStartUs, delivery, notes](const QJsonObject &job) {
            if (!self)
                return QJsonObject{};
            self->endJob();
            if (!job.value(QStringLiteral("ok")).toBool()) {
                for (const CueSpeech &line : std::as_const(*lines))
                    QFile::remove(line.path);
                const QString message = jobError(job);
                self->setStatus(message.isEmpty() ? tr("Cancelled") : message);
                emit self->finished(false, self->m_status);
                return QJsonObject{};
            }
            QList<AppController::GeneratedAudioPlacement> placements;
            int longer = 0;
            for (const CueSpeech &line : std::as_const(*lines)) {
                QJsonObject generator{{QStringLiteral("engine"), engineId},
                                      {QStringLiteral("voice"), voiceName},
                                      {QStringLiteral("lang"), lang},
                                      {QStringLiteral("exaggeration"), exaggeration},
                                      {QStringLiteral("pace"), delivery.pace},
                                      {QStringLiteral("text"), drift::plainSpeechText(line.text)}};
                if (drift::plainSpeechText(line.text) != line.text)
                    generator.insert(QStringLiteral("script"), line.text);
                if (!self->m_app->importGeneratedAudio(line.path, generator, false, 0.0, -1).ok)
                    continue;
                placements.append({line.path, drift::usToSeconds(clipStartUs + line.startUs)});
                if (line.speechSeconds > line.cueSeconds)
                    ++longer;
            }
            const int placed = self->m_app->placeGeneratedAudioOnNewTracks(placements, tr("Generate voiceover"));
            if (placed == 0) {
                self->setStatus(tr("Could not add the voiceover"));
                emit self->finished(false, self->m_status);
                return QJsonObject{};
            }
            QString message = tr("Generated %n line(s)", nullptr, placed);
            if (longer > 0)
                message += tr("; %n ran longer than their captions", nullptr, longer);
            message += notesText(*notes);
            self->setStatus(message);
            emit self->finished(true, message);
            return QJsonObject{{QStringLiteral("placed"), placed}, {QStringLiteral("longer"), longer}};
        });
    m_poll.start();
    return m_jobId;
}

QString TtsController::takeKeyFor(const QString &text, const QString &voiceId, const QString &lang,
                                  double exaggeration, const drift::SpeechOptions &options) const
{
    const dafin::speech::TtsEngine *engine = engineForLanguage(lang);
    return QStringList{text.trimmed(), engine ? engine->id() : QString(), voiceId, lang,
                       QString::number(exaggeration, 'f', 3),
                       QString::number(options.pace, 'f', 3), QString::number(options.linePauseMs),
                       pronunciations(),
                       QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(options.engine))
                                             .toJson(QJsonDocument::Compact))}
        .join(QChar(0x1f));
}

void TtsController::dropTakes()
{
    m_takesKey.clear();
    if (m_takes.isEmpty())
        return;
    for (const Take &take : std::as_const(m_takes))
        QFile::remove(take.path);
    m_takes.clear();
    emit takesChanged();
}

QString TtsController::preview(const QString &text, const QString &voiceId, const QString &lang,
                               double exaggeration, const QVariantMap &options)
{
    const QString script = text.trimmed();
    if (m_running || script.isEmpty())
        return {};
    dafin::speech::TtsEngine *engine = engineForLanguage(lang);
    if (!engine) {
        emit finished(false, m_available ? noEngineMessage(lang) : tr("Install a voice model first"));
        return {};
    }
    remember(voiceId, lang, exaggeration);
    drift::SpeechOptions delivery = speechOptions(options);
    rememberDelivery(delivery);
    delivery.engine = storedOptions(engine, lang, voiceId);
    const QString key = takeKeyFor(script, voiceId, lang, exaggeration, delivery);
    if (key != m_takesKey)
        dropTakes();
    // The first take is the model's most likely reading; the next ones stray from it.
    if (!m_takes.isEmpty())
        delivery.seed = QRandomGenerator::global()->bounded(1u, 0x7fffffffu);
    const QString rules = pronunciations();
    const QString path = speechPath(drift::plainSpeechText(script), engine->id());
    auto notes = std::make_shared<SpeakNotes>();
    m_running = true;
    m_progress = 0.0;
    emit runningChanged();
    emit progressChanged();
    setStatus(tr("Queued"));
    const QPointer<TtsController> self(this);
    m_jobId = m_app->m_jobs->start(
        QStringLiteral("tts-preview"), engine->id(), JobRegistry::Lane::Model,
        [this, engine, script, voiceId, lang, exaggeration, delivery, rules, path, notes](JobContext &ctx) {
            synthesize(ctx, engine, script, voiceId, lang, exaggeration, delivery, rules, path, notes.get());
        },
        [self, path, key, notes, seed = delivery.seed](const QJsonObject &job) {
            if (!self)
                return QJsonObject{};
            self->endJob();
            if (!job.value(QStringLiteral("ok")).toBool()) {
                QFile::remove(path);
                const QString message = jobError(job);
                self->setStatus(message.isEmpty() ? tr("Cancelled") : message);
                emit self->finished(false, self->m_status);
                return QJsonObject{};
            }
            while (self->m_takes.size() >= kMaxTakes)
                QFile::remove(self->m_takes.takeFirst().path);
            self->m_takes.append({path, seed});
            self->m_takesKey = key;
            emit self->takesChanged();
            self->setStatus(tr("Preview ready") + notesText(*notes));
            emit self->previewReady(QUrl::fromLocalFile(path).toString());
            return QJsonObject{{QStringLiteral("path"), path}};
        });
    m_poll.start();
    return m_jobId;
}

QString TtsController::placeTake(const QString &text, const QString &voiceId, const QString &lang,
                                 double exaggeration, const QVariantMap &options, int take, bool place)
{
    const QString script = text.trimmed();
    if (m_running || script.isEmpty())
        return {};
    drift::SpeechOptions delivery = speechOptions(options);
    delivery.engine = storedOptions(engineForLanguage(lang), lang, voiceId);
    if (take >= 0 && take < m_takes.size() && QFile::exists(m_takes.at(take).path)
        && m_takesKey == takeKeyFor(script, voiceId, lang, exaggeration, delivery)) {
        // The project gets its own copy, so the take can still be heard and inserted again.
        const QString plain = drift::plainSpeechText(script).trimmed();
        dafin::speech::TtsEngine *engine = engineForLanguage(lang);
        const QString engineId = engine ? engine->id() : QStringLiteral("speech");
        const QString path = speechPath(plain, engineId);
        if (!QFile::copy(m_takes.at(take).path, path)) {
            setStatus(tr("Could not add the voiceover"));
            emit finished(false, m_status);
            return {};
        }
        QJsonObject generator{{QStringLiteral("engine"), engineId},
                              {QStringLiteral("voice"), voiceNameFor(engine, voiceId)},
                              {QStringLiteral("lang"), lang},
                              {QStringLiteral("exaggeration"), exaggeration},
                              {QStringLiteral("pace"), delivery.pace},
                              {QStringLiteral("seed"), qint64(m_takes.at(take).seed)},
                              {QStringLiteral("text"), plain}};
        if (plain != script)
            generator.insert(QStringLiteral("script"), script);
        const AppController::GeneratedAudioImport imported = m_app->importGeneratedAudio(
            path, generator, place, m_app->playheadSeconds(), -1);
        if (!imported.ok) {
            QFile::remove(path);
            setStatus(imported.error);
            emit finished(false, imported.error);
            return {};
        }
        setStatus(place ? tr("Speech added to the timeline")
                        : tr("Speech added to the media bin: drag it onto the timeline"));
        emit finished(true, m_status);
        return QStringLiteral("preview");
    }
    return generate(script, voiceId, lang, exaggeration, place, -1.0, -1,
                    {{QStringLiteral("pace"), delivery.pace},
                     {QStringLiteral("linePauseMs"), delivery.linePauseMs}});
}

QString TtsController::insertAtPlayhead(const QString &text, const QString &voiceId,
                                        const QString &lang, double exaggeration,
                                        const QVariantMap &options, int take)
{
    return placeTake(text, voiceId, lang, exaggeration, options, take, true);
}

QString TtsController::addToMedia(const QString &text, const QString &voiceId, const QString &lang,
                                  double exaggeration, const QVariantMap &options, int take)
{
    return placeTake(text, voiceId, lang, exaggeration, options, take, false);
}

bool TtsController::saveTake(int take, const QUrl &destination)
{
    const QString target = destination.toLocalFile();
    const auto fail = [this](const QString &message) {
        setStatus(message);
        emit finished(false, message);
        return false;
    };
    if (take < 0 || take >= m_takes.size() || !QFile::exists(m_takes.at(take).path))
        return fail(tr("Make a preview first"));
    if (target.isEmpty())
        return false;
    const QString source = m_takes.at(take).path;
    QString err;
    if (target.endsWith(QLatin1String(".wav"), Qt::CaseInsensitive)) {
        const std::vector<float> pcm = drift::readMono(source, 0, -1, kSavedWavRate);
        if (pcm.empty() || !writeWav16(target, pcm, kSavedWavRate, &err))
            return fail(tr("Could not save the file: %1").arg(err));
    } else {
        if (QFile::exists(target))
            QFile::remove(target);
        if (!QFile::copy(source, target))
            return fail(tr("Could not save the file"));
    }
    setStatus(tr("Saved to %1").arg(QDir::toNativeSeparators(target)));
    emit finished(true, m_status);
    return true;
}

QVariantList TtsController::toneCatalog() const
{
    QVariantList out;
    for (const drift::SpeechTone &tone : drift::speechTones()) {
        out.append(QVariantMap{{QStringLiteral("id"), QString::fromUtf8(tone.id)},
                               {QStringLiteral("label"), drift::speechToneLabel(tone)},
                               {QStringLiteral("family"), QString::fromUtf8(tone.family)},
                               {QStringLiteral("color"), QString::fromUtf8(tone.color)},
                               {QStringLiteral("style"), tone.style},
                               {QStringLiteral("hint"), drift::speechToneHint(tone)}});
    }
    return out;
}

QString TtsController::plainText(const QString &script) const
{
    return drift::plainSpeechText(script);
}

QStringList TtsController::missingTones(const QString &script, const QString &voiceId) const
{
    const QStringList have = m_voices->tonesOf(voiceId);
    QStringList out;
    for (const drift::ScriptPart &part : drift::splitByTone(script)) {
        if (part.sample.isEmpty() || have.contains(part.sample))
            continue;
        const QString label = drift::speechToneLabel(drift::speechTones()[size_t(drift::speechToneIndex(part.sample))]);
        if (!out.contains(label))
            out << label;
    }
    return out;
}

bool TtsController::hasSuggestions(const QString &script) const
{
    return keepSuggestions(script) != drift::buildToned(drift::parseToned(script));
}

QString TtsController::keepSuggestions(const QString &script) const
{
    return drift::keepToneSuggestions(script);
}

QString TtsController::dropSuggestions(const QString &script) const
{
    return drift::dropToneSuggestions(script);
}

void TtsController::setSuggesting(bool on)
{
    if (m_suggesting == on)
        return;
    m_suggesting = on;
    emit suggestingChanged();
}

void TtsController::cancelSuggestion()
{
    ++m_suggestGeneration;
    if (m_suggestReply)
        m_suggestReply->abort();
    setSuggesting(false);
}

void TtsController::suggestTones(const QString &script, const QString &voiceId, const QString &lang)
{
    if (m_suggesting)
        return;
    if (!m_localChat.available || !m_localChat.start || !m_localChat.available()) {
        emit suggestionFailed(tr("Tone suggestions need the built-in AI (Qwen). It is free, runs on this "
                                 "computer and needs no account: install it in Extras."));
        return;
    }
    const QString plain = drift::plainSpeechText(script);
    if (plain.trimmed().isEmpty())
        return;
    const QStringList allowed = m_voices->tonesOf(voiceId);
    if (allowed.isEmpty()) {
        emit suggestionFailed(tr("This voice has no tone or style samples yet, so there is nothing to pick "
                                 "from. Add one with the … button next to the voice."));
        return;
    }
    QStringList labels;
    for (const QString &id : allowed) {
        const drift::SpeechTone &tone = drift::speechTones()[size_t(drift::speechToneIndex(id))];
        labels << QStringLiteral("- %1: %2 (%3)").arg(id, QString::fromUtf8(tone.label),
                                                       QString::fromUtf8(tone.hint));
    }
    const QString system = QStringLiteral(
        "You direct a voice actor. You mark how each part of a voice-over script should be read, using "
        "only these labels:\n%1\n\n"
        "Wrap a phrase or sentence in [label]...[/label]. A reading style may contain an emotion inside "
        "it. Leave text unmarked when no label clearly fits; most scripts need only a few marks. Do not "
        "mark single words. Never add, remove, change or reorder any word, number or punctuation, and "
        "keep any [pause ...] as it is. Answer with the marked script only, nothing else.")
                               .arg(labels.join(QLatin1Char('\n')));
    const QString user = QStringLiteral("Language: %1\n\nScript:\n%2").arg(lang, plain);

    setSuggesting(true);
    const int generation = ++m_suggestGeneration;
    const QPointer<TtsController> self(this);
    m_localChat.start([self, generation, script, allowed, system, user, plain](
                          bool ok, const QString &baseUrl, const QString &model, const QString &error) {
        if (!self || generation != self->m_suggestGeneration)
            return;
        if (!ok || baseUrl.isEmpty()) {
            self->setSuggesting(false);
            emit self->suggestionFailed(tr("The built-in AI could not start: %1").arg(error));
            return;
        }
        if (!self->m_nam)
            self->m_nam = new QNetworkAccessManager(self);
        QNetworkRequest request(QUrl(baseUrl + QStringLiteral("/chat/completions")));
        request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
        request.setTransferTimeout(180000);
        const QJsonObject body{
            {QStringLiteral("model"), model},
            {QStringLiteral("temperature"), 0.2},
            {QStringLiteral("max_tokens"), int(plain.size()) + 512},
            {QStringLiteral("stream"), false},
            // As AI Assist does with the local server: no thinking, so a small model answers.
            {QStringLiteral("chat_template_kwargs"), QJsonObject{{QStringLiteral("enable_thinking"), false}}},
            {QStringLiteral("messages"),
             QJsonArray{QJsonObject{{QStringLiteral("role"), QStringLiteral("system")}, {QStringLiteral("content"), system}},
                        QJsonObject{{QStringLiteral("role"), QStringLiteral("user")}, {QStringLiteral("content"), user}}}},
        };
        QNetworkReply *reply = self->m_nam->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
        self->m_suggestReply = reply;
        QObject::connect(reply, &QNetworkReply::finished, self, [self, reply, generation, script, allowed] {
            reply->deleteLater();
            if (!self || generation != self->m_suggestGeneration)
                return;
            const QString networkError = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
            self->finishSuggestion(script, allowed, reply->readAll(), networkError);
        });
    });
}

void TtsController::finishSuggestion(const QString &script, const QStringList &allowed, const QByteArray &body,
                                     const QString &networkError)
{
    setSuggesting(false);
    if (!networkError.isEmpty()) {
        emit suggestionFailed(tr("The built-in AI did not answer: %1").arg(networkError));
        return;
    }
    const QJsonArray choices = QJsonDocument::fromJson(body).object().value(QStringLiteral("choices")).toArray();
    QString answer = choices.isEmpty() ? QString()
                                       : choices.first().toObject().value(QStringLiteral("message")).toObject()
                                             .value(QStringLiteral("content")).toString();
    static const QRegularExpression think(QStringLiteral("<think>[\\s\\S]*?</think>"));
    static const QRegularExpression fence(QStringLiteral("^\\s*```[A-Za-z]*\\s*\\n|\\n?\\s*```\\s*$"));
    answer.remove(think);
    answer.remove(fence);
    QString merged;
    int changed = 0;
    if (answer.trimmed().isEmpty() || !drift::mergeToneSuggestion(script, answer, allowed, &merged, &changed)) {
        emit suggestionFailed(tr("The AI changed the words of the script, so its suggestion was not used. "
                                 "Try again, or colour the script by hand."));
        return;
    }
    if (changed == 0) {
        emit suggestionFailed(tr("The AI would read it as it is: nothing to add."));
        return;
    }
    emit toneSuggestion(merged, changed);
}

#include "moc_TtsController.cpp"
