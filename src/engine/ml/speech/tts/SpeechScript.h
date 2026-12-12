#pragma once

#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

// Dafin: what happens to a script and to token choice around the speech model. Header-only and
// Qt Core only, so it can be tested without the model.
namespace drift {

struct SpeechOptions
{
    // 0 keeps the model's single most likely reading; any other value is one repeatable take.
    quint32 seed = 0;
    // Playback speed of the speech with its pitch kept; pauses are not scaled. 0.5 to 2.
    double pace = 1.0;
    // Silence where the script has a line break.
    int linePauseMs = 250;
};

struct SpeechSegment
{
    QString text; // may be empty: a pause at the very start
    int pauseAfterMs = 0;
};

// Splits at line breaks (linePauseMs) and at [pause] / [pause 1.5] / [pause 1.5s] markers.
inline QList<SpeechSegment> splitAtPauses(const QString &script, int linePauseMs)
{
    static const QRegularExpression marker(
        QStringLiteral("\\[\\s*pause(?:\\s+(\\d+(?:[.,]\\d+)?)\\s*s?)?\\s*\\]|\\n"),
        QRegularExpression::CaseInsensitiveOption);
    QList<SpeechSegment> out;
    auto add = [&out](const QString &text, int pauseMs) {
        const QString trimmed = text.trimmed();
        if (trimmed.isEmpty() && !out.isEmpty())
            out.last().pauseAfterMs = std::min(10000, std::max(out.last().pauseAfterMs, pauseMs));
        else if (!trimmed.isEmpty() || pauseMs > 0)
            out.append({trimmed, pauseMs});
    };
    qsizetype from = 0;
    auto it = marker.globalMatch(script);
    while (it.hasNext()) {
        const auto match = it.next();
        int pauseMs = linePauseMs;
        if (match.captured(0) != QLatin1String("\n")) {
            QString seconds = match.captured(1);
            seconds.replace(QLatin1Char(','), QLatin1Char('.'));
            pauseMs = seconds.isEmpty() ? 700
                                        : int(std::lround(std::min(10.0, seconds.toDouble()) * 1000.0));
        }
        add(script.mid(from, match.capturedStart() - from), pauseMs);
        from = match.capturedEnd();
    }
    add(script.mid(from), 0);
    return out;
}

// `rules` holds one "written = spoken" pair per line. Whole words only, any letter case. All rules
// are matched in one pass, so one rule's output is never rewritten by another.
inline QString applyPronunciations(const QString &text, const QString &rules)
{
    QList<std::pair<QString, QString>> pairs;
    for (const QString &line : rules.split(QLatin1Char('\n'))) {
        const qsizetype eq = line.indexOf(QLatin1Char('='));
        if (eq < 0)
            continue;
        const QString written = line.left(eq).trimmed();
        const QString spoken = line.mid(eq + 1).trimmed();
        if (!written.isEmpty() && !spoken.isEmpty())
            pairs.append({written, spoken});
    }
    if (pairs.isEmpty())
        return text;
    // Longest first, so "Dafin Pro" wins over "Dafin".
    std::stable_sort(pairs.begin(), pairs.end(), [](const auto &a, const auto &b) {
        return a.first.size() > b.first.size();
    });
    QStringList alternatives;
    for (const auto &p : std::as_const(pairs))
        alternatives << QRegularExpression::escape(p.first);
    const QRegularExpression re(
        QStringLiteral("(?<![\\p{L}\\p{N}_])(?:%1)(?![\\p{L}\\p{N}_])").arg(alternatives.join(QLatin1Char('|'))),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    QString out;
    qsizetype from = 0;
    auto it = re.globalMatch(text);
    while (it.hasNext()) {
        const auto match = it.next();
        out += text.mid(from, match.capturedStart() - from);
        QString replacement = match.captured();
        for (const auto &p : std::as_const(pairs)) {
            if (p.first.compare(match.captured(), Qt::CaseInsensitive) == 0) {
                replacement = p.second;
                break;
            }
        }
        out += replacement;
        from = match.capturedEnd();
    }
    out += text.mid(from);
    return out;
}

// Draws one token from the logits: softmax at `temperature`, ignoring tokens less likely than
// minP times the best one.
inline size_t sampleSpeechToken(const std::vector<float> &scores, float temperature, float minP,
                                std::mt19937 &rng)
{
    const size_t best = size_t(std::max_element(scores.begin(), scores.end()) - scores.begin());
    if (scores.empty() || temperature <= 0.0f)
        return best;
    std::vector<double> weights(scores.size(), 0.0);
    double total = 0.0;
    for (size_t i = 0; i < scores.size(); ++i) {
        const double w = std::exp(double(scores[i] - scores[best]) / temperature);
        if (std::isfinite(w) && w >= minP) {
            weights[i] = w;
            total += w;
        }
    }
    if (total <= 0.0)
        return best;
    // Not std::discrete_distribution: its draws differ between standard libraries.
    double pick = double(rng()) / (double(std::mt19937::max()) + 1.0) * total;
    for (size_t i = 0; i < weights.size(); ++i) {
        pick -= weights[i];
        if (weights[i] > 0.0 && pick < 0.0)
            return i;
    }
    return best;
}

} // namespace drift
