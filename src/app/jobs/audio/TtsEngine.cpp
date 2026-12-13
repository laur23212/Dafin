#include "app/jobs/audio/TtsEngine.h"

#include "engine/audio/dsp/FfmpegAudioFilter.h"

#include <algorithm>
#include <cmath>

// Dafin: the parts of the engine interface every engine shares (choosing an engine, reading
// pauses). The three engines themselves are in TtsEngines.cpp, so tests can build these alone.
namespace dafin::speech {

namespace {

bool applyPace(std::vector<float> &pcm, int rate, double pace, QString *err)
{
    if (std::abs(pace - 1.0) <= 0.001 || pcm.empty())
        return true;
    drift::FfmpegAudioFilter tempo;
    std::vector<float> paced;
    if (!tempo.open(rate, 1, QStringLiteral("atempo=%1").arg(std::clamp(pace, 0.5, 2.0), 0, 'f', 3), err)
        || !tempo.push(pcm.data(), int(pcm.size()), paced, err) || !tempo.finish(paced, err))
        return false;
    pcm = std::move(paced);
    return true;
}

} // namespace

std::vector<float> speakWithPauses(const SpeakRequest &request, int sampleRate, bool nativePace,
                                   const std::function<std::vector<float>(const QString &, double, double,
                                                                          QString *)> &one,
                                   QString *err)
{
    const QList<drift::SpeechSegment> segments = drift::splitAtPauses(request.text, request.delivery.linePauseMs);
    int spoken = 0;
    for (const auto &s : segments)
        spoken += s.text.isEmpty() ? 0 : 1;
    if (spoken == 0) {
        if (err && err->isEmpty())
            *err = QStringLiteral("There is nothing to say in this script.");
        return {};
    }
    std::vector<float> out;
    const double span = 1.0 / spoken;
    int done = 0;
    size_t gap = 0;
    for (const drift::SpeechSegment &segment : segments) {
        if (!segment.text.isEmpty()) {
            std::vector<float> pcm = one(segment.text, done * span, span, err);
            if (pcm.empty())
                return {};
            if (!nativePace && !applyPace(pcm, sampleRate, request.delivery.pace, err))
                return {};
            out.insert(out.end(), gap, 0.0f);
            out.insert(out.end(), pcm.begin(), pcm.end());
            gap = size_t(kJoinGapMs) * size_t(sampleRate) / 1000;
            ++done;
        }
        if (segment.pauseAfterMs > 0) {
            // A written pause replaces the short joining gap.
            out.insert(out.end(), size_t(segment.pauseAfterMs) * size_t(sampleRate) / 1000, 0.0f);
            gap = 0;
        }
    }
    return out;
}

QStringList installedLanguages(const QList<TtsEngine *> &engines)
{
    QStringList out;
    for (const TtsEngine *e : engines)
        if (e && e->isInstalled())
            out += e->languages();
    out.removeDuplicates();
    out.sort();
    return out;
}

QList<TtsEngine *> enginesFor(const QList<TtsEngine *> &engines, const QString &lang)
{
    QList<TtsEngine *> out;
    for (TtsEngine *e : engines)
        if (e && e->isInstalled() && e->languages().contains(lang))
            out.append(e);
    return out;
}

TtsEngine *pickEngine(const QList<TtsEngine *> &engines, const QString &lang, const QString &chosen)
{
    const QList<TtsEngine *> able = enginesFor(engines, lang);
    for (TtsEngine *e : able)
        if (e->id() == chosen)
            return e;
    return able.value(0);
}

} // namespace dafin::speech
