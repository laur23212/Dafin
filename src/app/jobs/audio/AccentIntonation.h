#pragma once

#include <vector>

// Dafin: Improve accent › Intonation "Mine". A native reading of a phrase, already in the speaker's
// voice, is lined up with the way the speaker said the same words (dynamic time warping over their
// spectra) and then given the speaker's own pitch curve and emphasis. The sounds, and so the accent,
// stay the reading's; the melody is the speaker's. Plain signal processing: no model, no download.
namespace dafin::accent {

// One value every kPitchHop seconds.
constexpr double kPitchHop = 0.01;

// The pitch in Hz, 0 where nothing is voiced.
std::vector<float> pitchTrack(const std::vector<float> &pcm, int rate);

// For every hop of `made`, the hop of `spoken` where the same sound is said.
std::vector<float> alignSpeech(const std::vector<float> &made, const std::vector<float> &spoken, int rate);

// Multiplies the pitch by `ratio` (one per hop) and keeps the length and the voice's colour
// (pitch-synchronous overlap-add).
std::vector<float> reshapePitch(const std::vector<float> &pcm, int rate, const std::vector<float> &ratio);

// `made` with the melody and the emphasis of `spoken`; both say the same words. Comes back as it
// was when either has too little voice in it to follow.
std::vector<float> withIntonation(const std::vector<float> &made, const std::vector<float> &spoken, int rate);

} // namespace dafin::accent
