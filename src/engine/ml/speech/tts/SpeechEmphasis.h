#pragma once

#include <QString>

#include <cstddef>
#include <vector>

// Dafin: word emphasis ([stress]...[/stress]) for voice engines that have no control for it. Two
// approaches, compared by ear before one gets its UI (TtsController::emphasisMethod):
//  - aligned: the whole sentence is generated as usual, the forced aligner (CtcAligner) finds the
//    stressed words in it, and emphasizeSpan() makes them louder and slower in place;
//  - separate: the stressed words are generated on their own with more expressiveness and joined
//    in; only applyGainDb() is needed here.
namespace drift::speech {

struct EmphasisShape
{
    double gainDb = 3.0;  // louder by this much
    double tempo = 0.9;   // 0.9 = 10 % slower (FFmpeg atempo, pitch kept)
    int edgeMs = 10;      // the change eases in and out over this, and the joins crossfade
};

// Emphasises samples [from, to) of mono `pcm` in place; the buffer grows by the slowing. False
// (pcm untouched, *err set) when FFmpeg's atempo cannot be set up.
bool emphasizeSpan(std::vector<float> &pcm, int sampleRate, size_t from, size_t to,
                   const EmphasisShape &shape, QString *err);

void applyGainDb(std::vector<float> &pcm, double gainDb);

} // namespace drift::speech
