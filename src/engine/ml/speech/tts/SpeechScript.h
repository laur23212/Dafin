#pragma once

#include <QCoreApplication>
#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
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
    // Chatterbox's own controls. The defaults are what Dafin always did.
    // Classifier-free guidance ("CFG/Pace" in Chatterbox's app): 0 off, its app starts at 0.5.
    // Above 0 the model reads every step twice, so speech takes about twice as long to make.
    double cfgWeight = 0.0;
    double temperature = 0.8;
    double minP = 0.05;
    double topP = 1.0;              // 1 turns it off
    double repetitionPenalty = 0.0; // 0: the model's own (1.2)
    // The chosen engine's own settings, by option id (TtsEngine::options).
    QVariantMap engine;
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

// ---- Tones and reading styles -------------------------------------------------------------
//
// A script marks how a phrase should sound with tags around it: [news]…[/news] for a reading
// style, [furious]…[/furious] for a tone, nested as needed. [~id] is the same tag suggested by the
// AI and not yet kept. The voice has one recording per tone or style it can do, and each phrase is
// spoken from the recording of its innermost mark (a tone inside a style wins).

// Labels and hints are English here and translated in the "SpeechTones" context:
// QCoreApplication::translate("SpeechTones", tone.label) (speechToneLabel below).
struct SpeechTone
{
    const char *id;
    const char *label;
    const char *family;
    const char *color; // light shade = milder
    bool style;        // a reading style rather than an emotion
    const char *hint;  // how to read the sample
};

inline const std::vector<SpeechTone> &speechTones()
{
    static const std::vector<SpeechTone> tones{
        {"news", QT_TRANSLATE_NOOP("SpeechTones", "News anchor"), "style", "#4a90d9", true, QT_TRANSLATE_NOOP("SpeechTones", "Read it like the evening news: clear, even, authoritative.")},
        {"theatre", QT_TRANSLATE_NOOP("SpeechTones", "Theatre"), "style", "#9b59b6", true, QT_TRANSLATE_NOOP("SpeechTones", "Read it on a stage: big, projected, every word shaped.")},
        {"casual", QT_TRANSLATE_NOOP("SpeechTones", "Casual"), "style", "#26a69a", true, QT_TRANSLATE_NOOP("SpeechTones", "Say it like you would to a friend, relaxed and loose.")},
        {"story", QT_TRANSLATE_NOOP("SpeechTones", "Storyteller"), "style", "#b5835a", true, QT_TRANSLATE_NOOP("SpeechTones", "Read it like a bedtime story: warm, slow, with small pauses.")},
        {"cheerful", QT_TRANSLATE_NOOP("SpeechTones", "Cheerful"), "joy", "#f4b860", false, QT_TRANSLATE_NOOP("SpeechTones", "Smile while you read it.")},
        {"excited", QT_TRANSLATE_NOOP("SpeechTones", "Excited"), "joy", "#f08c00", false, QT_TRANSLATE_NOOP("SpeechTones", "Read it like the best news you heard all year.")},
        {"calm", QT_TRANSLATE_NOOP("SpeechTones", "Calm"), "calm", "#4dd0e1", false, QT_TRANSLATE_NOOP("SpeechTones", "Slow and soft, completely at ease.")},
        {"wistful", QT_TRANSLATE_NOOP("SpeechTones", "Wistful"), "sadness", "#8fa8e0", false, QT_TRANSLATE_NOOP("SpeechTones", "A little sad, remembering something that is gone.")},
        {"sad", QT_TRANSLATE_NOOP("SpeechTones", "Sad"), "sadness", "#5b7be0", false, QT_TRANSLATE_NOOP("SpeechTones", "Heavy and low, close to tears.")},
        {"irritated", QT_TRANSLATE_NOOP("SpeechTones", "Irritated"), "anger", "#f28b82", false, QT_TRANSLATE_NOOP("SpeechTones", "Annoyed, short on patience.")},
        {"furious", QT_TRANSLATE_NOOP("SpeechTones", "Furious"), "anger", "#d32f2f", false, QT_TRANSLATE_NOOP("SpeechTones", "Really angry, sharp and loud.")},
        {"disgusted", QT_TRANSLATE_NOOP("SpeechTones", "Disgusted"), "disgust", "#5fae4f", false, QT_TRANSLATE_NOOP("SpeechTones", "Like something smells terrible.")},
        {"nervous", QT_TRANSLATE_NOOP("SpeechTones", "Nervous"), "fear", "#b8c2cc", false, QT_TRANSLATE_NOOP("SpeechTones", "Unsure and a bit shaky.")},
        {"scared", QT_TRANSLATE_NOOP("SpeechTones", "Scared"), "fear", "#8e9bb0", false, QT_TRANSLATE_NOOP("SpeechTones", "Frightened, quick, breathy.")},
        {"surprised", QT_TRANSLATE_NOOP("SpeechTones", "Surprised"), "surprise", "#f06292", false, QT_TRANSLATE_NOOP("SpeechTones", "You did not see that coming.")},
        {"sarcastic", QT_TRANSLATE_NOOP("SpeechTones", "Sarcastic"), "irony", "#c6d147", false, QT_TRANSLATE_NOOP("SpeechTones", "Say the opposite of what you mean.")},
    };
    return tones;
}

// The tone's label and hint in the user's language.
inline QString speechToneLabel(const SpeechTone &tone)
{
    return QCoreApplication::translate("SpeechTones", tone.label);
}

inline QString speechToneHint(const SpeechTone &tone)
{
    return QCoreApplication::translate("SpeechTones", tone.hint);
}

inline int speechToneIndex(const QString &id)
{
    const auto &tones = speechTones();
    for (size_t i = 0; i < tones.size(); ++i) {
        if (id == QLatin1String(tones[i].id))
            return int(i);
    }
    return -1;
}

// The script with its tags taken out, and per character the innermost style and tone (an index
// into speechTones(), or -1) and whether each was only suggested.
struct TonedText
{
    QString plain;
    std::vector<int> style;
    std::vector<int> tone;
    std::vector<bool> styleSuggested;
    std::vector<bool> toneSuggested;
    // Dafin: [stress]...[/stress], yellow in the editor: said with more weight. Apart from tones and
    // styles, so a word can be furious and stressed at once.
    std::vector<bool> stress;
};

// The emphasis tag's name. Not a tone: it never picks a sample.
inline QLatin1String speechStressTag()
{
    return QLatin1String("stress");
}

inline const QRegularExpression &speechTagPattern()
{
    static const QRegularExpression re(QStringLiteral("\\[(/?)(~?)([a-z]+)\\]"));
    return re;
}

// Tags whose name is not a tone or style ([pause], [note]) are left in the text as they are. A
// closing tag with no opening one is dropped; an opening one never closed runs to the end.
inline TonedText parseToned(const QString &script)
{
    TonedText out;
    struct Open { int index; bool suggested; };
    std::vector<Open> styles, tones;
    int stressDepth = 0;
    auto append = [&](const QString &text) {
        for (const QChar c : text) {
            out.plain += c;
            out.style.push_back(styles.empty() ? -1 : styles.back().index);
            out.styleSuggested.push_back(!styles.empty() && styles.back().suggested);
            out.tone.push_back(tones.empty() ? -1 : tones.back().index);
            out.toneSuggested.push_back(!tones.empty() && tones.back().suggested);
            out.stress.push_back(stressDepth > 0);
        }
    };
    qsizetype from = 0;
    auto it = speechTagPattern().globalMatch(script);
    while (it.hasNext()) {
        const auto m = it.next();
        if (m.captured(3) == speechStressTag() && m.captured(2).isEmpty()) {
            append(script.mid(from, m.capturedStart() - from));
            from = m.capturedEnd();
            stressDepth = m.captured(1).isEmpty() ? stressDepth + 1 : std::max(0, stressDepth - 1);
            continue;
        }
        const int index = speechToneIndex(m.captured(3));
        if (index < 0)
            continue;
        append(script.mid(from, m.capturedStart() - from));
        from = m.capturedEnd();
        auto &stack = speechTones()[size_t(index)].style ? styles : tones;
        if (m.captured(1).isEmpty()) {
            stack.push_back({index, !m.captured(2).isEmpty()});
            continue;
        }
        for (auto open = stack.rbegin(); open != stack.rend(); ++open) {
            if (open->index == index) {
                stack.erase(std::next(open).base());
                break;
            }
        }
    }
    append(script.mid(from));
    return out;
}

// Writes the tags back: one style run outside, its tone runs inside, emphasis innermost.
inline QString buildToned(const TonedText &t)
{
    QString out;
    int openStyle = -1, openTone = -1;
    bool styleSug = false, toneSug = false, openStress = false;
    auto tag = [](int index, bool suggested, bool close) {
        return QStringLiteral("[%1%2%3]").arg(close ? QStringLiteral("/") : QString(),
                                              suggested ? QStringLiteral("~") : QString(),
                                              QLatin1String(speechTones()[size_t(index)].id));
    };
    const QString stressOpen = QLatin1Char('[') + speechStressTag() + QLatin1Char(']');
    const QString stressClose = QStringLiteral("[/") + speechStressTag() + QLatin1Char(']');
    for (qsizetype i = 0; i <= t.plain.size(); ++i) {
        const bool end = i == t.plain.size();
        const int style = end ? -1 : t.style[size_t(i)];
        const bool sSug = !end && style >= 0 && t.styleSuggested[size_t(i)];
        const int tone = end ? -1 : t.tone[size_t(i)];
        const bool tSug = !end && tone >= 0 && t.toneSuggested[size_t(i)];
        const bool stress = !end && i < qsizetype(t.stress.size()) && t.stress[size_t(i)];
        const bool styleChanges = style != openStyle || (style >= 0 && sSug != styleSug);
        const bool toneCloses = openTone >= 0 && (styleChanges || tone != openTone || tSug != toneSug);
        const bool toneOpens = tone >= 0 && (openTone < 0 || toneCloses);
        // Emphasis is innermost: it closes before anything around it changes, and reopens inside.
        if (openStress && (!stress || styleChanges || toneCloses || toneOpens)) {
            out += stressClose;
            openStress = false;
        }
        if (toneCloses) {
            out += tag(openTone, toneSug, true);
            openTone = -1;
        }
        if (styleChanges) {
            if (openStyle >= 0)
                out += tag(openStyle, styleSug, true);
            openStyle = style;
            styleSug = sSug;
            if (style >= 0)
                out += tag(style, sSug, false);
        }
        if (tone >= 0 && openTone < 0) {
            openTone = tone;
            toneSug = tSug;
            out += tag(tone, tSug, false);
        }
        if (stress && !openStress) {
            out += stressOpen;
            openStress = true;
        }
        if (!end)
            out += t.plain.at(i);
    }
    return out;
}

struct ScriptPart
{
    QString text;
    QString sample;      // tone or style id; empty: the voice's own recording
    bool stress = false; // [stress]: said with more weight
};

// The script cut where the sample changes. A piece with no letters or digits (", " between two
// marks) goes with the piece before it, so it is not spoken on its own.
inline QList<ScriptPart> splitByTone(const QString &script)
{
    const TonedText t = parseToned(script);
    QList<ScriptPart> parts;
    for (qsizetype i = 0; i < t.plain.size(); ++i) {
        const int index = t.tone[size_t(i)] >= 0 ? t.tone[size_t(i)] : t.style[size_t(i)];
        const QString sample = index >= 0 ? QLatin1String(speechTones()[size_t(index)].id) : QString();
        const bool stress = t.stress[size_t(i)];
        if (parts.isEmpty() || parts.last().sample != sample || parts.last().stress != stress)
            parts.append({QString(), sample, stress});
        parts.last().text += t.plain.at(i);
    }
    auto spoken = [](const QString &s) {
        for (const QChar c : s) {
            if (c.isLetterOrNumber())
                return true;
        }
        return false;
    };
    QList<ScriptPart> out;
    for (const ScriptPart &part : std::as_const(parts)) {
        const bool same = !out.isEmpty() && out.last().sample == part.sample && out.last().stress == part.stress;
        if (!out.isEmpty() && (!spoken(part.text) || same))
            out.last().text += part.text;
        else if (!out.isEmpty() && !spoken(out.last().text))
            out.last() = {out.last().text + part.text, part.sample, part.stress};
        else
            out.append(part);
    }
    return out;
}

inline QString plainSpeechText(const QString &script)
{
    return parseToned(script).plain;
}

// Puts an AI suggestion over the user's script. `suggested` must hold the same words (spacing
// may differ); returns false when it does not. Marks the user set stay; the AI only fills what is
// unmarked or was suggested before, and only with ids in `allowed`. Its marks come back as [~id].
inline bool mergeToneSuggestion(const QString &script, const QString &suggested,
                                const QStringList &allowed, QString *merged, int *added)
{
    TonedText user = parseToned(script);
    const TonedText ai = parseToned(suggested);
    std::vector<qsizetype> userPos, aiPos;
    for (qsizetype i = 0; i < user.plain.size(); ++i)
        if (!user.plain.at(i).isSpace())
            userPos.push_back(i);
    for (qsizetype i = 0; i < ai.plain.size(); ++i)
        if (!ai.plain.at(i).isSpace())
            aiPos.push_back(i);
    if (userPos.size() != aiPos.size())
        return false;
    for (size_t k = 0; k < userPos.size(); ++k) {
        if (user.plain.at(userPos[k]) != ai.plain.at(aiPos[k]))
            return false;
    }
    auto pick = [&](int index) {
        return index >= 0 && allowed.contains(QLatin1String(speechTones()[size_t(index)].id)) ? index : -1;
    };
    std::vector<int> aiStyle(size_t(user.plain.size()), -1), aiTone(size_t(user.plain.size()), -1);
    for (size_t k = 0; k < userPos.size(); ++k) {
        aiStyle[size_t(userPos[k])] = pick(ai.style[size_t(aiPos[k])]);
        aiTone[size_t(userPos[k])] = pick(ai.tone[size_t(aiPos[k])]);
    }
    // A space takes the AI's mark only when the characters on both sides have it.
    for (qsizetype i = 0; i < user.plain.size(); ++i) {
        if (!user.plain.at(i).isSpace())
            continue;
        qsizetype before = i - 1, after = i + 1;
        while (before >= 0 && user.plain.at(before).isSpace())
            --before;
        while (after < user.plain.size() && user.plain.at(after).isSpace())
            ++after;
        if (before >= 0 && after < user.plain.size()) {
            if (aiStyle[size_t(before)] == aiStyle[size_t(after)])
                aiStyle[size_t(i)] = aiStyle[size_t(before)];
            if (aiTone[size_t(before)] == aiTone[size_t(after)])
                aiTone[size_t(i)] = aiTone[size_t(before)];
        }
    }
    int count = 0;
    for (qsizetype i = 0; i < user.plain.size(); ++i) {
        const size_t c = size_t(i);
        if (user.style[c] < 0 || user.styleSuggested[c]) {
            count += aiStyle[c] >= 0 && aiStyle[c] != user.style[c] ? 1 : 0;
            user.style[c] = aiStyle[c];
            user.styleSuggested[c] = aiStyle[c] >= 0;
        }
        if (user.tone[c] < 0 || user.toneSuggested[c]) {
            count += aiTone[c] >= 0 && aiTone[c] != user.tone[c] ? 1 : 0;
            user.tone[c] = aiTone[c];
            user.toneSuggested[c] = aiTone[c] >= 0;
        }
    }
    if (merged)
        *merged = buildToned(user);
    if (added)
        *added = count;
    return true;
}

// Suggested marks: keep them as the user's own, or drop them.
inline QString keepToneSuggestions(const QString &script)
{
    TonedText t = parseToned(script);
    std::fill(t.styleSuggested.begin(), t.styleSuggested.end(), false);
    std::fill(t.toneSuggested.begin(), t.toneSuggested.end(), false);
    return buildToned(t);
}

inline QString dropToneSuggestions(const QString &script)
{
    TonedText t = parseToned(script);
    for (size_t i = 0; i < t.style.size(); ++i) {
        if (t.styleSuggested[i]) {
            t.style[i] = -1;
            t.styleSuggested[i] = false;
        }
        if (t.toneSuggested[i]) {
            t.tone[i] = -1;
            t.toneSuggested[i] = false;
        }
    }
    return buildToned(t);
}

// Draws one token from the logits: softmax at `temperature`, ignoring tokens less likely than
// minP times the best one.
inline size_t sampleSpeechToken(const std::vector<float> &scores, float temperature, float minP,
                                std::mt19937 &rng, float topP = 1.0f)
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
    if (topP > 0.0f && topP < 1.0f) {
        // Nucleus: only the most likely choices that together make up topP of what is left.
        std::vector<double> sorted = weights;
        std::sort(sorted.begin(), sorted.end(), std::greater<double>());
        double sum = 0.0, floor = sorted.front();
        for (const double w : sorted) {
            floor = w;
            sum += w;
            if (sum >= total * double(topP))
                break;
        }
        total = 0.0;
        for (double &w : weights) {
            if (w < floor)
                w = 0.0;
            total += w;
        }
    }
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
