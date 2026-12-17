#include "engine/encode/export/ExportSpecs.h"

#include "engine/decode/probe/MediaProbe.h"

#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QMutex>

#include <algorithm>
#include <limits>

namespace {

constexpr int kMaxNesting = 8; // compositions inside compositions; also stops a loop

struct Collector
{
    const drift::Project &project;
    QList<ExportFileUse> uses;
    QHash<QString, int> index;

    ExportFileUse &entry(const drift::Clip &clip)
    {
        const auto it = index.constFind(clip.path);
        if (it != index.constEnd())
            return uses[it.value()];
        index.insert(clip.path, int(uses.size()));
        ExportFileUse use;
        use.path = clip.path;
        use.name = QFileInfo(clip.path).fileName();
        uses.append(use);
        return uses.last();
    }

    void walk(const QList<drift::Track> &tracks, bool audible, drift::TimeUs limitUs, int depth)
    {
        // The mixer's rule (AudioMixer): one soloed track silences the tracks that are not.
        bool anySolo = false;
        for (const drift::Track &track : tracks)
            anySolo = anySolo || track.solo;

        for (const drift::Track &track : tracks) {
            if (track.hidden || track.isAdjustment())
                continue;
            const bool trackSounds = audible && !track.muted && (!anySolo || track.solo);
            for (const drift::Clip &clip : track.clips) {
                const drift::TimeUs length = qMin(clip.timelineDuration, limitUs);
                if (length <= 0)
                    continue;
                const bool sounds = trackSounds && !clip.audioMuted && !clip.suppressEmbeddedAudio;
                if (clip.type == drift::ClipType::Composite) {
                    if (depth < kMaxNesting && !clip.sequenceId.isEmpty())
                        walk(project.sequenceTracks(clip.sequenceId), sounds, length, depth + 1);
                    continue;
                }
                if (clip.path.isEmpty())
                    continue;
                if (clip.type == drift::ClipType::Audio) {
                    if (trackSounds && !clip.audioMuted) {
                        ExportFileUse &use = entry(clip);
                        if (use.soundUs == 0)
                            use.audioStream = clip.audioStreamIndex;
                        use.soundUs += length;
                    }
                } else if (clip.type == drift::ClipType::Video && track.type == drift::TrackType::Video) {
                    ExportFileUse &use = entry(clip);
                    use.pictureUs += length;
                    const drift::TimeUs sourceUs = clip.srcOut - clip.srcIn;
                    const double rate = sourceUs > 0 ? double(sourceUs) / double(clip.timelineDuration) : 1.0;
                    use.rate = qMax(use.rate, qMin(1.0, rate));
                    if (sounds) {
                        if (use.soundUs == 0)
                            use.audioStream = clip.audioStreamIndex;
                        use.soundUs += length;
                    }
                }
            }
        }
    }
};

// The probe of a file as it is on disk now; a file replaced in place is read again.
MediaInfo cachedProbe(const QString &path)
{
    static QMutex mutex;
    static QHash<QString, QPair<QString, MediaInfo>> cache;
    const QFileInfo file(path);
    const QString version = QStringLiteral("%1|%2").arg(file.size()).arg(file.lastModified().toMSecsSinceEpoch());
    {
        QMutexLocker lock(&mutex);
        const auto it = cache.constFind(path);
        if (it != cache.constEnd() && it->first == version)
            return it->second;
    }
    const MediaInfo info = MediaProbe::probe(path);
    if (info.ok) {
        QMutexLocker lock(&mutex);
        cache.insert(path, {version, info});
    }
    return info;
}

int toKbps(int64_t bitsPerSecond)
{
    return int(std::clamp<int64_t>((bitsPerSecond + 500) / 1000, 0, 100000000));
}

} // namespace

QList<ExportFileUse> exportFileUses(const drift::Project &project)
{
    Collector collector{project, {}, {}};
    collector.walk(project.tracks(), true, std::numeric_limits<drift::TimeUs>::max(), 0);
    return collector.uses;
}

QVariantList exportFileSpecs(const QList<ExportFileUse> &uses)
{
    QVariantList out;
    for (const ExportFileUse &use : uses) {
        const MediaInfo info = cachedProbe(use.path);
        if (!info.ok)
            continue;
        const StreamInfo *video = nullptr;
        const StreamInfo *audio = nullptr;
        int64_t knownAudio = 0;
        for (const StreamInfo &stream : info.streams) {
            if (stream.type == StreamInfo::Type::Video && !stream.attachedPicture && !video)
                video = &stream;
            if (stream.type != StreamInfo::Type::Audio)
                continue;
            knownAudio += stream.bitRate;
            if (!audio || stream.audioStreamOrdinal == use.audioStream)
                audio = &stream;
        }

        QVariantMap map{{QStringLiteral("name"), use.name}};
        bool useful = false;
        if (video && use.pictureUs > 0 && video->width > 0 && video->height > 0) {
            const bool turned = video->rotationDegrees == 90 || video->rotationDegrees == 270;
            // MKV and WebM often state only the whole file's rate: what the sound leaves is the picture.
            const int64_t bits = video->bitRate > 0 ? video->bitRate : qMax<int64_t>(0, info.bitRate - knownAudio);
            map.insert(QStringLiteral("width"), turned ? video->height : video->width);
            map.insert(QStringLiteral("height"), turned ? video->width : video->height);
            map.insert(QStringLiteral("fps"), video->guessedFps);
            map.insert(QStringLiteral("videoKbps"), toKbps(bits));
            map.insert(QStringLiteral("rate"), use.rate);
            map.insert(QStringLiteral("pictureSeconds"), drift::usToSeconds(use.pictureUs));
            useful = true;
        }
        if (audio && use.soundUs > 0) {
            // In a file that holds nothing but sound, the file's rate is the sound's.
            const int64_t bits = audio->bitRate > 0 ? audio->bitRate : (video ? 0 : info.bitRate);
            map.insert(QStringLiteral("audioKbps"), toKbps(bits));
            map.insert(QStringLiteral("audioLossless"), audio->lossless);
            map.insert(QStringLiteral("soundSeconds"), drift::usToSeconds(use.soundUs));
            useful = true;
        }
        if (useful)
            out.append(map);
    }
    return out;
}
