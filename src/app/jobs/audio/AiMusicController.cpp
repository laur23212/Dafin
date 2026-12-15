#include "app/jobs/audio/AiMusicController.h"

#include "app/editor/AppController.h"
#include "app/jobs/JobRegistry.h"
#include "app/jobs/audio/AiMusic.h"
#include "app/online/addons/AddonManager.h"
#include "app/online/addons/DirectAddons.h"
#include "engine/encode/writers/AudioFileWriter.h"

#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QPointer>
#include <QRandomGenerator>
#include <QSettings>
#include <QThread>
#include <QUuid>

#include <algorithm>
#include <cmath>

namespace {

constexpr char kForceProcessorKey[] = "aiMusic/forceProcessor";
// A card with less than this gets the processor build of the engine (DirectAddons.cpp).
constexpr double kGraphicsBuildGb = 4.0;

QString slugFor(const QString &text)
{
    QString slug;
    for (const QChar c : text.toLower()) {
        if (c.isLetterOrNumber() && c.unicode() < 128)
            slug.append(c);
        else if (!slug.isEmpty() && !slug.endsWith(QLatin1Char('-')))
            slug.append(QLatin1Char('-'));
        if (slug.size() >= 24)
            break;
    }
    while (slug.endsWith(QLatin1Char('-')))
        slug.chop(1);
    return slug.isEmpty() ? QStringLiteral("song") : slug;
}

QString placementText(dafin::music::Placement placement, const dafin::music::ModelInfo &info)
{
    using dafin::music::Placement;
    switch (placement) {
    case Placement::GraphicsCard:
        return AiMusicController::tr("Runs on your graphics card.");
    case Placement::GraphicsCardSaver:
        return AiMusicController::tr("Runs on your graphics card with the memory saver, a little slower.");
    case Placement::Processor:
        return AiMusicController::tr("Runs on the processor: a song takes many minutes. A graphics card with %1 GB or more is much faster.")
            .arg(info.minVramGb, 0, 'f', 0);
    case Placement::TooBig:
        break;
    }
    return AiMusicController::tr("Too big for this computer: it needs a graphics card with %1 GB, or %2 GB of memory.")
        .arg(info.minVramGb, 0, 'f', 0)
        .arg(info.minRamGb, 0, 'f', 0);
}

} // namespace

AiMusicController::AiMusicController(AppController *app, AddonManager *addons, QObject *parent)
    : QObject(parent)
    , m_app(app)
    , m_addons(addons)
{
    if (m_addons) {
        connect(m_addons, &AddonManager::kindChanged, this, [this](const QString &kind) {
            if (kind == QLatin1String("audiocpp") || kind.startsWith(QLatin1String("music-")))
                refresh();
        });
        connect(m_addons, &AddonManager::catalogChanged, this, &AiMusicController::refresh);
    }
}

void AiMusicController::setHardware(std::function<double()> vramGb, std::function<double()> ramGb)
{
    m_vramGb = std::move(vramGb);
    m_ramGb = std::move(ramGb);
    refresh();
}

void AiMusicController::refresh()
{
    m_modelsRead = false;
    emit modelsChanged();
}

bool AiMusicController::engineInstalled() const
{
    return !dafin::music::enginePath().isEmpty();
}

bool AiMusicController::forceProcessor() const
{
    return QSettings().value(QLatin1String(kForceProcessorKey), false).toBool();
}

void AiMusicController::setForceProcessor(bool on)
{
    if (on == forceProcessor())
        return;
    QSettings().setValue(QLatin1String(kForceProcessorKey), on);
    refresh();
}

QVariantList AiMusicController::models() const
{
    if (!m_modelsRead) {
        m_models = buildModels();
        m_modelsRead = true;
    }
    return m_models;
}

QVariantList AiMusicController::buildModels() const
{
    const double vram = m_vramGb ? m_vramGb() : 0.0;
    const double ram = m_ramGb ? m_ramGb() : 0.0;
    bool graphicsBuild = false;
    const bool engine = !dafin::music::enginePath(&graphicsBuild).isEmpty();
    // Before the engine is installed: the build installIds() would choose.
    const bool graphics = engine ? graphicsBuild : vram >= kGraphicsBuildGb;
    QVariantList out;
    // No build of the engine for this computer (macOS, ARM): nothing to offer.
    if (!drift::addon::direct::find(QStringLiteral("dafin.audiocpp.vulkan")) && !engine)
        return out;
    for (const dafin::music::ModelInfo &info : dafin::music::models()) {
        const dafin::music::Placement placement =
            dafin::music::placementFor(info, vram, ram, graphics, forceProcessor());
        const bool modelInstalled = !dafin::music::modelPath(info).isEmpty();
        out.append(QVariantMap{
            {QStringLiteral("id"), info.id},
            {QStringLiteral("name"), info.name},
            {QStringLiteral("license"), info.license},
            {QStringLiteral("commercialUse"), info.commercialUse},
            {QStringLiteral("needsLyrics"), info.needsLyrics},
            {QStringLiteral("instrumental"), info.instrumental},
            {QStringLiteral("chooseLength"), info.chooseLength},
            {QStringLiteral("defaultSeconds"), info.defaultSeconds},
            {QStringLiteral("maxSeconds"), info.maxSeconds},
            {QStringLiteral("approxGb"), info.approxGb},
            {QStringLiteral("installed"), engine && modelInstalled},
            {QStringLiteral("modelInstalled"), modelInstalled},
            {QStringLiteral("placement"), dafin::music::placementName(placement)},
            {QStringLiteral("placementText"), placementText(placement, info)},
        });
    }
    return out;
}

QStringList AiMusicController::installIds(const QString &modelId) const
{
    QStringList ids;
    if (!engineInstalled()) {
        const double vram = m_vramGb ? m_vramGb() : 0.0;
        ids << (vram >= kGraphicsBuildGb ? QStringLiteral("dafin.audiocpp.vulkan") : QStringLiteral("dafin.audiocpp.cpu"));
    }
    if (const dafin::music::ModelInfo *info = dafin::music::model(modelId);
        info && dafin::music::modelPath(*info).isEmpty())
        ids << modelId;
    return ids;
}

void AiMusicController::setProgress(double fraction, const QString &status)
{
    m_progress = fraction;
    m_status = status;
    emit progressChanged();
}

void AiMusicController::endJob()
{
    m_jobId.clear();
    emit runningChanged();
}

QString AiMusicController::generate(const QString &modelId, const QString &style, const QString &lyrics, int seconds,
                                    bool instrumental, double seed, bool place)
{
    using namespace dafin::music;
    if (running())
        return {};
    const ModelInfo *info = model(modelId);
    if (!info || !m_app) {
        emit finished(false, tr("Pick a music model first."));
        return {};
    }
    Request request;
    request.modelId = modelId;
    request.style = style;
    request.lyrics = lyrics;
    request.seconds = info->chooseLength ? seconds : 0;
    request.instrumental = instrumental && info->instrumental;
    // A seed of our own, so the song can be made again with it ("Again with this seed").
    request.seed = seed >= 0 && seed < 2147483647.0 ? qint64(seed) : qint64(QRandomGenerator::global()->bounded(1, 2147483647));
    if (const QString problem = validate(*info, request); !problem.isEmpty()) {
        emit finished(false, problem);
        return {};
    }
    bool graphicsBuild = false;
    const QString exe = enginePath(&graphicsBuild);
    const QString path = modelPath(*info);
    if (exe.isEmpty() || path.isEmpty()) {
        emit finished(false, tr("%1 is not installed yet. Press Download first.").arg(info->name));
        return {};
    }
    const double vram = m_vramGb ? m_vramGb() : 0.0;
    const double ram = m_ramGb ? m_ramGb() : 0.0;
    const Placement placement = placementFor(*info, vram, ram, graphicsBuild, forceProcessor());
    if (placement == Placement::TooBig) {
        emit finished(false, placementText(placement, *info));
        return {};
    }
    const QString out = QDir(drift::generatedAudioDir())
                            .filePath(QStringLiteral("music-%1-%2-%3.wav")
                                          .arg(info->family, slugFor(style), QUuid::createUuid().toString(QUuid::Id128).left(8)));
    const int threads = std::max(1, QThread::idealThreadCount() - 1);
    const QStringList args = arguments(*info, request, path, placement, out, threads);
    const double estimate = estimateSeconds(*info, request, placement);

    QJsonObject generator{{QStringLiteral("engine"), QStringLiteral("ai-music")},
                          {QStringLiteral("model"), info->name},
                          {QStringLiteral("license"), info->license},
                          {QStringLiteral("commercialUse"), info->commercialUse},
                          {QStringLiteral("style"), request.style.trimmed()},
                          {QStringLiteral("seed"), double(request.seed)}};
    if (!request.lyrics.trimmed().isEmpty() && !request.instrumental)
        generator.insert(QStringLiteral("lyrics"), request.lyrics.trimmed());
    if (info->chooseLength)
        generator.insert(QStringLiteral("seconds"), request.seconds);
    if (!info->commercialUse)
        generator.insert(QStringLiteral("notice"), QStringLiteral("Made with YuE2 by M-A-P. Non-commercial use only (CC BY-NC 4.0)."));

    const QVariantMap song{{QStringLiteral("modelId"), modelId},
                           {QStringLiteral("model"), info->name},
                           {QStringLiteral("seed"), double(request.seed)},
                           {QStringLiteral("commercialUse"), info->commercialUse},
                           {QStringLiteral("path"), out}};
    setProgress(0.0, tr("Starting…"));
    const QPointer<AiMusicController> self(this);
    m_jobId = m_app->jobRegistry()->start(
        QStringLiteral("ai-music"), info->family, JobRegistry::Lane::Model,
        [self, exe, args, out, estimate](JobContext &ctx) {
            const QString error = run(
                exe, args, out, estimate,
                [&ctx, self](double fraction, const QString &status) {
                    ctx.progress(fraction, status);
                    QMetaObject::invokeMethod(self, [self, fraction, status] {
                        if (self)
                            self->setProgress(fraction, status);
                    }, Qt::QueuedConnection);
                },
                [&ctx] { return ctx.cancelled(); });
            if (error == QLatin1String("cancelled"))
                ctx.fail(QStringLiteral("cancelled"), tr("Cancelled"));
            else if (!error.isEmpty())
                ctx.fail(QStringLiteral("music_failed"), error);
            else
                ctx.succeed(QJsonObject{{QStringLiteral("path"), out}});
        },
        [self, out, generator, place, song](const QJsonObject &job) {
            if (!self)
                return QJsonObject{};
            self->endJob();
            if (!job.value(QStringLiteral("ok")).toBool()) {
                QFile::remove(out);
                const QJsonObject error = job.value(QStringLiteral("error")).toObject();
                QString message = error.value(QStringLiteral("message")).toString();
                if (error.value(QStringLiteral("code")).toString() == QLatin1String("cancelled") || message.isEmpty())
                    message = tr("Cancelled");
                self->setProgress(0.0, message);
                emit self->finished(false, message);
                return QJsonObject{};
            }
            const AppController::GeneratedAudioImport imported = self->m_app->importGeneratedAudio(
                out, generator, place, self->m_app->playheadSeconds(), -1);
            if (!imported.ok) {
                self->setProgress(0.0, imported.error);
                emit self->finished(false, imported.error);
                return QJsonObject{};
            }
            self->m_lastSong = song;
            const QString message = place ? tr("The song is on the timeline and in Media.") : tr("The song is in Media.");
            self->setProgress(1.0, message);
            emit self->finished(true, message);
            QJsonObject result{{QStringLiteral("asset"), imported.assetId}, {QStringLiteral("path"), out}};
            if (!imported.clipId.isEmpty())
                result.insert(QStringLiteral("clip"), imported.clipId);
            return result;
        });
    if (m_jobId.isEmpty()) {
        emit finished(false, tr("Could not start the music engine."));
        return {};
    }
    emit runningChanged();
    return m_jobId;
}

void AiMusicController::cancel()
{
    if (running() && m_app)
        m_app->jobRegistry()->cancel(m_jobId);
}
