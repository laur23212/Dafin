// Dafin: speaks one line with Dafin's own Supertonic 3 code (src/engine/ml/speech/tts/SupertonicCore.*),
// without Qt, so the voice samples come from exactly what the app runs. make_supertonic_samples.py
// builds and drives it: it reads the model's JSON files and hands this program plain number lists.
//
//   supertonic_say --onnx DIR --indexer FILE --style FILE --config "SR BASE COMPRESS LDIM"
//                  --lang ro --text FILE --out FILE.wav [--steps 8] [--speed 1.05] [--seed 0]
//                  [--unknown drop|lastrow|zero]
//
// --text holds the line already normalised as the app does it (SupertonicTts::normalizeForModel:
// Romanian marks folded, then NFKD), UTF-8. --indexer: the ids, whitespace-separated. --style: four
// lines: ttl dims, ttl values, dp dims, dp values. Writes 32-bit float mono WAV at the model's rate
// and prints the characters the model has no id for.
#include "engine/ml/speech/tts/SupertonicCore.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace st = drift::supertonic;

namespace {

std::u32string decodeUtf8(const std::string &s)
{
    std::u32string out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        char32_t cp = 0;
        int n = 1;
        if (c < 0x80) {
            cp = c;
        } else if ((c >> 5) == 6) {
            cp = c & 0x1F;
            n = 2;
        } else if ((c >> 4) == 14) {
            cp = c & 0x0F;
            n = 3;
        } else {
            cp = c & 0x07;
            n = 4;
        }
        for (int k = 1; k < n && i + size_t(k) < s.size(); ++k)
            cp = (cp << 6) | (static_cast<unsigned char>(s[i + size_t(k)]) & 0x3F);
        out.push_back(cp);
        i += size_t(n);
    }
    return out;
}

std::string readFile(const std::string &path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("cannot read " + path);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

template <typename T>
std::vector<T> numbers(const std::string &line)
{
    std::istringstream in(line);
    std::vector<T> out;
    T v;
    while (in >> v)
        out.push_back(v);
    return out;
}

void writeWav(const std::string &path, const std::vector<float> &pcm, int rate)
{
    std::ofstream out(path, std::ios::binary);
    if (!out)
        throw std::runtime_error("cannot write " + path);
    auto u32 = [&](uint32_t v) { out.write(reinterpret_cast<const char *>(&v), 4); };
    auto u16 = [&](uint16_t v) { out.write(reinterpret_cast<const char *>(&v), 2); };
    const uint32_t bytes = uint32_t(pcm.size() * 4);
    out.write("RIFF", 4);
    u32(36 + bytes);
    out.write("WAVEfmt ", 8);
    u32(16);
    u16(3); // IEEE float
    u16(1);
    u32(uint32_t(rate));
    u32(uint32_t(rate) * 4);
    u16(4);
    u16(32);
    out.write("data", 4);
    u32(bytes);
    out.write(reinterpret_cast<const char *>(pcm.data()), std::streamsize(bytes));
}

} // namespace

int main(int argc, char **argv)
{
    std::map<std::string, std::string> a{{"--steps", "8"}, {"--speed", "1.05"}, {"--seed", "0"}, {"--unknown", "drop"}};
    for (int i = 1; i + 1 < argc; i += 2)
        a[argv[i]] = argv[i + 1];
    for (const char *k : {"--onnx", "--indexer", "--style", "--config", "--lang", "--text", "--out"}) {
        if (!a.count(k)) {
            std::cerr << "missing " << k << "\n";
            return 2;
        }
    }
    try {
        const std::vector<int64_t> indexer = numbers<int64_t>(readFile(a["--indexer"]));
        std::istringstream styleIn(readFile(a["--style"]));
        std::string l1, l2, l3, l4;
        std::getline(styleIn, l1);
        std::getline(styleIn, l2);
        std::getline(styleIn, l3);
        std::getline(styleIn, l4);
        st::Style style;
        style.ttlShape = numbers<int64_t>(l1);
        style.ttl = numbers<float>(l2);
        style.dpShape = numbers<int64_t>(l3);
        style.dp = numbers<float>(l4);
        const std::vector<int> cfg = numbers<int>(a["--config"]);
        if (cfg.size() != 4)
            throw std::runtime_error("--config needs four numbers");
        st::Config config{cfg[0], cfg[1], cfg[2], cfg[3]};

        const std::string policy = a["--unknown"];
        const st::Unknown unknown = policy == "lastrow" ? st::Unknown::LastRow
                                  : policy == "zero"    ? st::Unknown::Zero
                                                        : st::Unknown::Drop;

        Ort::Env env(ORT_LOGGING_LEVEL_WARNING, "supertonic_say");
        Ort::SessionOptions opts;
        opts.SetIntraOpNumThreads(0);
        const std::string dir = a["--onnx"];
        auto open = [&](const char *name) {
            return std::make_unique<Ort::Session>(env, (dir + "/" + name).c_str(), opts);
        };
        auto dp = open("duration_predictor.onnx");
        auto te = open("text_encoder.onnx");
        auto ve = open("vector_estimator.onnx");
        auto vo = open("vocoder.onnx");

        const std::u32string prepared = st::prepareText(decodeUtf8(readFile(a["--text"])), a["--lang"]);
        std::u32string missing;
        const std::vector<int64_t> ids = st::textIds(prepared, indexer, &missing, unknown);
        const st::Chunk chunk = st::synthesize({dp.get(), te.get(), ve.get(), vo.get()}, config, ids, style,
                                               std::stoi(a["--steps"]), std::stof(a["--speed"]),
                                               uint32_t(std::stoul(a["--seed"])));
        writeWav(a["--out"], chunk.wav, config.sampleRate);

        std::cout << "seconds " << chunk.seconds << "\n";
        std::cout << "ids " << ids.size() << "\n";
        std::cout << "unknown";
        for (const char32_t c : missing) {
            char hex[16];
            std::snprintf(hex, sizeof hex, " U+%04X", unsigned(c));
            std::cout << hex;
        }
        std::cout << "\n";
    } catch (const std::exception &e) {
        std::cerr << "error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
