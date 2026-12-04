#include <QtTest>

#include "ui/imageproviders/CardPlaybackClock.h"

using namespace drift::cardpreview;

// Dafin: the timing of a library card's hover preview (CardFramePlayer). Pure logic.
class TestCardPlayback : public QObject
{
    Q_OBJECT

private slots:
    void loopRunsAtRealSpeed()
    {
        // A 3 s title at 30 fps starting 0.4 s in: 90 frames, frame 12 first, and after 2.6 s of
        // wall time it is back at the start.
        const Loop loop = makeLoop(3.0, 30.0, 0.4, 360);
        QCOMPARE(loop.frameCount, 90);
        QCOMPARE(firstFrame(loop), 12);
        QCOMPARE(frameAt(loop, 0.0), 12);
        QCOMPARE(frameAt(loop, 1.0), 42);
        QCOMPARE(frameAt(loop, 2.599), 89);
        QCOMPARE(frameAt(loop, 2.6), 0);
        QCOMPARE(frameAt(loop, 5.6), 0);
        QCOMPARE(frameTime(loop, 45), 1.5);
    }

    void frameCountIsBoundedAndNeverZero()
    {
        QCOMPARE(makeLoop(6.0, 60.0, 0.0, 360).frameCount, 360);
        const Loop long_ = makeLoop(20.0, 30.0, 0.0, 360);
        QCOMPARE(long_.frameCount, 360);
        QCOMPARE(long_.frameRate(), 18.0);
        QCOMPARE(makeLoop(0.01, 30.0, 0.0, 360).frameCount, 1);
        QCOMPARE(makeLoop(2.04, 30.0, 0.0, 360).frameCount, 62);
        // Nonsense input still gives a playable loop.
        const Loop bad = makeLoop(-1.0, 0.0, -3.0, 0);
        QVERIFY(bad.duration > 0.0);
        QCOMPARE(bad.frameCount, 1);
        QCOMPARE(frameAt(bad, 123.0), 0);
    }

    void startsAtOnceWhenDrawingKeepsUp()
    {
        const Loop loop = makeLoop(6.0, 30.0, 0.0, 360);
        QVERIFY(!readyToStart(loop, 0, 100.0, 0.1));
        QVERIFY(!readyToStart(loop, 2, 100.0, 0.05));
        QVERIFY(readyToStart(loop, 3, 100.0, 0.05));
        // A loop already drawn (hovered before) starts on the first frame.
        QVERIFY(readyToStart(loop, loop.frameCount, 0.0, 0.0));
    }

    void buffersWhenDrawingIsSlower()
    {
        // Frames come at 25 a second for a 30 fps loop of 180: starting needs about 53 ready.
        const Loop loop = makeLoop(6.0, 30.0, 0.0, 360);
        QVERIFY(!readyToStart(loop, 20, 25.0, 0.8));
        QVERIFY(!readyToStart(loop, 52, 25.0, 0.8));
        QVERIFY(readyToStart(loop, 53, 25.0, 0.8));
        QVERIFY(readyToStart(loop, 60, 25.0, 1.0));
        // Never longer than the cap, as long as something is there to show.
        QVERIFY(readyToStart(loop, 5, 5.0, 1.5));
        QVERIFY(!readyToStart(loop, 0, 5.0, 10.0));
    }

    void bufferedStartNeverRunsDry()
    {
        // Simulated first loop at several draw rates the cap does not cut short: once playback
        // starts, every frame is drawn before it is due.
        for (const double rate : {28.0, 40.0, 100.0, 300.0}) {
            const Loop loop = makeLoop(6.0, 30.0, 0.0, 360);
            const double step = 1.0 / 240.0;
            double started = -1.0;
            int late = 0;
            for (double now = step; now < 20.0; now += step) {
                const int drawn = qMin(loop.frameCount, int(now * rate));
                if (started < 0.0 && readyToStart(loop, drawn, drawn / now, now, 100.0))
                    started = now;
                if (started < 0.0)
                    continue;
                const double elapsed = now - started;
                if (elapsed >= loop.duration)
                    break;
                if (frameAt(loop, elapsed) >= drawn)
                    ++late;
            }
            QVERIFY2(started >= 0.0, qPrintable(QString::number(rate)));
            QCOMPARE(late, 0);
        }
    }
};

QTEST_GUILESS_MAIN(TestCardPlayback)
#include "tst_cardplayback.moc"
