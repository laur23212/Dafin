// Dafin: the rules that fit a text box around its text (core/text/TextBoxFit.h). The measure here
// is a stand-in font (every character 10 wide, every line 20 tall), so only the rules are tested.
#include <QtTest>

#include "core/text/TextBoxFit.h"

using drift::TextAlign;
using drift::TextBox;
using drift::TextMeasure;
using drift::TextVAlign;

namespace {

TextMeasure measure(const QString &text, double width)
{
    TextMeasure out;
    int lines = 0;
    const int perLine = qMax(1, int(width / 10.0));
    for (const QString &paragraph : text.split(QLatin1Char('\n'))) {
        const int n = int(paragraph.size());
        lines += qMax(1, (n + perLine - 1) / perLine);
        out.softWrapped = out.softWrapped || n > perLine;
        out.widest = qMax(out.widest, 10.0 * qMin(n, perLine));
    }
    out.height = 20.0 * lines;
    return out;
}

TextBox fit(const TextBox &ref, const QString &oldText, const QString &newText,
            TextAlign align = TextAlign::Left, TextVAlign valign = TextVAlign::Top)
{
    return drift::fitTextBox(ref, oldText, newText, 1000, 600, 0.0, align, valign, measure);
}

QString chars(int n) { return QString(n, QLatin1Char('a')); }

} // namespace

class TextBoxFitTest : public QObject
{
    Q_OBJECT

private slots:
    // The empty row: fewer lines than before make a shorter box.
    void shorterTextShrinksTheColumn()
    {
        const TextBox box = fit({100, 100, 800, 100}, chars(400), chars(150));
        QCOMPARE(box.w, 800.0);
        QCOMPARE(box.h, 40.0);
        QCOMPARE(box.x, 100.0);
        QCOMPARE(box.y, 100.0);
    }

    void wholeLinesAreHugged()
    {
        const TextBox box = fit({100, 100, 800, 100}, chars(400), QStringLiteral("abc\nabcdef"));
        QCOMPARE(box.w, 61.0);
        QCOMPARE(box.h, 40.0);
    }

    // A box hugging a heading does not make the next paste a narrow column.
    void aHuggingBoxSpreadsForALongPaste()
    {
        const TextBox box = fit({100, 100, 61, 20}, QStringLiteral("abcdef"), chars(200));
        QCOMPARE(box.w, 800.0); // the frame less the same margin on both sides
        QCOMPARE(box.h, 60.0);
        QCOMPARE(box.x, 100.0);
    }

    // Too tall for the picture: wider, then moved so it stays inside.
    void tooTallSpreadsAndStaysInside()
    {
        const TextBox box = fit({200, 100, 300, 100}, chars(200), chars(2400));
        QCOMPARE(box.w, 950.0);
        QCOMPARE(box.h, 520.0);
        QVERIFY(box.x >= 0.0 && box.x + box.w <= 1000.0);
        QVERIFY(box.y >= 0.0 && box.y + box.h <= 600.0);
    }

    void theAlignedEdgeStaysPut()
    {
        const TextBox box = fit({100, 100, 400, 200}, QStringLiteral("abcdefgh"), QStringLiteral("abc"),
                                TextAlign::Center, TextVAlign::Middle);
        QCOMPARE(box.x + box.w / 2, 300.0);
        QCOMPARE(box.y + box.h / 2, 200.0);
        const TextBox right = fit({100, 100, 400, 200}, QStringLiteral("abcdefgh"), QStringLiteral("abc"),
                                  TextAlign::Right, TextVAlign::Bottom);
        QCOMPARE(right.x + right.w, 500.0);
        QCOMPARE(right.y + right.h, 300.0);
    }

    void unchangedOrBlankTextLeavesTheBox()
    {
        QCOMPARE(fit({1, 2, 300, 400}, chars(5), chars(5)).h, 400.0);
        QCOMPARE(fit({1, 2, 300, 400}, chars(5), QStringLiteral("  ")).h, 400.0);
    }
};

QTEST_APPLESS_MAIN(TextBoxFitTest)
#include "tst_textboxfit.moc"
