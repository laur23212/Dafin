#include "engine/ml/speech/tts/SpeechEmphasis.h"

#include "engine/audio/dsp/FfmpegAudioFilter.h"

#include <algorithm>
#include <cmath>

namespace drift::speech {

void applyGainDb(std::vector<float> &pcm, double gainDb)
{
    const float g = float(std::pow(10.0, gainDb / 20.0));
    for (float &s : pcm)
        s = std::clamp(s * g, -1.0f, 1.0f);
}

bool emphasizeSpan(std::vector<float> &pcm, int sampleRate, size_t from, size_t to, const EmphasisShape &shape,
                   QString *err)
{
    const size_t n = pcm.size();
    to = std::min(to, n);
    if (from >= to || sampleRate <= 0)
        return true;
    const size_t edge = std::max<size_t>(1, size_t(shape.edgeMs) * size_t(sampleRate) / 1000);
    // The changed stretch starts and ends an edge outside the word, so its onset is not clipped.
    const size_t a = from > edge ? from - edge : 0;
    const size_t b = std::min(n, to + edge);
    std::vector<float> seg(pcm.begin() + std::ptrdiff_t(a), pcm.begin() + std::ptrdiff_t(b));

    // Gain eases from 1 up to the target over the first edge and back down over the last one.
    const float peak = float(std::pow(10.0, shape.gainDb / 20.0));
    const size_t len = seg.size();
    for (size_t i = 0; i < len; ++i) {
        const double in = std::min(1.0, double(i) / double(edge));
        const double out = std::min(1.0, double(len - 1 - i) / double(edge));
        const float g = 1.0f + (peak - 1.0f) * float(std::min(in, out));
        seg[i] = std::clamp(seg[i] * g, -1.0f, 1.0f);
    }

    std::vector<float> slow = seg;
    if (std::abs(shape.tempo - 1.0) > 0.001) {
        FfmpegAudioFilter tempo;
        slow.clear();
        if (!tempo.open(sampleRate, 1, QStringLiteral("atempo=%1").arg(std::clamp(shape.tempo, 0.5, 2.0), 0, 'f', 3), err)
            || !tempo.push(seg.data(), int(seg.size()), slow, err) || !tempo.finish(slow, err))
            return false;
        if (slow.empty())
            return true;
    }

    // Crossfade both joins with the untouched audio, so atempo's phase never clicks.
    const size_t fade = std::min({edge, slow.size() / 2, len / 2});
    for (size_t i = 0; i < fade; ++i) {
        const float t = float(i) / float(fade);
        slow[i] = slow[i] * t + pcm[a + i] * (1.0f - t);
        const size_t s = slow.size() - fade + i;
        slow[s] = slow[s] * (1.0f - t) + pcm[b - fade + i] * t;
    }

    std::vector<float> out;
    out.reserve(n - (b - a) + slow.size());
    out.insert(out.end(), pcm.begin(), pcm.begin() + std::ptrdiff_t(a));
    out.insert(out.end(), slow.begin(), slow.end());
    out.insert(out.end(), pcm.begin() + std::ptrdiff_t(b), pcm.end());
    pcm = std::move(out);
    return true;
}

} // namespace drift::speech
