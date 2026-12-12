#include "app/jobs/audio/SpeechScriptHighlighter.h"

#include "engine/ml/speech/tts/SpeechScript.h"

#include <QQuickTextDocument>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

#include <algorithm>
#include <QTextDocument>

namespace {

// Across lines a block carries its innermost open style and tone in its state:
// bits 0-7 style + 1, 8-15 tone + 1, 16 style suggested, 17 tone suggested, 18 emphasis open.
struct Marks
{
    int style = -1;
    int tone = -1;
    bool styleSuggested = false;
    bool toneSuggested = false;
    bool stress = false;

    static Marks fromState(int state)
    {
        if (state < 0)
            return {};
        return {(state & 0xff) - 1, ((state >> 8) & 0xff) - 1, bool(state & (1 << 16)), bool(state & (1 << 17)),
                bool(state & (1 << 18))};
    }
    int toState() const
    {
        return (style + 1) | ((tone + 1) << 8) | (styleSuggested ? 1 << 16 : 0) | (toneSuggested ? 1 << 17 : 0)
             | (stress ? 1 << 18 : 0);
    }
};

// Dafin: emphasis is a highlighter-pen yellow behind the words; a tone still colours the letters.
const QColor kStressColor(255, 214, 0);

class Highlighter : public QSyntaxHighlighter
{
public:
    explicit Highlighter(QTextDocument *document)
        : QSyntaxHighlighter(document)
    {
    }

    QColor tagColor = QColor(128, 128, 128);
    bool light = false;

protected:
    void highlightBlock(const QString &text) override
    {
        // Within a line the full stacks are kept; a line starts from the one before's innermost marks.
        const Marks start = Marks::fromState(previousBlockState());
        struct Open { int index; bool suggested; };
        std::vector<Open> styles, tones;
        if (start.style >= 0)
            styles.push_back({start.style, start.styleSuggested});
        if (start.tone >= 0)
            tones.push_back({start.tone, start.toneSuggested});
        int stressDepth = start.stress ? 1 : 0;

        auto paint = [&](qsizetype from, qsizetype to) {
            if (to <= from)
                return;
            QTextCharFormat format;
            bool any = false;
            if (!tones.empty()) {
                QColor color(QLatin1String(drift::speechTones()[size_t(tones.back().index)].color));
                if (light)
                    color = color.darker(150);
                if (tones.back().suggested) {
                    color.setAlphaF(light ? 0.75 : 0.6);
                    format.setFontItalic(true);
                }
                format.setForeground(color);
                format.setFontWeight(QFont::DemiBold);
                any = true;
            }
            if (!styles.empty()) {
                QColor color(QLatin1String(drift::speechTones()[size_t(styles.back().index)].color));
                color.setAlphaF(styles.back().suggested ? 0.18 : 0.32);
                format.setBackground(color);
                if (styles.back().suggested)
                    format.setFontItalic(true);
                any = true;
            }
            if (stressDepth > 0) {
                // Over a style's tint: the yellow wins for these words; the style still applies.
                QColor color = kStressColor;
                color.setAlphaF(light ? 0.55 : 0.45);
                format.setBackground(color);
                any = true;
            }
            if (any)
                setFormat(int(from), int(to - from), format);
        };

        QTextCharFormat tagFormat;
        tagFormat.setForeground(tagColor);
        if (document()) {
            // QML text sets its size in pixels, so either may be the one in use.
            QFont font = document()->defaultFont();
            if (font.pointSizeF() > 0)
                font.setPointSizeF(font.pointSizeF() * 0.75);
            else if (font.pixelSize() > 0)
                font.setPixelSize(std::max(8, int(font.pixelSize() * 0.75)));
            tagFormat.setFont(font);
        }

        qsizetype from = 0;
        auto it = drift::speechTagPattern().globalMatch(text);
        while (it.hasNext()) {
            const auto m = it.next();
            if (m.captured(3) == drift::speechStressTag() && m.captured(2).isEmpty()) {
                paint(from, m.capturedStart());
                setFormat(int(m.capturedStart()), int(m.capturedLength()), tagFormat);
                from = m.capturedEnd();
                stressDepth = m.captured(1).isEmpty() ? stressDepth + 1 : std::max(0, stressDepth - 1);
                continue;
            }
            const int index = drift::speechToneIndex(m.captured(3));
            if (index < 0)
                continue;
            paint(from, m.capturedStart());
            setFormat(int(m.capturedStart()), int(m.capturedLength()), tagFormat);
            from = m.capturedEnd();
            auto &stack = drift::speechTones()[size_t(index)].style ? styles : tones;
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
        paint(from, text.size());

        Marks end;
        if (!styles.empty())
            end = {styles.back().index, -1, styles.back().suggested, false};
        if (!tones.empty()) {
            end.tone = tones.back().index;
            end.toneSuggested = tones.back().suggested;
        }
        end.stress = stressDepth > 0;
        setCurrentBlockState(end.toState());
    }
};

} // namespace

SpeechScriptHighlighter::SpeechScriptHighlighter(QObject *parent)
    : QObject(parent)
{
}

SpeechScriptHighlighter::~SpeechScriptHighlighter() = default;

void SpeechScriptHighlighter::setDocument(QQuickTextDocument *document)
{
    if (document == m_document)
        return;
    const QColor color = tagColor();
    delete m_highlighter;
    m_highlighter = nullptr;
    m_document = document;
    if (document && document->textDocument()) {
        auto *h = new Highlighter(document->textDocument());
        h->tagColor = color;
        h->light = m_light;
        m_highlighter = h;
    }
    emit documentChanged();
}

QColor SpeechScriptHighlighter::tagColor() const
{
    return m_highlighter ? static_cast<Highlighter *>(m_highlighter)->tagColor : QColor(128, 128, 128);
}

void SpeechScriptHighlighter::setTagColor(const QColor &color)
{
    if (!m_highlighter || color == tagColor())
        return;
    static_cast<Highlighter *>(m_highlighter)->tagColor = color;
    m_highlighter->rehighlight();
    emit tagColorChanged();
}

void SpeechScriptHighlighter::setLightBackground(bool light)
{
    if (light == m_light)
        return;
    m_light = light;
    if (m_highlighter) {
        static_cast<Highlighter *>(m_highlighter)->light = light;
        m_highlighter->rehighlight();
    }
    emit lightBackgroundChanged();
}

#include "moc_SpeechScriptHighlighter.cpp"
