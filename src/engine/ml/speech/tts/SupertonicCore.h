#pragma once

// Supertonic 3 (Supertone Inc., archived 2026) text-to-speech on ONNX Runtime: the parts that need
// no Qt, so they can be built and checked on their own. SupertonicTts.* adds the files, the voices
// and Unicode normalisation on top.
//
// Ported from Supertone's reference code (github.com/supertone-inc/supertonic, MIT, archived at
// github.com/supertone-oss-archive/supertonic): py/helper.py is followed where it and the C++
// example differ, because the Python one is what the model was published with. In particular the
// Python one normalises the whole text to NFKD, while the C++ example only decomposes the accented
// letters of Spanish, Portuguese and French, which leaves Romanian ă ș ț as letters the model was
// not given in training.
//
// The pipeline per chunk of text: duration predictor -> text encoder -> `totalSteps` passes of the
// flow-matching vector estimator over Gaussian noise -> vocoder, 44.1 kHz mono.

#include <onnxruntime_cxx_api.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace drift::supertonic {

// From onnx/tts.json.
struct Config
{
    int sampleRate = 44100;
    int baseChunkSize = 512;     // ae.base_chunk_size
    int chunkCompressFactor = 6; // ttl.chunk_compress_factor
    int latentDim = 24;          // ttl.latent_dim
};

// One voice_styles/*.json: the style vectors for the text encoder (ttl) and the duration
// predictor (dp), each [1, a, b].
struct Style
{
    std::vector<float> ttl;
    std::vector<int64_t> ttlShape;
    std::vector<float> dp;
    std::vector<int64_t> dpShape;

    bool valid() const;
};

// The 31 languages of the open release, plus "na" (language-agnostic, no tag needed).
const std::vector<std::string> &languages();
bool isSupportedLanguage(const std::string &lang);

// helper.py's _preprocess_text, on text that is already NFKD-normalised: emoji and a few symbols
// removed, dashes, quotes and brackets simplified, spacing before punctuation removed, white space
// collapsed, a full stop added when the text does not end in punctuation, then wrapped in
// <lang>...</lang>. Empty when nothing speakable is left.
std::u32string prepareText(const std::u32string &nfkd, const std::string &lang);

// What to do with a character the model has no id for (unicode_indexer.json says -1). Romanian
// does not hit this with the pinned Supertonic 3: its alphabet has ids for the breve (U+0306),
// circumflex, comma below and cedilla, so ă â î ș ț all reach the model after NFKD (checked
// December 2026 on the pinned file; the three policies below gave identical audio). It is left for
// characters really missing, such as emoji. Supertone's three official front ends disagree:
enum class Unknown
{
    Drop,      // leave the character out (Dafin's default)
    LastRow,   // pass -1 on, which the encoder's Gather reads as its last row (py/ and cpp/ examples)
    Zero,      // id 0 (the web demo on Hugging Face)
};

// Model ids for prepared text: unicode_indexer.json maps a UTF-16 code unit to an id. `unknown`
// receives each character without one, once, so the caller can say which.
std::vector<int64_t> textIds(const std::u32string &prepared, const std::vector<int64_t> &indexer,
                             std::u32string *unknown = nullptr, Unknown policy = Unknown::Drop);

struct Sessions
{
    Ort::Session *durationPredictor = nullptr;
    Ort::Session *textEncoder = nullptr;
    Ort::Session *vectorEstimator = nullptr;
    Ort::Session *vocoder = nullptr;
};

struct Chunk
{
    std::vector<float> wav; // mono, Config::sampleRate, trimmed to the predicted length
    float seconds = 0.0f;   // predicted length after the speed change
};

// Synthesises one chunk. `speed` > 1 speaks faster (the predicted duration is divided by it); the
// reference uses 1.05 and 8 steps. `seed` makes a take repeatable. `step(done, total)` is called
// before each estimator pass and after the vocoder; returning false cancels and gives an empty
// chunk. Throws Ort::Exception on a model failure and std::runtime_error on bad input.
Chunk synthesize(const Sessions &sessions, const Config &config, const std::vector<int64_t> &ids,
                 const Style &style, int totalSteps, float speed, uint32_t seed,
                 const std::function<bool(int, int)> &step = {});

} // namespace drift::supertonic
