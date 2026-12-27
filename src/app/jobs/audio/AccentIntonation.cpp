#include "app/jobs/audio/AccentIntonation.h"

#include "engine/audio/analysis/RealFft.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>

namespace dafin::accent {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kLowestHz = 60;
constexpr double kHighestHz = 500;
// Further than this a voice stops sounding like itself.
constexpr double kMostSemitones = 8;
constexpr double kMostDb = 5;

size_t hopsIn(const std::vector<float> &pcm, int rate)
{
    return size_t(double(pcm.size()) / (rate * kPitchHop));
}

// Averages over ±radius with a triangle.
std::vector<double> smoothed(const std::vector<double> &x, int radius)
{
    std::vector<double> out(x.size());
    for (int i = 0; i < int(x.size()); ++i) {
        double sum = 0, weight = 0;
        for (int d = -radius; d <= radius; ++d) {
            const int at = std::clamp(i + d, 0, int(x.size()) - 1);
            const double w = radius + 1 - std::abs(d);
            sum += w * x[size_t(at)];
            weight += w;
        }
        out[size_t(i)] = sum / weight;
    }
    return out;
}

// The pitch as a melody: log2 Hz, drawn through the unvoiced sounds. Empty with too little voice.
std::vector<double> melody(std::vector<float> track)
{
    // A flicker of three hops or less is noise, not a note.
    for (size_t i = 0; i < track.size();) {
        size_t end = i;
        while (end < track.size() && track[end] > 0)
            ++end;
        if (end - i <= 3)
            std::fill(track.begin() + std::ptrdiff_t(i), track.begin() + std::ptrdiff_t(end), 0.0f);
        i = end + 1;
    }
    std::vector<double> out(track.size());
    int last = -1, voiced = 0;
    for (int i = 0; i < int(track.size()); ++i) {
        if (track[size_t(i)] <= 0)
            continue;
        ++voiced;
        const double now = std::log2(track[size_t(i)]);
        const double from = last < 0 ? now : out[size_t(last)];
        for (int k = last + 1; k <= i; ++k)
            out[size_t(k)] = last < 0 ? now : from + (now - from) * (k - last) / double(i - last);
        last = i;
    }
    if (voiced < 12)
        return {};
    for (int k = last + 1; k < int(out.size()); ++k)
        out[size_t(k)] = out[size_t(last)];
    return smoothed(out, 3);
}

double at(const std::vector<double> &x, double position)
{
    const double p = std::clamp(position, 0.0, double(x.size() - 1));
    const size_t i = size_t(p);
    const double f = p - double(i);
    return i + 1 < x.size() ? x[i] * (1 - f) + x[i + 1] * f : x[i];
}

// Loudness of each hop in dB.
std::vector<double> loudness(const std::vector<float> &pcm, int rate)
{
    std::vector<double> out(hopsIn(pcm, rate));
    const double hop = rate * kPitchHop;
    for (size_t h = 0; h < out.size(); ++h) {
        const size_t from = size_t(double(h) * hop);
        const size_t to = std::min(pcm.size(), size_t(double(h + 1) * hop));
        double sum = 0;
        for (size_t i = from; i < to; ++i)
            sum += double(pcm[i]) * pcm[i];
        out[h] = 10 * std::log10(sum / double(std::max<size_t>(1, to - from)) + 1e-9);
    }
    return out;
}

// From the first to the last hop somebody speaks in: [first, second).
std::pair<size_t, size_t> speechOf(const std::vector<double> &levels)
{
    if (levels.empty())
        return {0, 0};
    const double pause = std::max(-70.0, *std::max_element(levels.begin(), levels.end()) - 32);
    size_t from = 0, to = levels.size();
    while (from < to && levels[from] < pause)
        ++from;
    while (to > from && levels[to - 1] < pause)
        --to;
    return {from, to};
}

constexpr int kBands = 26;
constexpr int kCoefficients = 13;
using Sound = std::array<float, kCoefficients>;

// What each hop sounds like (mel cepstrum), with the voice's and the microphone's average removed.
std::vector<Sound> soundsOf(const std::vector<float> &pcm, int rate)
{
    const size_t hops = hopsIn(pcm, rate);
    const int size = rate >= 32000 ? 2048 : 1024;
    const int window = std::min(size, int(rate * 0.03));
    drift::RealFft fft(size);
    if (!fft.ok() || hops == 0)
        return {};
    const auto mel = [](double hz) { return 2595 * std::log10(1 + hz / 700); };
    std::array<double, kBands + 2> edges;
    const double low = mel(100), high = mel(std::min(7000.0, rate / 2.0));
    for (int b = 0; b < kBands + 2; ++b)
        edges[size_t(b)] = 700 * (std::pow(10, (low + (high - low) * b / (kBands + 1)) / 2595) - 1) * size / rate;

    std::vector<Sound> out(hops);
    for (size_t h = 0; h < hops; ++h) {
        const std::int64_t middle = std::int64_t((double(h) + 0.5) * rate * kPitchHop);
        std::fill(fft.in(), fft.in() + size, 0.0f);
        for (int i = 0; i < window; ++i) {
            const std::int64_t s = middle - window / 2 + i;
            if (s < 1 || s >= std::int64_t(pcm.size()))
                continue;
            const double hann = 0.5 - 0.5 * std::cos(2 * kPi * i / (window - 1));
            fft.in()[i] = float(hann * (pcm[size_t(s)] - 0.95 * pcm[size_t(s - 1)]));
        }
        fft.run();
        std::array<double, kBands> bands;
        for (int b = 0; b < kBands; ++b) {
            const double a = edges[size_t(b)], c = edges[size_t(b + 1)], e = edges[size_t(b + 2)];
            double sum = 0;
            for (int k = int(std::ceil(a)); k <= int(e) && k <= size / 2; ++k) {
                const double re = fft.out()[k * 2], im = fft.out()[k * 2 + 1];
                sum += (k < c ? (k - a) / (c - a) : (e - k) / (e - c)) * (re * re + im * im);
            }
            bands[size_t(b)] = std::log(sum + 1e-7);
        }
        for (int c = 0; c < kCoefficients; ++c) {
            double sum = 0;
            for (int b = 0; b < kBands; ++b)
                sum += bands[size_t(b)] * std::cos(kPi * c * (b + 0.5) / kBands);
            out[h][size_t(c)] = float(sum);
        }
    }
    for (int c = 0; c < kCoefficients; ++c) {
        double mean = 0, spread = 0;
        for (const Sound &s : out)
            mean += s[size_t(c)];
        mean /= double(hops);
        for (const Sound &s : out)
            spread += (s[size_t(c)] - mean) * (s[size_t(c)] - mean);
        spread = std::sqrt(spread / double(hops)) + 1e-6;
        for (Sound &s : out)
            s[size_t(c)] = float((s[size_t(c)] - mean) / spread);
    }
    return out;
}

} // namespace

std::vector<float> pitchTrack(const std::vector<float> &pcm, int rate)
{
    // 8 kHz holds every pitch of a voice.
    const int step = std::max(1, rate / 8000);
    const double low = double(rate) / step;
    std::vector<double> x(pcm.size() / size_t(step));
    for (size_t i = 0; i < x.size(); ++i) {
        double sum = 0;
        for (int k = 0; k < step; ++k)
            sum += pcm[i * size_t(step) + size_t(k)];
        x[i] = sum / step;
    }
    const size_t hops = hopsIn(pcm, rate);
    std::vector<float> out(hops, 0.0f);
    const int window = int(low * 0.03);
    const int shortest = int(low / kHighestHz), longest = int(low / kLowestHz);

    double loudest = 0;
    std::vector<double> energy(hops, 0.0);
    const auto startOf = [&](size_t h) {
        return std::int64_t((double(h) + 0.5) * low * kPitchHop) - (window + longest) / 2;
    };
    const auto sample = [&x](std::int64_t i) { return i >= 0 && i < std::int64_t(x.size()) ? x[size_t(i)] : 0.0; };
    for (size_t h = 0; h < hops; ++h) {
        for (int i = 0; i < window; ++i)
            energy[h] += sample(startOf(h) + i) * sample(startOf(h) + i);
        loudest = std::max(loudest, energy[h]);
    }
    if (loudest <= 1e-7 * window)
        return out;

    // Each hop's likely pitches, the first being "none"; then the smoothest path through them, so a
    // single hop cannot jump an octave (Boersma's costs).
    struct Guess
    {
        double hz = 0;
        double score = 0;
        int from = 0;
    };
    std::vector<std::vector<Guess>> guesses(hops);
    std::vector<double> match(size_t(longest + 2));
    for (size_t h = 0; h < hops; ++h) {
        const double quiet = std::sqrt(energy[h] / loudest);
        guesses[h].push_back(Guess{0, 0.45 + std::max(0.0, 2.0 - quiet / 0.02), 0});
        if (energy[h] <= 0)
            continue;
        const std::int64_t s = startOf(h);
        for (int lag = shortest - 1; lag <= longest + 1; ++lag) {
            double dot = 0, other = 0;
            for (int i = 0; i < window; ++i) {
                const double b = sample(s + i + lag);
                dot += sample(s + i) * b;
                other += b * b;
            }
            match[size_t(lag)] = other > 0 ? dot / std::sqrt(energy[h] * other) : 0;
        }
        std::vector<Guess> peaks;
        for (int lag = shortest; lag <= longest; ++lag) {
            const double a = match[size_t(lag - 1)], b = match[size_t(lag)], c = match[size_t(lag + 1)];
            if (b < 0.3 || b < a || b <= c)
                continue;
            const double bend = a - 2 * b + c;
            const double exact = lag + (bend < 0 ? 0.5 * (a - c) / bend : 0);
            // Of a period and its double, both fitting, the shorter.
            peaks.push_back(Guess{low / exact, b - 0.03 * std::log2(exact * kHighestHz / low), 0});
        }
        std::sort(peaks.begin(), peaks.end(), [](const Guess &a, const Guess &b) { return a.score > b.score; });
        if (peaks.size() > 5)
            peaks.resize(5);
        guesses[h].insert(guesses[h].end(), peaks.begin(), peaks.end());
    }
    for (size_t h = 1; h < hops; ++h) {
        for (Guess &now : guesses[h]) {
            double best = -1e18;
            for (int p = 0; p < int(guesses[h - 1].size()); ++p) {
                const Guess &before = guesses[h - 1][size_t(p)];
                double cost = 0;
                if ((before.hz > 0) != (now.hz > 0))
                    cost = 0.14;
                else if (now.hz > 0)
                    cost = 0.6 * std::abs(std::log2(now.hz / before.hz));
                if (before.score - cost > best) {
                    best = before.score - cost;
                    now.from = p;
                }
            }
            now.score += best;
        }
    }
    int pick = 0;
    for (int p = 1; p < int(guesses.back().size()); ++p) {
        if (guesses.back()[size_t(p)].score > guesses.back()[size_t(pick)].score)
            pick = p;
    }
    for (size_t h = hops; h-- > 0;) {
        const Guess &g = guesses[h][size_t(pick)];
        out[h] = float(g.hz);
        pick = g.from;
    }
    return out;
}

std::vector<float> alignSpeech(const std::vector<float> &made, const std::vector<float> &spoken, int rate)
{
    // Silence around the words would be matched to words; only what is spoken takes part.
    const auto [madeFrom, madeTo] = speechOf(smoothed(loudness(made, rate), 2));
    const auto [spokenFrom, spokenTo] = speechOf(smoothed(loudness(spoken, rate), 2));
    const auto cut = [rate](const std::vector<float> &x, size_t from, size_t to) {
        const double hop = rate * kPitchHop;
        return std::vector<float>(x.begin() + std::ptrdiff_t(double(from) * hop),
                                  x.begin() + std::ptrdiff_t(std::min(double(x.size()), std::ceil(double(to) * hop))));
    };
    const std::vector<Sound> a = soundsOf(cut(made, madeFrom, madeTo), rate);
    const std::vector<Sound> b = soundsOf(cut(spoken, spokenFrom, spokenTo), rate);
    const size_t n = a.size(), m = b.size();
    if (n == 0 || m == 0)
        return {};
    std::vector<float> cost(n * m);
    std::vector<std::uint8_t> step(n * m, 0);
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < m; ++j) {
            float d = 0;
            for (int c = 0; c < kCoefficients; ++c) {
                const float off = a[i][size_t(c)] - b[j][size_t(c)];
                d += off * off;
            }
            d = std::sqrt(d);
            // Standing still in one of the two costs a little, or silence would soak up words.
            const float up = i > 0 ? cost[(i - 1) * m + j] + d + 0.6f : 1e30f;
            const float left = j > 0 ? cost[i * m + j - 1] + d + 0.6f : 1e30f;
            const float both = i > 0 && j > 0 ? cost[(i - 1) * m + j - 1] + d : i + j == 0 ? d : 1e30f;
            const float best = std::min({up, left, both});
            cost[i * m + j] = best;
            step[i * m + j] = best == both ? 0 : best == up ? 1 : 2;
        }
    }
    std::vector<double> sum(n, 0.0);
    std::vector<int> count(n, 0);
    size_t i = n - 1, j = m - 1;
    for (;;) {
        sum[i] += double(j);
        ++count[i];
        if (i == 0 && j == 0)
            break;
        const std::uint8_t s = step[i * m + j];
        if (s != 2 && i > 0)
            --i;
        if (s != 1 && j > 0)
            --j;
    }
    for (size_t k = 0; k < n; ++k)
        sum[k] /= std::max(1, count[k]);
    const std::vector<double> path = smoothed(sum, 3);
    std::vector<float> out(hopsIn(made, rate));
    for (size_t k = 0; k < out.size(); ++k)
        out[k] = float(double(spokenFrom) + at(path, double(k) - double(madeFrom)));
    return out;
}

std::vector<float> reshapePitch(const std::vector<float> &pcm, int rate, const std::vector<float> &ratio)
{
    const std::vector<float> track = pitchTrack(pcm, rate);
    if (ratio.size() < track.size())
        return pcm;
    const double hop = rate * kPitchHop;
    const std::int64_t n = std::int64_t(pcm.size());
    std::vector<double> sum(pcm.size(), 0.0), weight(pcm.size(), 0.0), keep(pcm.size(), 1.0);

    for (size_t first = 0; first < track.size();) {
        if (track[first] <= 0) {
            ++first;
            continue;
        }
        size_t last = first;
        while (last + 1 < track.size() && track[last + 1] > 0)
            ++last;
        const std::int64_t from = std::int64_t(double(first) * hop);
        const std::int64_t to = std::min(n, std::int64_t(double(last + 1) * hop));
        const auto hopAt = [&](double s) { return std::clamp(size_t(s / hop), first, last); };
        const auto periodAt = [&](double s) { return double(rate) / track[hopAt(s)]; };

        // A mark on the same spot of every period: the loudest one first, then by likeness.
        std::vector<std::int64_t> marks;
        std::int64_t mark = from;
        for (std::int64_t s = from; s < std::min(to, from + std::int64_t(periodAt(double(from)))); ++s) {
            if (std::abs(pcm[size_t(s)]) > std::abs(pcm[size_t(mark)]))
                mark = s;
        }
        while (mark < to) {
            marks.push_back(mark);
            const double period = periodAt(double(mark));
            const std::int64_t half = std::int64_t(period / 2);
            std::int64_t next = mark + std::int64_t(std::lround(period));
            double best = -2;
            const std::int64_t reach = std::int64_t(period * 0.2);
            const std::int64_t middle = next;
            for (std::int64_t c = middle - reach; c <= middle + reach; ++c) {
                double dot = 0, one = 1e-9, two = 1e-9;
                for (std::int64_t k = -half; k <= half; ++k) {
                    if (mark + k < 0 || c + k >= n)
                        continue;
                    const double a = pcm[size_t(mark + k)], b = pcm[size_t(c + k)];
                    dot += a * b;
                    one += a * a;
                    two += b * b;
                }
                const double like = dot / std::sqrt(one * two);
                if (like > best) {
                    best = like;
                    next = c;
                }
            }
            mark = std::max(next, mark + 1);
        }

        // The same periods, laid down closer together or further apart.
        if (marks.size() >= 3) {
            size_t nearest = 0;
            for (double t = double(marks.front()); t <= double(marks.back());) {
                while (nearest + 1 < marks.size()
                       && std::abs(double(marks[nearest + 1]) - t) <= std::abs(double(marks[nearest]) - t))
                    ++nearest;
                const std::int64_t centre = marks[nearest];
                const double period = nearest + 1 < marks.size() ? double(marks[nearest + 1] - centre)
                                                                 : double(centre - marks[nearest - 1]);
                const std::int64_t width = std::int64_t(period);
                const std::int64_t shift = std::int64_t(std::lround(t)) - centre;
                for (std::int64_t k = -width; k <= width; ++k) {
                    const std::int64_t src = centre + k, dst = src + shift;
                    if (src < 0 || src >= n || dst < 0 || dst >= n)
                        continue;
                    const double hann = 0.5 + 0.5 * std::cos(kPi * double(k) / double(width));
                    sum[size_t(dst)] += hann * pcm[size_t(src)];
                    weight[size_t(dst)] += hann;
                }
                t += period / std::clamp(double(ratio[hopAt(t)]), 0.4, 2.5);
            }
            // The original only outside the voiced stretch, meeting it over a few milliseconds.
            const std::int64_t blend = std::max<std::int64_t>(1, rate / 200);
            for (std::int64_t s = marks.front(); s <= marks.back(); ++s) {
                const double edge = double(std::min(s - marks.front(), marks.back() - s)) / double(blend);
                keep[size_t(s)] = std::max(0.0, 1.0 - edge);
            }
        }
        first = last + 1;
    }
    std::vector<float> out(pcm.size());
    for (size_t i = 0; i < pcm.size(); ++i) {
        // Outside a voiced stretch grains only reach over its edge; there the original stands.
        const double w = keep[i] >= 1.0 ? 0.0 : weight[i];
        const double s = keep[i] >= 1.0 ? 0.0 : sum[i];
        out[i] = float((s + keep[i] * pcm[i]) / std::max(0.6, w + keep[i]));
    }
    return out;
}

std::vector<float> withIntonation(const std::vector<float> &made, const std::vector<float> &spoken, int rate)
{
    const std::vector<float> track = pitchTrack(made, rate);
    const std::vector<double> now = melody(track);
    const std::vector<double> wanted = melody(pitchTrack(spoken, rate));
    const std::vector<float> path = alignSpeech(made, spoken, rate);
    if (now.empty() || wanted.empty() || path.size() != now.size())
        return made;

    std::vector<double> bend(now.size());
    for (size_t h = 0; h < now.size(); ++h)
        bend[h] = std::clamp(at(wanted, path[h]) - now[h], -kMostSemitones / 12, kMostSemitones / 12);
    bend = smoothed(bend, 2);
    std::vector<float> ratio(bend.size());
    for (size_t h = 0; h < bend.size(); ++h)
        ratio[h] = float(std::exp2(bend[h]));
    std::vector<float> out = reshapePitch(made, rate, ratio);

    // Emphasis: which words are louder, not how loud the whole is.
    const std::vector<double> mine = loudness(spoken, rate), theirs = loudness(out, rate);
    const double floorMine = *std::max_element(mine.begin(), mine.end()) - 30;
    const double floorTheirs = *std::max_element(theirs.begin(), theirs.end()) - 30;
    std::vector<double> lift(theirs.size(), 0.0);
    double mean = 0;
    int counted = 0;
    const std::vector<double> softMine = smoothed(mine, 8), softTheirs = smoothed(theirs, 8);
    std::vector<bool> both(theirs.size(), false);
    for (size_t h = 0; h < theirs.size() && h < path.size(); ++h) {
        const double other = at(softMine, path[h]);
        if (softTheirs[h] < floorTheirs || other < floorMine)
            continue;
        both[h] = true;
        lift[h] = other - softTheirs[h];
        mean += lift[h];
        ++counted;
    }
    if (counted == 0)
        return out;
    mean /= counted;
    for (size_t h = 0; h < lift.size(); ++h)
        lift[h] = both[h] ? std::clamp(lift[h] - mean, -kMostDb, kMostDb) : 0.0;
    lift = smoothed(lift, 8);
    const double hop = rate * kPitchHop;
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = float(out[i] * std::pow(10, at(lift, double(i) / hop - 0.5) / 20));
    return out;
}

} // namespace dafin::accent
