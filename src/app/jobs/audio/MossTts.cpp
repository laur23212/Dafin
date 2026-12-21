#include "app/jobs/audio/MossTts.h"

#include "core/base/LowSpec.h"
#include "engine/addons/AddonRegistry.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutexLocker>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTcpServer>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <cmath>

namespace dafin::speech {

namespace {

constexpr char kServerKind[] = "moss-tts-server";
constexpr char kModelKind[] = "tts-moss";

struct Language
{
    const char *code;
    const char *name;
};

// MOSS-TTS v1.5's model card, in its order. The prompt takes the English name.
const Language kLanguages[] = {
    {"zh", "Chinese"},  {"yue", "Cantonese"}, {"en", "English"},   {"ar", "Arabic"},
    {"cs", "Czech"},    {"da", "Danish"},     {"nl", "Dutch"},     {"fi", "Finnish"},
    {"fr", "French"},   {"de", "German"},     {"el", "Greek"},     {"he", "Hebrew"},
    {"hi", "Hindi"},    {"hu", "Hungarian"},  {"it", "Italian"},   {"ja", "Japanese"},
    {"ko", "Korean"},   {"mk", "Macedonian"}, {"ms", "Malay"},     {"fa", "Persian"},
    {"pl", "Polish"},   {"pt", "Portuguese"}, {"ro", "Romanian"},  {"ru", "Russian"},
    {"es", "Spanish"},  {"sw", "Swahili"},    {"sv", "Swedish"},   {"tl", "Tagalog"},
    {"th", "Thai"},     {"tr", "Turkish"},    {"vi", "Vietnamese"},
};

QString findIn(const QStringList &roots, const QStringList &names, const std::function<bool(const QString &)> &accept = {})
{
    for (const QString &root : roots) {
        QStringList found;
        QDirIterator it(root, names, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            if (!accept || accept(path))
                found.append(path);
        }
        std::sort(found.begin(), found.end());
        if (!found.isEmpty())
            return found.first();
    }
    return {};
}

bool onGraphicsCard(const QString &exe)
{
    const QString p = QDir::fromNativeSeparators(exe).toLower();
    return p.contains(QLatin1String("vulkan")) || p.contains(QLatin1String("cuda"))
        || p.contains(QLatin1String("rocm"));
}

} // namespace

QString mossServerPath()
{
#if defined(Q_OS_WIN)
    const QStringList names{QStringLiteral("moss-tts-server.exe")};
#else
    const QStringList names{QStringLiteral("moss-tts-server")};
#endif
    QStringList roots = drift::addon::addonRootsForKind(QLatin1String(kServerKind));
    if (const QString env = qEnvironmentVariable("DAFIN_MOSS_SERVER"); !env.isEmpty() && QFileInfo(env).isFile())
        return env;
    return findIn(roots, names);
}

QString mossModelPath()
{
    if (const QString env = qEnvironmentVariable("DAFIN_MOSS_MODEL"); !env.isEmpty() && QFileInfo(env).isFile())
        return env;
    // The backbone, with its sidecar beside it (the server finds "<name>.extras.gguf" itself).
    return findIn(drift::addon::addonRootsForKind(QLatin1String(kModelKind)), {QStringLiteral("*.gguf")},
                  [](const QString &path) {
                      if (path.endsWith(QLatin1String(".extras.gguf")))
                          return false;
                      QString extras = path;
                      extras.chop(5);
                      return QFile::exists(extras + QStringLiteral(".extras.gguf"));
                  });
}

// ---- MossServer -------------------------------------------------------------------------------

MossServer::MossServer(QObject *parent)
    : QObject(parent)
{
    m_health.setInterval(500);
    connect(&m_health, &QTimer::timeout, this, &MossServer::pollHealth);
    m_idle.setSingleShot(true);
    m_idle.setInterval(kIdleStopMs);
    connect(&m_idle, &QTimer::timeout, this, &MossServer::stop);
}

MossServer::~MossServer()
{
    kill();
}

bool MossServer::auxOnProcessor() const
{
    const QString env = qEnvironmentVariable("DAFIN_MOSS_AUX_CPU");
    if (env == QLatin1String("0") || env == QLatin1String("1"))
        return env == QLatin1String("1");
    const double gb = m_vramGb ? m_vramGb() : 0.0;
    return gb < kBothOnCardGb; // unknown (0) counts as small: a failed start costs more than a slow one
}

void MossServer::touch()
{
    QMetaObject::invokeMethod(this, [this] {
        if (m_state == Ready)
            m_idle.start();
    }, Qt::QueuedConnection);
}

bool MossServer::waitReady(const std::function<bool()> &keepWaiting, int *port, QString *error)
{
    Q_ASSERT(QThread::currentThread() != thread());
    // Off or failed before: mark the request at once, so an old failure is not read as this one's.
    int was = m_state.load();
    if ((was == Off || was == Failed) && m_state.compare_exchange_strong(was, Pending))
        QMetaObject::invokeMethod(this, &MossServer::start, Qt::QueuedConnection);
    // The server takes seconds to minutes to load; a poll every 100 ms costs nothing next to that.
    for (;;) {
        const int state = m_state.load();
        if (state == Ready) {
            if (port)
                *port = m_port.load();
            touch();
            return true;
        }
        if (state == Failed) {
            if (error) {
                QMutexLocker lock(&m_errorMutex);
                *error = m_error;
            }
            return false;
        }
        if (keepWaiting && !keepWaiting())
            return false;
        QThread::msleep(100);
    }
}

void MossServer::start()
{
    if (m_state == Ready || m_state == Starting)
        return;
    m_state = Pending;
#if !QT_CONFIG(process)
    fail(QCoreApplication::translate("MossTts", "MOSS speech needs to run a program, which this build of Dafin cannot do."));
#else
    if (drift::lowspec::active()) {
        fail(QCoreApplication::translate("MossTts", "MOSS speech is off in low-spec mode."));
        return;
    }
    const QString exe = mossServerPath();
    const QString model = mossModelPath();
    if (exe.isEmpty() || model.isEmpty()) {
        fail(exe.isEmpty() ? QCoreApplication::translate("MossTts", "The MOSS speech engine is not installed. Install \"MOSS speech engine\" from Extras.")
                           : QCoreApplication::translate("MossTts", "The MOSS voice model is not installed. Install \"MOSS-TTS v1.5 voices\" from Extras."));
        return;
    }
    {
        QTcpServer probe;
        if (!probe.listen(QHostAddress::LocalHost, 0)) {
            fail(QCoreApplication::translate("MossTts", "Could not find a free port for MOSS speech."));
            return;
        }
        m_port = probe.serverPort();
    }
#if defined(Q_OS_UNIX)
    QFile::setPermissions(exe, QFile::permissions(exe) | QFileDevice::ExeOwner | QFileDevice::ExeUser);
#endif
    kill();
    m_process = new QProcess(this);
    m_process->setProgram(exe);
    QStringList args{QStringLiteral("--model"), model, QStringLiteral("--host"), QStringLiteral("127.0.0.1"),
                     QStringLiteral("--port"), QString::number(m_port.load()), QStringLiteral("--no-webui")};
    if (auxOnProcessor())
        args << QStringLiteral("--aux-cpu");
    m_process->setArguments(args);
    m_process->setWorkingDirectory(QFileInfo(exe).absolutePath());
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    // openmoss's docs/STATUS.md: Vulkan's f16 matrix path gives wrong batched results; f32 costs
    // nothing measurable.
    env.insert(QStringLiteral("GGML_VK_DISABLE_F16"), QStringLiteral("1"));
#if defined(Q_OS_LINUX)
    const QString libs = QFileInfo(exe).absolutePath();
    const QString old = env.value(QStringLiteral("LD_LIBRARY_PATH"));
    env.insert(QStringLiteral("LD_LIBRARY_PATH"), old.isEmpty() ? libs : libs + QLatin1Char(':') + old);
#endif
    m_process->setProcessEnvironment(env);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_outputTail.clear();
    connect(m_process, &QProcess::readyRead, this, [this] {
        m_outputTail = (m_outputTail + QString::fromLocal8Bit(m_process->readAll())).right(2000);
    });
    connect(m_process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        const int was = m_state.exchange(Off);
        m_health.stop();
        m_port = 0;
        if (was == Starting) {
            const QStringList lines = m_outputTail.trimmed().split(QLatin1Char('\n'));
            fail(QCoreApplication::translate("MossTts", "MOSS speech stopped while loading (code %1). %2")
                     .arg(code)
                     .arg(lines.isEmpty() ? QString() : lines.last().trimmed().left(200)));
        }
    });
    m_startedAt = QDateTime::currentMSecsSinceEpoch();
    m_state = Starting;
    qInfo("[moss] starting %s on port %d (%s%s)", qUtf8Printable(exe), m_port.load(),
          onGraphicsCard(exe) ? "graphics card" : "processor", auxOnProcessor() ? ", audio part on the processor" : "");
    m_process->start();
    m_health.start();
#endif
}

void MossServer::pollHealth()
{
    if (m_state != Starting || m_port <= 0)
        return;
    if (QDateTime::currentMSecsSinceEpoch() - m_startedAt > kStartTimeoutMs) {
        fail(QCoreApplication::translate("MossTts", "MOSS speech took too long to load."));
        kill();
        return;
    }
    auto *nam = new QNetworkAccessManager(this);
    QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:%1/health").arg(m_port.load())));
    request.setTransferTimeout(2000);
    QNetworkReply *reply = nam->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, nam] {
        reply->deleteLater();
        nam->deleteLater();
        if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 200 && m_state == Starting) {
            m_health.stop();
            m_state = Ready;
            m_idle.start();
        }
    });
}

void MossServer::fail(const QString &error)
{
    {
        QMutexLocker lock(&m_errorMutex);
        m_error = error;
    }
    m_health.stop();
    m_state = Failed;
    qWarning("[moss] %s", qUtf8Printable(error));
}

void MossServer::stop()
{
    kill();
    m_state = Off;
}

void MossServer::kill()
{
    m_health.stop();
    m_idle.stop();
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

// ---- MossTts ----------------------------------------------------------------------------------

MossTts::MossTts(MossServer *server)
    : m_server(server)
{
}

QStringList MossTts::supportedLanguages()
{
    QStringList out;
    for (const Language &l : kLanguages)
        out << QLatin1String(l.code);
    return out;
}

QString MossTts::languageName(const QString &code)
{
    for (const Language &l : kLanguages)
        if (code == QLatin1String(l.code))
            return QLatin1String(l.name);
    return code;
}

bool MossTts::isInstalled()
{
    return !mossServerPath().isEmpty() && !mossModelPath().isEmpty();
}

QByteArray wavBytes(const std::vector<float> &mono, int rate)
{
    const quint32 dataBytes = quint32(mono.size() * 2);
    QByteArray out;
    out.reserve(int(44 + dataBytes));
    auto u32 = [&](quint32 v) { for (int i = 0; i < 4; ++i) out.append(char((v >> (8 * i)) & 0xFF)); };
    auto u16 = [&](quint16 v) { out.append(char(v & 0xFF)); out.append(char(v >> 8)); };
    out.append("RIFF", 4);
    u32(36 + dataBytes);
    out.append("WAVEfmt ", 8);
    u32(16);
    u16(1);                   // PCM
    u16(1);                   // mono
    u32(quint32(rate));
    u32(quint32(rate) * 2);   // bytes per second
    u16(2);                   // block align
    u16(16);
    out.append("data", 4);
    u32(dataBytes);
    for (const float s : mono) {
        const qint16 v = qint16(std::lround(std::clamp(s, -1.0f, 1.0f) * 32767.0f));
        u16(quint16(v));
    }
    return out;
}

std::vector<float> MossTts::synthesize(const QString &text, const QString &lang, const Options &options,
                                       const std::function<bool(double)> &progress, int *sampleRate,
                                       QString *err)
{
    if (!m_server) {
        if (err)
            *err = QCoreApplication::translate("MossTts", "MOSS speech is not available here.");
        return {};
    }
    if (!supportedLanguages().contains(lang)) {
        if (err)
            *err = QCoreApplication::translate("MossTts", "MOSS speech does not speak this language: %1").arg(lang);
        return {};
    }
    bool cancelled = false;
    const auto keepGoing = [&](double p) {
        if (progress && !progress(p))
            cancelled = true;
        return !cancelled;
    };

    int port = 0;
    QString startError;
    if (!m_server->waitReady([&] { return keepGoing(0.0); }, &port, &startError)) {
        if (!cancelled && err)
            *err = startError;
        return {};
    }

    QJsonObject body{{QStringLiteral("text"), text},
                     {QStringLiteral("language"), languageName(lang)},
                     {QStringLiteral("response_format"), QStringLiteral("pcm")},
                     {QStringLiteral("stream"), true},
                     {QStringLiteral("stream_chunk_frames"), 16}};
    if (!options.reference.empty() && options.referenceRate > 0) {
        body.insert(QStringLiteral("reference_wav_b64"),
                    QString::fromLatin1(wavBytes(options.reference, options.referenceRate).toBase64()));
        // Continuation mode needs the transcript and is MOSS-TTS-Local only; the server says so
        // when the loaded model is the other one.
        if (!options.referenceText.trimmed().isEmpty())
            body.insert(QStringLiteral("ref_text"), options.referenceText.trimmed());
    }
    QJsonObject sampling = options.sampling;
    if (options.maxNewTokens > 0)
        body.insert(QStringLiteral("max_new_tokens"), options.maxNewTokens);
    if (options.tokenCount > 0)
        body.insert(QStringLiteral("token_count"), options.tokenCount);
    if (options.seed >= 0)
        sampling.insert(QStringLiteral("seed"), options.seed);
    if (!sampling.isEmpty())
        body.insert(QStringLiteral("sampling"), sampling);

    double shown = 0.02;
    QNetworkAccessManager nam;
    QNetworkRequest request(QUrl(QStringLiteral("http://127.0.0.1:%1/tts").arg(port)));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setTransferTimeout(5 * 60 * 1000); // no byte for five minutes: something is wrong
    QNetworkReply *reply = nam.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));

    // A rough length to show progress against: about 14 characters a second of speech.
    const double expectedSeconds = std::max(1.0, double(text.size()) / 14.0);
    QByteArray pcm;
    int rate = kSampleRate;
    int channels = 0;
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::readyRead, &loop, [&] {
        if (channels == 0) {
            channels = std::clamp(reply->rawHeader("X-MOSS-Channels").toInt(), 1, 2);
            rate = reply->rawHeader("X-MOSS-Sample-Rate").toInt();
            if (rate <= 0)
                rate = kSampleRate;
        }
        pcm += reply->readAll();
        const double seconds = double(pcm.size()) / double(2 * channels * rate);
        shown = std::min(0.95, 0.05 + 0.9 * seconds / std::max(expectedSeconds, seconds + 1.0));
        if (!keepGoing(shown))
            reply->abort();
        m_server->touch();
    });
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    // Cancelling while the model is still thinking (no bytes yet) is noticed here.
    QTimer cancelPoll;
    QObject::connect(&cancelPoll, &QTimer::timeout, &loop, [&] {
        if (!keepGoing(shown) && reply->isRunning())
            reply->abort();
    });
    cancelPoll.start(250);
    loop.exec();
    cancelPoll.stop();

    pcm += reply->readAll();
    if (channels == 0)
        channels = std::clamp(reply->rawHeader("X-MOSS-Channels").toInt(), 1, 2);
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError netError = reply->error();
    const QString netText = reply->errorString();
    reply->deleteLater();
    if (cancelled)
        return {};
    if (netError != QNetworkReply::NoError || status != 200) {
        if (err) {
            const QString serverText = status >= 400 ? QString::fromUtf8(pcm).trimmed().left(300) : QString();
            *err = QCoreApplication::translate("MossTts", "MOSS speech failed: %1").arg(serverText.isEmpty() ? netText : serverText);
        }
        return {};
    }

    // 16-bit little-endian, interleaved; mixed down to mono.
    const qsizetype frames = pcm.size() / (2 * channels);
    std::vector<float> out(static_cast<size_t>(frames));
    const uchar *p = reinterpret_cast<const uchar *>(pcm.constData());
    for (qsizetype f = 0; f < frames; ++f) {
        float sum = 0.0f;
        for (int c = 0; c < channels; ++c) {
            const size_t at = size_t((f * channels + c) * 2);
            const qint16 v = qint16(quint16(p[at]) | (quint16(p[at + 1]) << 8));
            sum += float(v) / 32768.0f;
        }
        out[size_t(f)] = sum / float(channels);
    }
    if (sampleRate)
        *sampleRate = rate;
    if (progress)
        progress(1.0);
    if (out.empty() && err)
        *err = QCoreApplication::translate("MossTts", "MOSS speech returned no audio.");
    return out;
}

} // namespace dafin::speech
