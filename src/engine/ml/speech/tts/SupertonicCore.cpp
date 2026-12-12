#include "engine/ml/speech/tts/SupertonicCore.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>

namespace drift::supertonic {

namespace {

bool inRange(char32_t c, char32_t lo, char32_t hi)
{
    return c >= lo && c <= hi;
}

// helper.py's emoji pattern.
bool isEmoji(char32_t c)
{
    return inRange(c, 0x1F600, 0x1F64F) || inRange(c, 0x1F300, 0x1F5FF)
        || inRange(c, 0x1F680, 0x1F6FF) || inRange(c, 0x1F700, 0x1F77F)
        || inRange(c, 0x1F780, 0x1F7FF) || inRange(c, 0x1F800, 0x1F8FF)
        || inRange(c, 0x1F900, 0x1F9FF) || inRange(c, 0x1FA00, 0x1FA6F)
        || inRange(c, 0x1FA70, 0x1FAFF) || inRange(c, 0x2600, 0x26FF)
        || inRange(c, 0x2700, 0x27BF) || inRange(c, 0x1F1E6, 0x1F1FF);
}

// What Python's re module counts as \s in a str pattern.
bool isSpace(char32_t c)
{
    switch (c) {
    case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D:
    case 0x1C: case 0x1D: case 0x1E: case 0x1F: case 0x20:
    case 0x85: case 0xA0: case 0x1680: case 0x2028: case 0x2029:
    case 0x202F: case 0x205F: case 0x3000:
        return true;
    default:
        return inRange(c, 0x2000, 0x200A);
    }
}

void replaceAll(std::u32string &s, const std::u32string &from, const std::u32string &to)
{
    if (from.empty())
        return;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::u32string::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
}

// One mask row per length, as [n, 1, maxLen] floats.
std::vector<float> lengthMask(const std::vector<int64_t> &lengths, int64_t maxLen)
{
    std::vector<float> mask(lengths.size() * size_t(maxLen), 0.0f);
    for (size_t b = 0; b < lengths.size(); ++b)
        for (int64_t i = 0; i < std::min(lengths[b], maxLen); ++i)
            mask[b * size_t(maxLen) + size_t(i)] = 1.0f;
    return mask;
}

Ort::Value tensor(const Ort::MemoryInfo &mem, std::vector<float> &data, const std::vector<int64_t> &shape)
{
    return Ort::Value::CreateTensor<float>(mem, data.data(), data.size(), shape.data(), shape.size());
}

} // namespace

bool Style::valid() const
{
    auto ok = [](const std::vector<float> &d, const std::vector<int64_t> &s) {
        if (s.size() != 3 || s[0] != 1)
            return false;
        int64_t n = 1;
        for (const int64_t v : s) {
            if (v <= 0)
                return false;
            n *= v;
        }
        return size_t(n) == d.size();
    };
    return ok(ttl, ttlShape) && ok(dp, dpShape);
}

const std::vector<std::string> &languages()
{
    static const std::vector<std::string> list = {
        "en", "ko", "ja", "ar", "bg", "cs", "da", "de", "el", "es", "et", "fi", "fr", "hi", "hr", "hu",
        "id", "it", "lt", "lv", "nl", "pl", "pt", "ro", "ru", "sk", "sl", "sv", "tr", "uk", "vi", "na"};
    return list;
}

bool isSupportedLanguage(const std::string &lang)
{
    const auto &l = languages();
    return std::find(l.begin(), l.end(), lang) != l.end();
}

std::u32string prepareText(const std::u32string &nfkd, const std::string &lang)
{
    if (!isSupportedLanguage(lang))
        throw std::runtime_error("Supertonic does not support language " + lang);

    std::u32string text;
    text.reserve(nfkd.size() + 16);
    for (const char32_t c : nfkd)
        if (!isEmoji(c))
            text.push_back(c);

    // Dashes, quotes, brackets and arrows, in helper.py's order.
    static const std::pair<std::u32string, std::u32string> replacements[] = {
        {U"–", U"-"}, {U"‑", U"-"}, {U"—", U"-"}, {U"_", U" "},
        {U"“", U"\""}, {U"”", U"\""}, {U"‘", U"'"}, {U"’", U"'"},
        {U"´", U"'"}, {U"`", U"'"}, {U"[", U" "}, {U"]", U" "}, {U"|", U" "},
        {U"/", U" "}, {U"#", U" "}, {U"→", U" "}, {U"←", U" "},
    };
    for (const auto &[from, to] : replacements)
        replaceAll(text, from, to);

    text.erase(std::remove_if(text.begin(), text.end(),
                              [](char32_t c) {
                                  return c == U'♥' || c == U'☆' || c == U'♡'
                                      || c == U'©' || c == U'\\';
                              }),
               text.end());

    static const std::pair<std::u32string, std::u32string> expressions[] = {
        {U"@", U" at "}, {U"e.g.,", U"for example, "}, {U"i.e.,", U"that is, "}};
    for (const auto &[from, to] : expressions)
        replaceAll(text, from, to);

    for (const char32_t p : {U',', U'.', U'!', U'?', U';', U':', U'\''})
        replaceAll(text, std::u32string{U' ', p}, std::u32string{p});

    for (const std::u32string &twice : {std::u32string(U"\"\""), std::u32string(U"''"), std::u32string(U"``")}) {
        while (text.find(twice) != std::u32string::npos)
            replaceAll(text, twice, twice.substr(1));
    }

    // Collapse white space and trim.
    std::u32string collapsed;
    collapsed.reserve(text.size());
    bool pendingSpace = false;
    for (const char32_t c : text) {
        if (isSpace(c)) {
            pendingSpace = !collapsed.empty();
            continue;
        }
        if (pendingSpace)
            collapsed.push_back(U' ');
        pendingSpace = false;
        collapsed.push_back(c);
    }
    if (collapsed.empty())
        return {};

    static const std::u32string closers = U".!?;:,'\")]}…。」』】〉》›»";
    if (closers.find(collapsed.back()) == std::u32string::npos)
        collapsed.push_back(U'.');

    std::u32string tag(lang.begin(), lang.end());
    return U"<" + tag + U">" + collapsed + U"</" + tag + U">";
}

std::vector<int64_t> textIds(const std::u32string &prepared, const std::vector<int64_t> &indexer,
                             std::u32string *unknown, Unknown policy)
{
    std::vector<int64_t> ids;
    ids.reserve(prepared.size());
    for (const char32_t c : prepared) {
        const int64_t id = size_t(c) < indexer.size() ? indexer[size_t(c)] : -1;
        if (id >= 0) {
            ids.push_back(id);
            continue;
        }
        if (unknown && unknown->find(c) == std::u32string::npos)
            unknown->push_back(c);
        if (policy == Unknown::LastRow)
            ids.push_back(-1);
        else if (policy == Unknown::Zero)
            ids.push_back(0);
    }
    return ids;
}

Chunk synthesize(const Sessions &s, const Config &cfg, const std::vector<int64_t> &idsIn,
                 const Style &style, int totalSteps, float speed, uint32_t seed,
                 const std::function<bool(int, int)> &step)
{
    if (!s.durationPredictor || !s.textEncoder || !s.vectorEstimator || !s.vocoder)
        throw std::runtime_error("Supertonic sessions are not loaded");
    if (!style.valid())
        throw std::runtime_error("Invalid Supertonic voice style");
    if (idsIn.empty())
        return {};
    totalSteps = std::clamp(totalSteps, 1, 64);
    speed = std::clamp(speed, 0.5f, 2.0f);

    const Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    const Ort::RunOptions run{nullptr};

    std::vector<int64_t> ids = idsIn;
    const int64_t textLen = int64_t(ids.size());
    const std::vector<int64_t> idsShape = {1, textLen};
    const std::vector<int64_t> textMaskShape = {1, 1, textLen};
    std::vector<float> textMask = lengthMask({textLen}, textLen);
    std::vector<float> styleTtl = style.ttl;
    std::vector<float> styleDp = style.dp;

    // Duration.
    float seconds = 0.0f;
    {
        std::vector<Ort::Value> in;
        in.push_back(Ort::Value::CreateTensor<int64_t>(mem, ids.data(), ids.size(), idsShape.data(), 2));
        in.push_back(tensor(mem, styleDp, style.dpShape));
        in.push_back(tensor(mem, textMask, textMaskShape));
        const char *inNames[] = {"text_ids", "style_dp", "text_mask"};
        const char *outNames[] = {"duration"};
        auto out = s.durationPredictor->Run(run, inNames, in.data(), in.size(), outNames, 1);
        seconds = out[0].GetTensorData<float>()[0] / speed;
    }
    if (!std::isfinite(seconds) || seconds <= 0.0f)
        throw std::runtime_error("Supertonic predicted no speech for this text");
    seconds = std::min(seconds, 60.0f);

    // Text embedding.
    std::vector<float> textEmb;
    std::vector<int64_t> textEmbShape;
    {
        std::vector<Ort::Value> in;
        in.push_back(Ort::Value::CreateTensor<int64_t>(mem, ids.data(), ids.size(), idsShape.data(), 2));
        in.push_back(tensor(mem, styleTtl, style.ttlShape));
        in.push_back(tensor(mem, textMask, textMaskShape));
        const char *inNames[] = {"text_ids", "style_ttl", "text_mask"};
        const char *outNames[] = {"text_emb"};
        auto out = s.textEncoder->Run(run, inNames, in.data(), in.size(), outNames, 1);
        auto info = out[0].GetTensorTypeAndShapeInfo();
        textEmbShape = info.GetShape();
        const float *p = out[0].GetTensorData<float>();
        textEmb.assign(p, p + info.GetElementCount());
    }

    // Noise in the latent space, masked to the predicted length (helper.py's sample_noisy_latent).
    const double wavLen = double(seconds) * cfg.sampleRate;
    const int64_t wavSamples = int64_t(wavLen);
    const int64_t chunkSize = int64_t(cfg.baseChunkSize) * cfg.chunkCompressFactor;
    const int64_t latentLen = std::max<int64_t>(1, int64_t((wavLen + double(chunkSize) - 1.0) / double(chunkSize)));
    const int64_t latentDim = int64_t(cfg.latentDim) * cfg.chunkCompressFactor;
    const int64_t maskLen = (wavSamples + chunkSize - 1) / chunkSize;
    std::vector<float> latentMask = lengthMask({maskLen}, latentLen);
    const std::vector<int64_t> latentShape = {1, latentDim, latentLen};
    const std::vector<int64_t> latentMaskShape = {1, 1, latentLen};

    std::vector<float> xt(size_t(latentDim * latentLen));
    std::mt19937 rng(seed);
    std::normal_distribution<float> normal(0.0f, 1.0f);
    for (int64_t d = 0; d < latentDim; ++d)
        for (int64_t t = 0; t < latentLen; ++t)
            xt[size_t(d * latentLen + t)] = normal(rng) * latentMask[size_t(t)];

    std::vector<float> total = {float(totalSteps)};
    const std::vector<int64_t> scalarShape = {1};
    for (int i = 0; i < totalSteps; ++i) {
        if (step && !step(i, totalSteps + 1))
            return {};
        std::vector<float> current = {float(i)};
        std::vector<Ort::Value> in;
        in.push_back(tensor(mem, xt, latentShape));
        in.push_back(tensor(mem, textEmb, textEmbShape));
        in.push_back(tensor(mem, styleTtl, style.ttlShape));
        in.push_back(tensor(mem, textMask, textMaskShape));
        in.push_back(tensor(mem, latentMask, latentMaskShape));
        in.push_back(tensor(mem, total, scalarShape));
        in.push_back(tensor(mem, current, scalarShape));
        const char *inNames[] = {"noisy_latent", "text_emb", "style_ttl", "text_mask",
                                 "latent_mask", "total_step", "current_step"};
        const char *outNames[] = {"denoised_latent"};
        auto out = s.vectorEstimator->Run(run, inNames, in.data(), in.size(), outNames, 1);
        const float *p = out[0].GetTensorData<float>();
        if (out[0].GetTensorTypeAndShapeInfo().GetElementCount() != xt.size())
            throw std::runtime_error("Unexpected Supertonic latent size");
        std::copy(p, p + xt.size(), xt.begin());
    }

    Chunk chunk;
    {
        std::vector<Ort::Value> in;
        in.push_back(tensor(mem, xt, latentShape));
        const char *inNames[] = {"latent"};
        const char *outNames[] = {"wav_tts"};
        auto out = s.vocoder->Run(run, inNames, in.data(), in.size(), outNames, 1);
        const size_t n = out[0].GetTensorTypeAndShapeInfo().GetElementCount();
        const float *p = out[0].GetTensorData<float>();
        chunk.wav.assign(p, p + std::min<size_t>(n, size_t(wavSamples)));
    }
    chunk.seconds = seconds;
    if (step)
        step(totalSteps + 1, totalSteps + 1); // finished: report only, nothing left to cancel
    return chunk;
}

} // namespace drift::supertonic
