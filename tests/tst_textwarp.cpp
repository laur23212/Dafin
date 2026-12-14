// Dafin: Filmora's text shapes (core/text/TextWarp.h): the maths that moves every point of the
// letters. Pure logic, no Skia: the painter only feeds glyph outlines through warpTextPoint.
#include <QtTest>

#include "core/text/TextWarp.h"

using drift::TextWarpShape;

namespace {

const QRectF kBox(100.0, 50.0, 400.0, 80.0); // a single line of letters, 400 wide, 80 tall

double dist(const QPointF &a, const QPointF &b)
{
    return std::hypot(a.x() - b.x(), a.y() - b.y());
}

} // namespace

class TextWarpTest : public QObject
{
    Q_OBJECT

private slots:
    void namesRoundTrip()
    {
        for (const drift::TextWarpShapeInfo &info : drift::textWarpShapes()) {
            const QString id = QString::fromLatin1(info.id);
            QCOMPARE(drift::textWarpShapeFromString(id), info.shape);
            QCOMPARE(drift::textWarpShapeToString(info.shape), id);
            QVERIFY(!drift::textWarpShapeLabel(info.shape).isEmpty());
        }
        QCOMPARE(drift::textWarpShapeFromString(QStringLiteral("no-such-shape")), TextWarpShape::None);
        QCOMPARE(drift::textWarpShapeFromString(QStringLiteral("ARC")), TextWarpShape::Arc);
    }

    // Amount 0 and "None" leave every point where it was, for every shape.
    void zeroAmountIsIdentity()
    {
        const QPointF p(180.0, 70.0);
        for (const drift::TextWarpShapeInfo &info : drift::textWarpShapes()) {
            QCOMPARE(drift::warpTextPoint(info.shape, 0.0, kBox, p), p);
            QCOMPARE(drift::warpTextPoint(info.shape, 0.2, kBox, p), p); // below the 0.5 threshold
        }
        QCOMPARE(drift::warpTextPoint(TextWarpShape::None, 100.0, kBox, p), p);
    }

    // Every shape moves something at full strength, and stays finite everywhere around the box.
    void everyShapeMovesTheLetters()
    {
        for (const drift::TextWarpShapeInfo &info : drift::textWarpShapes()) {
            if (info.shape == TextWarpShape::None)
                continue;
            double moved = 0.0;
            for (int i = -2; i <= 12; ++i) {
                for (int j = -2; j <= 6; ++j) {
                    const QPointF p(kBox.left() + kBox.width() * i / 10.0, kBox.top() + kBox.height() * j / 4.0);
                    for (double amount : {100.0, -100.0, 37.0}) {
                        const QPointF q = drift::warpTextPoint(info.shape, amount, kBox, p);
                        QVERIFY2(std::isfinite(q.x()) && std::isfinite(q.y()), info.id);
                        moved = qMax(moved, dist(p, q));
                    }
                }
            }
            QVERIFY2(moved > 5.0, info.id);
        }
    }

    // A small change of amount is a small move: keyframing the amount animates smoothly.
    void continuousInTheAmount()
    {
        const QPointF p(420.0, 60.0);
        for (const drift::TextWarpShapeInfo &info : drift::textWarpShapes()) {
            for (double a = -99.0; a < 99.0; a += 3.0) {
                const QPointF q1 = drift::warpTextPoint(info.shape, a, kBox, p);
                const QPointF q2 = drift::warpTextPoint(info.shape, a + 1.0, kBox, p);
                QVERIFY2(dist(q1, q2) < 15.0, info.id);
            }
        }
    }

    // Arc keeps the middle in place, lifts nothing at the centre and drops both ends (a smile
    // turned over: the line arches up); a negative amount drops the middle instead.
    void arcBendsBothWays()
    {
        const QPointF mid = kBox.center();
        const QPointF leftEnd(kBox.left(), kBox.center().y());
        const QPointF rightEnd(kBox.right(), kBox.center().y());
        QVERIFY(dist(drift::warpTextPoint(TextWarpShape::Arc, 80.0, kBox, mid), mid) < 1e-6);
        const QPointF l = drift::warpTextPoint(TextWarpShape::Arc, 80.0, kBox, leftEnd);
        const QPointF r = drift::warpTextPoint(TextWarpShape::Arc, 80.0, kBox, rightEnd);
        QVERIFY(l.y() > mid.y() + 10.0); // ends go down: the text arches upward
        QVERIFY(r.y() > mid.y() + 10.0);
        QVERIFY(std::abs(l.y() - r.y()) < 1e-6); // symmetric
        const QPointF ld = drift::warpTextPoint(TextWarpShape::Arc, -80.0, kBox, leftEnd);
        QVERIFY(ld.y() < mid.y() - 10.0);
        // The middle line keeps its length: the ends are no further apart along the arc than
        // the box is wide, so the chord is shorter.
        QVERIFY(dist(l, r) < kBox.width());
    }

    // Circle at full strength takes the middle line all the way round: both ends meet.
    void circleClosesAtFullStrength()
    {
        const QPointF l = drift::warpTextPoint(TextWarpShape::Circle, 100.0, kBox,
                                               QPointF(kBox.left(), kBox.center().y()));
        const QPointF r = drift::warpTextPoint(TextWarpShape::Circle, 100.0, kBox,
                                               QPointF(kBox.right(), kBox.center().y()));
        QVERIFY(dist(l, r) < 1.0);
    }

    // Arc lower and Arc upper move one edge and keep the other.
    void lowerAndUpperKeepTheOtherEdge()
    {
        const QPointF topMid(kBox.center().x(), kBox.top());
        const QPointF bottomMid(kBox.center().x(), kBox.bottom());
        QVERIFY(dist(drift::warpTextPoint(TextWarpShape::ArcLower, 100.0, kBox, topMid), topMid) < 1e-6);
        QVERIFY(drift::warpTextPoint(TextWarpShape::ArcLower, 100.0, kBox, bottomMid).y() > bottomMid.y() + 10.0);
        QVERIFY(dist(drift::warpTextPoint(TextWarpShape::ArcUpper, 100.0, kBox, bottomMid), bottomMid) < 1e-6);
        QVERIFY(drift::warpTextPoint(TextWarpShape::ArcUpper, 100.0, kBox, topMid).y() < topMid.y() - 10.0);
    }

    // Rise climbs from left to right for a positive amount.
    void riseClimbs()
    {
        const double y = kBox.center().y();
        const QPointF l = drift::warpTextPoint(TextWarpShape::Rise, 100.0, kBox, QPointF(kBox.left(), y));
        const QPointF r = drift::warpTextPoint(TextWarpShape::Rise, 100.0, kBox, QPointF(kBox.right(), y));
        QVERIFY(l.y() > y && r.y() < y);
    }

    // The reach box holds every warped point of the box, and grows with the amount.
    void boundsHoldTheWarpedLetters()
    {
        for (const drift::TextWarpShapeInfo &info : drift::textWarpShapes()) {
            const QRectF reach = drift::textWarpBounds(info.shape, 100.0, kBox);
            QVERIFY(reach.contains(kBox) || info.shape == TextWarpShape::None || reach == kBox
                    || reach.adjusted(-1e-6, -1e-6, 1e-6, 1e-6).contains(kBox));
            for (int i = 0; i <= 20; ++i) {
                for (int j = 0; j <= 4; ++j) {
                    const QPointF p(kBox.left() + kBox.width() * i / 20.0, kBox.top() + kBox.height() * j / 4.0);
                    const QPointF q = drift::warpTextPoint(info.shape, 100.0, kBox, p);
                    QVERIFY2(reach.adjusted(-2.0, -2.0, 2.0, 2.0).contains(q), info.id);
                }
            }
        }
        QCOMPARE(drift::textWarpBounds(TextWarpShape::Arch, 0.0, kBox), kBox);
        QVERIFY(drift::textWarpBounds(TextWarpShape::Arch, 100.0, kBox).height()
                > drift::textWarpBounds(TextWarpShape::Arch, 30.0, kBox).height());
    }
};

QTEST_GUILESS_MAIN(TextWarpTest)
#include "tst_textwarp.moc"
