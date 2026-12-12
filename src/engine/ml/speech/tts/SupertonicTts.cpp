#include "engine/ml/speech/tts/SupertonicTts.h"

#include "engine/addons/PackageSearchPaths.h"
#include "engine/ml/runtime/OrtSupport.h"
#include "engine/ml/speech/tts/SupertonicCore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>
#include <optional>
#include <stdexcept>

namespace drift {

namespace {

using drift::ort::ortPath;

const char *const kRequiredFiles[] = {
    "onnx/duration_predictor.onnx", "onnx/text_encoder.onnx", "onnx/vector_estimator.onnx",
    "onnx/vocoder.onnx",            "onnx/tts.json",          "onnx/unicode_indexer.json",
};

constexpr char32_t kCommaBelow = 0x0326;
constexpr char32_t kCedilla = 0x0327;

bool hasVoice(const QString &root)
{
    return !QDir(QDir(root).filePath(QStringLiteral("voice_styles")))
                .entryList({QStringLiteral("*.json")}, QDir::Files)
                .isEmpty();
}

std::optional<QJsonDocument> readJson(const QString &path, QString *err)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (err)
            *err = QStringLiteral("Cannot read ") + QFileInfo(path).fileName();
        return std::nullopt;
    }
    QJsonParseError pe;
    QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError) {
        if (err)
            *err = QStringLiteral("Damaged %1: %2").arg(QFileInfo(path).fileName(), pe.errorString());
        return std::nullopt;
    }
    return doc;
}

// {"dims": [1, a, b], "data": [[[...]]]} flattened.
bool readStyleTensor(const QJsonObject &o, std::vector<float> &data, std::vector<int64_t> &shape)
{
    shape.clear();
    data.clear();
    for (const QJsonValue &v : o.value(QStringLiteral("dims")).toArray())
        shape.push_back(v.toInteger());
    if (shape.size() != 3)
        return false;
    for (const QJsonValue &a : o.value(QStringLiteral("data")).toArray())
        for (const QJsonValue &b : a.toArray())
            for (const QJsonValue &c : b.toArray())
                data.push_back(float(c.toDouble()));
    return true;
}

QString voiceName(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("^([FM])(\\d+)$"));
    const QRegularExpressionMatch m = re.match(id);
    if (!m.hasMatch())
        return id;
    return m.captured(1) == QLatin1String("F")
        ? QCoreApplication::translate("SupertonicTts", "Female %1").arg(m.captured(2))
        : QCoreApplication::translate("SupertonicTts", "Male %1").arg(m.captured(2));
}

// DAFIN_SUPERTONIC_UNKNOWN=drop|lastrow|zero, for comparing Supertone's front ends by ear.
supertonic::Unknown unknownPolicy()
{
    const QString v = qEnvironmentVariable("DAFIN_SUPERTONIC_UNKNOWN").toLower();
    if (v == QLatin1String("lastrow"))
        return supertonic::Unknown::LastRow;
    if (v == QLatin1String("zero"))
        return supertonic::Unknown::Zero;
    return supertonic::Unknown::Drop;
}

} // namespace

QString resolveSupertonicModelDir()
{
    const QStringList roots = PackageSearchPaths::defaultSearchPaths(
        QStringLiteral("DAFIN_SUPERTONIC_MODEL_DIR"), QStringLiteral("models/supertonic-3"),
        QStringLiteral("tts-supertonic"));
    for (const QString &root : roots) {
        bool complete = hasVoice(root);
        for (const char *f : kRequiredFiles)
            complete = complete && QFile::exists(QDir(root).filePath(QLatin1String(f)));
        if (complete)
            return root;
    }
    return {};
}

struct SupertonicTts::Impl
{
    bool loaded = false;
    QString modelDir;
    supertonic::Config config;
    std::vector<int64_t> indexer;
    bool knowsCommaBelow = true;
    std::unique_ptr<Ort::Session> durationPredictor, textEncoder, vectorEstimator, vocoder;
    QHash<QString, supertonic::Style> styles; // loaded on first use
    QString unread;

    bool ensureLoaded(QString *err);
    const supertonic::Style *style(const QString &id, QString *err);
};

bool SupertonicTts::Impl::ensureLoaded(QString *err)
{
    if (loaded)
        return true;
    modelDir = resolveSupertonicModelDir();
    if (modelDir.isEmpty()) {
        if (err)
            *err = QCoreApplication::translate(
                "SupertonicTts", "The Supertonic voices are not installed. Install \"Supertonic 3 "
                                 "speech\" from Extras.");
        return false;
    }
    const QDir dir(modelDir);

    const auto cfg = readJson(dir.filePath(QStringLiteral("onnx/tts.json")), err);
    if (!cfg)
        return false;
    const QJsonObject ae = cfg->object().value(QStringLiteral("ae")).toObject();
    const QJsonObject ttl = cfg->object().value(QStringLiteral("ttl")).toObject();
    config.sampleRate = ae.value(QStringLiteral("sample_rate")).toInt(0);
    config.baseChunkSize = ae.value(QStringLiteral("base_chunk_size")).toInt(0);
    config.chunkCompressFactor = ttl.value(QStringLiteral("chunk_compress_factor")).toInt(0);
    config.latentDim = ttl.value(QStringLiteral("latent_dim")).toInt(0);
    if (config.sampleRate != kSampleRate || config.baseChunkSize <= 0 || config.chunkCompressFactor <= 0
        || config.latentDim <= 0) {
        if (err)
            *err = QStringLiteral("Unexpected Supertonic tts.json (sample rate %1).").arg(config.sampleRate);
        return false;
    }

    const auto idx = readJson(dir.filePath(QStringLiteral("onnx/unicode_indexer.json")), err);
    if (!idx)
        return false;
    const QJsonArray arr = idx->array();
    indexer.clear();
    indexer.reserve(size_t(arr.size()));
    for (const QJsonValue &v : arr)
        indexer.push_back(v.toInteger(-1));
    if (indexer.size() < 0x80) {
        if (err)
            *err = QStringLiteral("Damaged Supertonic unicode_indexer.json.");
        return false;
    }
    // Which of the two Romanian marks the model was trained on (NFKD splits ș into s + U+0326 and
    // ş into s + U+0327). Prefer comma-below, Romanian's correct form, whenever the model knows it.
    // Supertonic 3's alphabet (checked December 2026) has only the cedilla, so ș ț are read as ş ţ.
    const auto known = [&](char32_t c) { return size_t(c) < indexer.size() && indexer[size_t(c)] >= 0; };
    knowsCommaBelow = known(kCommaBelow) || !known(kCedilla);

    if (!drift::ort::ensureLoaded(err))
        return false;
    Ort::Env &env = drift::ort::env();
    const bool ok = drift::ort::buildSessions(env, "supertonic", false, err, [&](Ort::SessionOptions &opts) {
        auto open = [&](const char *name) {
            return std::make_unique<Ort::Session>(
                env, ortPath(dir.filePath(QStringLiteral("onnx/") + QLatin1String(name))).c_str(), opts);
        };
        durationPredictor = open("duration_predictor.onnx");
        textEncoder = open("text_encoder.onnx");
        vectorEstimator = open("vector_estimator.onnx");
        vocoder = open("vocoder.onnx");
    });
    if (!ok) {
        if (err)
            *err = QStringLiteral("Failed to load Supertonic: ") + *err;
        durationPredictor.reset();
        textEncoder.reset();
        vectorEstimator.reset();
        vocoder.reset();
        return false;
    }
    loaded = true;
    return true;
}

const supertonic::Style *SupertonicTts::Impl::style(const QString &id, QString *err)
{
    if (const auto it = styles.constFind(id); it != styles.constEnd())
        return &it.value();
    static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9_-]{1,40}$"));
    if (!safe.match(id).hasMatch()) {
        if (err)
            *err = QStringLiteral("Unknown Supertonic voice: ") + id;
        return nullptr;
    }
    const auto doc = readJson(QDir(modelDir).filePath(QStringLiteral("voice_styles/%1.json").arg(id)), err);
    if (!doc)
        return nullptr;
    supertonic::Style s;
    const QJsonObject o = doc->object();
    if (!readStyleTensor(o.value(QStringLiteral("style_ttl")).toObject(), s.ttl, s.ttlShape)
        || !readStyleTensor(o.value(QStringLiteral("style_dp")).toObject(), s.dp, s.dpShape) || !s.valid()) {
        if (err)
            *err = QStringLiteral("Damaged Supertonic voice: ") + id;
        return nullptr;
    }
    return &styles.insert(id, std::move(s)).value();
}

SupertonicTts::SupertonicTts()
    : d(std::make_unique<Impl>())
{
}

SupertonicTts::~SupertonicTts() = default;

bool SupertonicTts::load(QString *err)
{
    return d->ensureLoaded(err);
}

QString SupertonicTts::modelDir() const
{
    return d->modelDir.isEmpty() ? resolveSupertonicModelDir() : d->modelDir;
}

QStringList SupertonicTts::supportedLanguages()
{
    QStringList out;
    for (const std::string &l : supertonic::languages())
        if (l != "na")
            out << QString::fromStdString(l);
    return out;
}

QList<SupertonicTts::Voice> SupertonicTts::voices() const
{
    const QString root = modelDir();
    if (root.isEmpty())
        return {};
    QStringList files = QDir(QDir(root).filePath(QStringLiteral("voice_styles")))
                            .entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
    QList<Voice> out;
    for (const QString &f : files) {
        const QString id = QFileInfo(f).completeBaseName();
        out.append({id, voiceName(id)});
    }
    return out;
}

QString SupertonicTts::normalizeForModel(const QString &text, bool modelKnowsCommaBelow)
{
    QString s = text;
    const QChar from[] = {QChar(0x015E), QChar(0x015F), QChar(0x0162), QChar(0x0163)}; // Ş ş Ţ ţ
    const QChar to[] = {QChar(0x0218), QChar(0x0219), QChar(0x021A), QChar(0x021B)};   // Ș ș Ț ț
    for (int i = 0; i < 4; ++i) {
        if (modelKnowsCommaBelow)
            s.replace(from[i], to[i]);
        else
            s.replace(to[i], from[i]);
    }
    s.replace(QChar(0x201E), QLatin1Char('"')); // „ (Romanian opening quote)
    s.replace(QChar(0x201F), QLatin1Char('"')); // ‟
    return s.normalized(QString::NormalizationForm_KD);
}

QStringList SupertonicTts::splitForSynthesis(const QString &text, const QString &lang)
{
    const int maxLen = (lang == QLatin1String("ko") || lang == QLatin1String("ja")) ? 120 : 300;
    static const QRegularExpression paragraphs(QStringLiteral("\\n\\s*\\n+"));
    // helper.py's chunk_text: a sentence ends at . ! ? followed by space, except after these.
    static const QRegularExpression sentences(QStringLiteral(
        "(?<!Mr\\.)(?<!Mrs\\.)(?<!Ms\\.)(?<!Dr\\.)(?<!Prof\\.)(?<!Sr\\.)(?<!Jr\\.)(?<!Ph\\.D\\.)"
        "(?<!etc\\.)(?<!e\\.g\\.)(?<!i\\.e\\.)(?<!vs\\.)(?<!Inc\\.)(?<!Ltd\\.)(?<!Co\\.)(?<!Corp\\.)"
        "(?<!St\\.)(?<!Ave\\.)(?<!Blvd\\.)(?<!\\b[A-Z]\\.)(?<=[.!?])\\s+"));
    QStringList chunks;
    for (QString para : text.trimmed().split(paragraphs, Qt::SkipEmptyParts)) {
        para = para.trimmed();
        if (para.isEmpty())
            continue;
        QString current;
        for (const QString &sentence : para.split(sentences)) {
            if (current.size() + sentence.size() + 1 <= maxLen) {
                current += (current.isEmpty() ? QString() : QStringLiteral(" ")) + sentence;
            } else {
                if (!current.isEmpty())
                    chunks << current.trimmed();
                current = sentence;
            }
        }
        if (!current.isEmpty())
            chunks << current.trimmed();
    }
    return chunks;
}

std::vector<float> SupertonicTts::synthesize(const QString &text, const QString &lang,
                                             const QString &voiceId, const Options &options,
                                             const std::function<bool(double)> &progress, QString *err)
{
    d->unread.clear();
    if (!d->ensureLoaded(err))
        return {};
    if (!supportedLanguages().contains(lang)) {
        if (err)
            *err = QStringLiteral("Supertonic does not speak this language: ") + lang;
        return {};
    }
    const supertonic::Style *style = d->style(voiceId, err);
    if (!style)
        return {};

    const QStringList chunks = splitForSynthesis(text, lang);
    const supertonic::Sessions sessions{d->durationPredictor.get(), d->textEncoder.get(),
                                        d->vectorEstimator.get(), d->vocoder.get()};
    const size_t gap = size_t(std::max(0.0, options.gapSeconds) * kSampleRate);
    std::u32string dropped;
    std::vector<float> out;
    bool cancelled = false;
    try {
        for (qsizetype i = 0; i < chunks.size() && !cancelled; ++i) {
            const QString model = normalizeForModel(chunks.at(i), d->knowsCommaBelow);
            const QList<uint> ucs4 = model.toUcs4();
            const std::u32string nfkd(ucs4.begin(), ucs4.end());
            const std::u32string prepared = supertonic::prepareText(nfkd, lang.toStdString());
            const std::vector<int64_t> ids = supertonic::textIds(prepared, d->indexer, &dropped, unknownPolicy());
            const double base = double(i) / double(chunks.size());
            const double span = 1.0 / double(chunks.size());
            const supertonic::Chunk chunk = supertonic::synthesize(
                sessions, d->config, ids, *style, options.steps, options.speed,
                options.seed + quint32(i), [&](int done, int total) {
                    if (progress && !progress(base + span * double(done) / double(total))) {
                        cancelled = true;
                        return false;
                    }
                    return true;
                });
            if (cancelled)
                break;
            if (chunk.wav.empty())
                continue;
            if (!out.empty())
                out.insert(out.end(), gap, 0.0f);
            out.insert(out.end(), chunk.wav.begin(), chunk.wav.end());
        }
    } catch (const Ort::Exception &e) {
        if (err)
            *err = QStringLiteral("Supertonic failed: ") + QString::fromUtf8(e.what());
        return {};
    } catch (const std::exception &e) {
        if (err)
            *err = QStringLiteral("Supertonic failed: ") + QString::fromUtf8(e.what());
        return {};
    }
    if (cancelled)
        return {};
    // Combining marks NFKD split off are shown on a dotted circle so they read as what they are.
    for (const char32_t c : dropped) {
        const QString ch = QString::fromUcs4(&c, 1);
        d->unread += (QChar::category(c) == QChar::Mark_NonSpacing ? QStringLiteral("◌") + ch : ch);
    }
    if (out.empty() && err && err->isEmpty())
        *err = QStringLiteral("Nothing to say: the text has no words Supertonic can read.");
    return out;
}

QString SupertonicTts::unreadCharacters() const
{
    return d->unread;
}

} // namespace drift
