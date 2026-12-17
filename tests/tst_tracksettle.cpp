// Dafin: titles, stickers and pictures stay next to the video instead of rows above it, and what
// covers what on screen never changes (TrackSettle.h).

#include "core/edit/TrackSettle.h"
#include "core/project/Project.h"

#include <QtTest>

using namespace drift;

namespace {

Clip clip(const QString &id, ClipType type, double from, double to)
{
    Clip c;
    c.id = id;
    c.type = type;
    c.timelineStart = secondsToUs(from);
    c.timelineDuration = secondsToUs(to) - secondsToUs(from);
    c.srcOut = c.timelineDuration;
    return c;
}

Track row(const QString &id, TrackType type, const QList<Clip> &clips)
{
    Track t;
    t.id = id;
    t.type = type;
    t.clips = clips;
    return t;
}

Project projectOf(const QList<Track> &tracks)
{
    Project p;
    p.tracks() = tracks;
    return p;
}

int rowOf(const Project &p, const QString &clipId)
{
    for (int i = 0; i < p.tracks().size(); ++i) {
        for (const Clip &c : p.tracks().at(i).clips) {
            if (c.id == clipId)
                return i;
        }
    }
    return -1;
}

// The clips on screen at `seconds`, front to back.
QStringList stackAt(const Project &p, double seconds)
{
    QStringList ids;
    for (const Track &t : p.tracks()) {
        for (const Clip &c : t.clips) {
            if (c.containsTime(secondsToUs(seconds)))
                ids.append(c.id);
        }
    }
    return ids;
}

int widestGap(const Project &p)
{
    int widest = 0;
    for (int i = 0; i < p.tracks().size(); ++i) {
        if (p.tracks().at(i).type == TrackType::Audio)
            continue;
        for (const Clip &c : p.tracks().at(i).clips) {
            for (int j = i + 1; j < p.tracks().size(); ++j) {
                bool hit = false;
                for (const Clip &o : p.tracks().at(j).clips)
                    hit = hit || (o.timelineStart < c.timelineEnd() && c.timelineStart < o.timelineEnd());
                if (hit && p.tracks().at(j).type != TrackType::Audio) {
                    widest = qMax(widest, j - i - 1);
                    break;
                }
            }
        }
    }
    return widest;
}

// The reported project: 12 picture rows, none of them empty, titles up to 9 rows over the video.
Project reported()
{
    const auto T = ClipType::Text;
    const auto V = ClipType::Vector;
    const auto I = ClipType::Image;
    return projectOf({
        row("t0", TrackType::Text, {clip("on", T, 1.47, 2.74)}),
        row("t1", TrackType::Text, {clip("if", T, 0, 1), clip("isnot", T, 1, 2.74)}),
        row("g2", TrackType::Shape, {clip("battery", V, 5.35, 9.63)}),
        row("t3", TrackType::Text, {clip("volup", T, 13, 19.24)}),
        row("v4", TrackType::Video, {clip("img1", I, 40.95, 45.95)}),
        row("v5", TrackType::Video, {clip("img2", I, 40.95, 45.95)}),
        row("t6", TrackType::Text, {clip("connect", T, 2.94, 6.7), clip("min30", T, 6.7, 9.63),
                                    clip("disconnect", T, 10.87, 12.4), clip("power", T, 12.4, 19.24),
                                    clip("voldown", T, 25.54, 28.44), clip("hold", T, 28.44, 30.54)}),
        row("v7", TrackType::Video, {clip("img3", I, 40.95, 45.95), clip("images", I, 35.95, 40.95)}),
        row("t8", TrackType::Text, {clip("volup2", T, 24.69, 28.44)}),
        row("g9", TrackType::Shape, {clip("shadow", V, 70.8, 71.74)}),
        row("t10", TrackType::Text, {clip("problem", T, 32.45, 37.45), clip("borrow", T, 52.88, 57.88),
                                     clip("settings", T, 70.43, 70.8), clip("batterytext", T, 70.8, 71.74),
                                     clip("scroll", T, 71.74, 75.43), clip("people", T, 76.87, 87.83)}),
        row("main", TrackType::Video, {clip("film", ClipType::Video, 0, 89.63)}),
        row("a", TrackType::Audio, {clip("voice", ClipType::Audio, 0, 89.63)}),
    });
}

} // namespace

class TestTrackSettle : public QObject
{
    Q_OBJECT

private slots:
    void theReportedProjectComesTogether_data()
    {
        QTest::addColumn<int>("allowed");
        QTest::newRow("after every edit") << 1;
        QTest::newRow("menu") << 0;
    }
    void theReportedProjectComesTogether()
    {
        QFETCH(int, allowed);
        const Project before = reported();
        Project after = before;
        QCOMPARE(widestGap(before), 9);
        QVERIFY(settleFloatingClips(after, allowed) > 0);

        QVERIFY2(widestGap(after) <= allowed, qPrintable(QString::number(widestGap(after))));
        for (double at = 0; at < 90; at += 0.05)
            QCOMPARE(stackAt(after, at), stackAt(before, at));
        QCOMPARE(after.tracks().at(after.tracks().size() - 2).id, QStringLiteral("main"));
        QCOMPARE(after.tracks().at(after.tracks().size() - 2).clips.size(), 1);
        QStringList rows;
        for (const Track &t : after.tracks()) {
            QStringList ids;
            for (const Clip &c : t.clips)
                ids.append(c.id);
            rows.append(trackTypeToString(t.type) + ": " + ids.join(' '));
            QVERIFY(!t.clips.isEmpty());
        }
        qInfo().noquote() << before.tracks().size() << "rows ->" << after.tracks().size() << '\n'
                          << rows.join("\n ");
        if (allowed == 0)
            QCOMPARE(after.tracks().size(), 5);
        // Settled: another pass has nothing to do.
        QCOMPARE(settleFloatingClips(after, allowed), 0);
    }

    void oneEmptyRowMayStay()
    {
        const QList<Track> rows{
            row("a", TrackType::Text, {clip("title", ClipType::Text, 5, 6)}),
            row("b", TrackType::Text, {clip("other", ClipType::Text, 1, 2)}),
            row("m", TrackType::Video, {clip("film", ClipType::Video, 0, 10)}),
        };
        Project p = projectOf(rows);
        QCOMPARE(settleFloatingClips(p, 1), 0);
        QCOMPARE(p.tracks(), rows);
        QCOMPARE(settleFloatingClips(p, 0), 1);
        QCOMPARE(p.tracks().size(), 2);
    }

    void aVideoWidensARowAndATitleDoesNot()
    {
        Project p = projectOf({
            row("a", TrackType::Video, {clip("pip", ClipType::Video, 5, 6)}),
            row("b", TrackType::Text, {clip("other", ClipType::Text, 1, 2)}),
            row("m", TrackType::Video, {clip("film", ClipType::Video, 0, 10)}),
        });
        QCOMPARE(settleFloatingClips(p, 0), 1);
        QCOMPARE(p.tracks().at(0).id, QStringLiteral("b"));
        QCOMPARE(p.tracks().at(0).type, TrackType::Video);

        Project q = projectOf({
            row("a", TrackType::Text, {clip("title", ClipType::Text, 5, 6)}),
            row("b", TrackType::Video, {clip("pip", ClipType::Video, 1, 2)}),
            row("m", TrackType::Video, {clip("film", ClipType::Video, 0, 10)}),
        });
        QCOMPARE(settleFloatingClips(q, 0), 1);
        QCOMPARE(q.tracks().at(0).type, TrackType::Video);
        QCOMPARE(q.tracks().at(0).clips.size(), 2);

        // A graphic row can hold a picture, but masks need a video row.
        Project r = projectOf({
            row("a", TrackType::Video, {clip("photo", ClipType::Image, 5, 6)}),
            row("b", TrackType::Shape, {clip("star", ClipType::Vector, 1, 2)}),
            row("m", TrackType::Video, {clip("film", ClipType::Video, 0, 10)}),
        });
        QCOMPARE(settleFloatingClips(r, 0), 1);
        QCOMPARE(r.tracks().at(0).type, TrackType::Video);
    }

    // Nothing drops into a hole of the main video: it would become part of the film.
    void aHoleInTheMainVideoStaysAHole()
    {
        Project p = projectOf({
            row("a", TrackType::Text, {clip("title", ClipType::Text, 5, 6)}),
            row("b", TrackType::Text, {clip("other", ClipType::Text, 1, 2)}),
            row("m", TrackType::Video, {clip("f1", ClipType::Video, 0, 4), clip("f2", ClipType::Video, 8, 10)}),
        });
        QCOMPARE(settleFloatingClips(p, 0), 1);
        QCOMPARE(rowOf(p, "title"), 0);
        QCOMPARE(p.tracks().at(1).clips.size(), 2);
    }

    void rowsSetUpByHandAreLeftAlone_data()
    {
        QTest::addColumn<int>("which");
        QTest::addColumn<QString>("how");
        for (const char *how : {"locked", "hidden", "named"}) {
            QTest::addRow("leaving a %s row", how) << 0 << QString::fromLatin1(how);
            QTest::addRow("entering a %s row", how) << 1 << QString::fromLatin1(how);
        }
    }
    void rowsSetUpByHandAreLeftAlone()
    {
        QFETCH(int, which);
        QFETCH(QString, how);
        Project p = projectOf({
            row("a", TrackType::Text, {clip("title", ClipType::Text, 5, 6)}),
            row("b", TrackType::Text, {clip("other", ClipType::Text, 1, 2)}),
            row("m", TrackType::Video, {clip("film", ClipType::Video, 0, 10)}),
        });
        Track &t = p.tracks()[which];
        t.locked = how == "locked";
        t.hidden = how == "hidden";
        if (how == "named")
            t.name = "Lower thirds";
        QCOMPARE(settleFloatingClips(p, 0), 0);
        QCOMPARE(p.tracks().size(), 3);
    }

    // Two titles joined by a transition go down together, with the transition.
    void aTransitionKeepsItsTwoClips()
    {
        Project p = projectOf({
            row("a", TrackType::Text, {clip("one", ClipType::Text, 3, 5), clip("two", ClipType::Text, 5, 7)}),
            row("b", TrackType::Text, {clip("x", ClipType::Text, 0, 1)}),
            row("c", TrackType::Text, {clip("z", ClipType::Text, 0, 1), clip("y", ClipType::Text, 5.5, 6)}),
            row("m", TrackType::Video, {clip("film", ClipType::Video, 0, 10)}),
        });
        Transition joined;
        joined.id = "join";
        joined.fromClipId = "one";
        joined.toClipId = "two";
        p.tracks()[0].transitions = {joined};
        // "one" alone could reach row c; with "two" over "y" both stop at b.
        QCOMPARE(settleFloatingClips(p, 0), 2);
        QCOMPARE(p.tracks().at(rowOf(p, "one")).id, QStringLiteral("b"));
        QCOMPARE(rowOf(p, "one"), rowOf(p, "two"));
        QCOMPARE(p.tracks().at(rowOf(p, "one")).transitions.size(), 1);
        QCOMPARE(stackAt(p, 5.7), (QStringList{"two", "y", "film"}));
    }

    // A clip never crosses an effect layer that is on during its time.
    void anEffectLayerHoldsTheClipsAboveIt()
    {
        Track fx = row("fx", TrackType::Adjustment, {clip("blur", ClipType::Adjustment, 5, 6)});
        Project p = projectOf({
            row("a", TrackType::Text, {clip("title", ClipType::Text, 5, 6)}),
            fx,
            row("b", TrackType::Text, {clip("other", ClipType::Text, 1, 2)}),
            row("m", TrackType::Video, {clip("film", ClipType::Video, 0, 10)}),
        });
        QCOMPARE(settleFloatingClips(p, 0), 0);
        QCOMPARE(stackAt(p, 5.5), (QStringList{"title", "blur", "film"}));
    }

    // A mask pinned to a clip goes with it; a loose effect on a row holds what it acts on.
    void lanes()
    {
        for (const bool pinned : {true, false}) {
            Track lane = row("lane", TrackType::Adjustment, {clip("fx", ClipType::Adjustment, 5, 6)});
            lane.adjustmentScope = AdjustmentScope::ParentTrack;
            lane.parentTrackId = "a";
            lane.clips[0].linkedClipId = pinned ? QStringLiteral("title") : QString();
            Project p = projectOf({
                lane,
                row("a", TrackType::Text, {clip("title", ClipType::Text, 5, 6)}),
                row("b", TrackType::Text, {clip("other", ClipType::Text, 1, 2)}),
                row("m", TrackType::Video, {clip("film", ClipType::Video, 0, 10)}),
            });
            QCOMPARE(settleFloatingClips(p, 0), pinned ? 1 : 0);
            const int title = rowOf(p, "title");
            const int fx = rowOf(p, "fx");
            QVERIFY(fx >= 0);
            QCOMPARE(p.tracks().at(fx).parentTrackId, p.tracks().at(title).id);
            QCOMPARE(p.tracks().at(title).id, pinned ? QStringLiteral("b") : QStringLiteral("a"));
        }
    }
};

QTEST_MAIN(TestTrackSettle)
#include "tst_tracksettle.moc"
