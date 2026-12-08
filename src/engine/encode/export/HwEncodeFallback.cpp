#include "engine/encode/export/HwEncodeFallback.h"

#include <QLatin1StringView>

namespace drift::hwencode {

namespace {

// Suffixes of the GPU rows in Exporter's codec table (kVideoCodecs), in fallback-chain order:
// NVENC, AMF, QuickSync, VAAPI.
constexpr QLatin1StringView kGpuSuffixes[] = {
    QLatin1StringView("_nvenc"),        QLatin1StringView("_amf"),
    QLatin1StringView("_qsv"),          QLatin1StringView("_vaapi"),
    QLatin1StringView("_videotoolbox"), QLatin1StringView("_mediacodec"),
};

// Codec family of a GPU id: "h264_nvenc" -> "h264". Empty when the id has no GPU suffix.
QString gpuFamily(const QString &id)
{
    for (QLatin1StringView suffix : kGpuSuffixes) {
        if (id.size() > suffix.size() && id.endsWith(suffix))
            return id.left(id.size() - suffix.size());
    }
    return {};
}

} // namespace

bool isGpuEncoderId(const QString &videoCodecId)
{
    return !softwareFallbackCodec(videoCodecId).isEmpty();
}

QString softwareFallbackCodec(const QString &videoCodecId)
{
    const QString family = gpuFamily(videoCodecId);
    if (family == QLatin1String("h264"))
        return QStringLiteral("h264");
    if (family == QLatin1String("h265"))
        return QStringLiteral("h265");
    if (family == QLatin1String("av1"))
        return QStringLiteral("av1_svt");
    return {};
}

bool isRetryPointless(const QString &error)
{
    if (error == QLatin1String("Export cancelled") || error == QLatin1String("Cancelled"))
        return true;
    // Exporter passes FFmpeg's own reason through (see Exporter.cpp, "FFmpeg's own reason").
    static const QLatin1StringView kSameOnCpu[] = {
        QLatin1StringView("No space left on device"),
        QLatin1StringView("Permission denied"),
        QLatin1StringView("Read-only file system"),
    };
    for (QLatin1StringView reason : kSameOnCpu) {
        if (error.contains(reason, Qt::CaseInsensitive))
            return true;
    }
    return false;
}

bool shouldRetryOnCpu(bool fallbackEnabled, const QString &videoCodecId, bool encodeFailed,
                      const QString &error)
{
    return fallbackEnabled && encodeFailed && isGpuEncoderId(videoCodecId) && !isRetryPointless(error);
}

bool isTransientEncoderError(const QString &error)
{
    // FFmpeg's own wording (av_strerror: Linux and macOS strerror, then the MSVC CRT's), NVENC's
    // and AMF's names for the same conditions, and the D3D/DXGI codes Windows reports when it
    // resets a GPU that stopped answering (TDR) or a program took all of its memory.
    static const QLatin1StringView kTransient[] = {
        QLatin1StringView("Cannot allocate memory"),        // ENOMEM (Linux, macOS)
        QLatin1StringView("Not enough space"),              // ENOMEM (Windows CRT)
        QLatin1StringView("Not enough memory"),
        QLatin1StringView("out of memory"),                 // NV_ENC_ERR_OUT_OF_MEMORY, CUDA, AMF
        QLatin1StringView("OUT_OF_MEMORY"),
        QLatin1StringView("E_OUTOFMEMORY"),
        QLatin1StringView("0x8007000e"),
        QLatin1StringView("Resource temporarily unavailable"), // EAGAIN
        QLatin1StringView("Device or resource busy"),       // EBUSY (Linux, macOS)
        QLatin1StringView("Resource device"),               // EBUSY (Windows CRT)
        QLatin1StringView("encoder busy"),                  // NV_ENC_ERR_ENCODER_BUSY
        QLatin1StringView("ENCODER_BUSY"),
        QLatin1StringView("DEVICE_REMOVED"),
        QLatin1StringView("device removed"),
        QLatin1StringView("DEVICE_HUNG"),
        QLatin1StringView("DEVICE_RESET"),
        QLatin1StringView("0x887a0005"),                    // DXGI_ERROR_DEVICE_REMOVED
        QLatin1StringView("0x887a0006"),                    // DXGI_ERROR_DEVICE_HUNG
        QLatin1StringView("0x887a0007"),                    // DXGI_ERROR_DEVICE_RESET
    };
    for (QLatin1StringView reason : kTransient) {
        if (error.contains(reason, Qt::CaseInsensitive))
            return true;
    }
    return false;
}

FailurePlan afterEncoderFailure(bool fallbackEnabled, const QString &videoCodecId, const QString &error,
                                int retriesSoFar)
{
    FailurePlan plan;
    // A cancel, a full disk or a refused folder fails the same way on every encoder.
    if (isRetryPointless(error))
        return plan;
    const bool gpu = isGpuEncoderId(videoCodecId);
    const bool transient = isTransientEncoderError(error);
    // A GPU encoder gets one more try whatever the reason (a driver reset can surface as almost
    // anything); a software one only when it ran out of memory, which other programs cause too.
    if (retriesSoFar < kRetrySameMax && (gpu || transient)) {
        plan.action = AfterFailure::RetrySame;
        return plan;
    }
    // A software encoder has nothing to fall back to.
    if (!gpu || !fallbackEnabled)
        return plan;
    plan.action = AfterFailure::NextEncoder;
    plan.markBroken = !transient;
    return plan;
}

QStringList familyChain(const QString &videoCodecId)
{
    QString software = softwareFallbackCodec(videoCodecId);
    if (software.isEmpty()
        && (videoCodecId == QLatin1String("h264") || videoCodecId == QLatin1String("h265")
            || videoCodecId == QLatin1String("av1_svt")))
        software = videoCodecId;
    if (software.isEmpty())
        return {};

    // Codec ids keep FFmpeg's family prefix except AV1's software row.
    const QString prefix = software == QLatin1String("av1_svt") ? QStringLiteral("av1") : software;
    QStringList chain;
    for (QLatin1StringView suffix : kGpuSuffixes) {
        // Exporter has no AV1 rows for VideoToolbox or MediaCodec.
        if (prefix == QLatin1String("av1")
            && (suffix == QLatin1String("_videotoolbox") || suffix == QLatin1String("_mediacodec")))
            continue;
        chain.append(prefix + suffix);
    }
    chain.append(software);
    return chain;
}

QStringList fallbackChain(const QString &requested, const QSet<QString> &knownBroken)
{
    if (!isGpuEncoderId(requested))
        return {requested};

    const QStringList family = familyChain(requested);
    const QString software = family.last();
    QStringList out;
    bool reached = false;
    for (const QString &id : family) {
        reached = reached || id == requested;
        if (!reached || id == software)
            continue;
        if (!knownBroken.contains(id))
            out.append(id);
    }
    out.append(software);
    return out;
}

} // namespace drift::hwencode
