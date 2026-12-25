// Dafin: the Color Warper's maths (core/effects/ColorWarp).

#include "core/effects/ColorWarp.h"

#include <QTest>

#include <cmath>

using namespace drift::colorwarp;

namespace {

struct Rgb
{
    double c[3];
};

Rgb warped(const Spec &spec, Rgb in)
{
    Rgb out;
    Warp(spec).apply(in.c, out.c);
    return out;
}

double difference(const Rgb &a, const Rgb &b)
{
    return std::max({std::abs(a.c[0] - b.c[0]), std::abs(a.c[1] - b.c[1]), std::abs(a.c[2] - b.c[2])});
}

Rgb colour(double hueDegrees, double sat, double bright, Model model = Model::Hsp)
{
    Rgb out;
    fromHsb({hueDegrees / 360.0, sat, bright}, model, out.c);
    return out;
}

double hueOf(const Rgb &c)
{
    return toHsb(c.c, Model::Hsp).hue * 360.0;
}

const Rgb kGrass{{0.36, 0.55, 0.16}};
const Rgb kSky{{0.25, 0.50, 0.85}};
const Rgb kSkin{{0.80, 0.58, 0.47}};
const Rgb kSnow{{0.93, 0.93, 0.93}};

} // namespace

class TestColorWarp : public QObject
{
    Q_OBJECT

private slots:
    void colourRoundTrip()
    {
        for (const Model model : {Model::Hsp, Model::Hsy, Model::Hsv}) {
            for (int r = 0; r <= 8; ++r)
                for (int g = 0; g <= 8; ++g)
                    for (int b = 0; b <= 8; ++b) {
                        const Rgb in{{r / 8.0, g / 8.0, b / 8.0}};
                        Rgb out;
                        fromHsb(toHsb(in.c, model), model, out.c);
                        QVERIFY2(difference(in, out) < 1e-9, qPrintable(QStringLiteral("%1 %2 %3").arg(r).arg(g).arg(b)));
                    }
        }
    }

    void tooBrightGivesUpSaturation()
    {
        const Rgb out = colour(240, 1.0, 0.9);
        QVERIFY(out.c[2] <= 1.0 && out.c[0] > 0.0);
        QVERIFY(std::abs(toHsb(out.c, Model::Hsy).bright - 0.9) < 0.1);
        QVERIFY(difference(colour(10, 0.7, 1.0), Rgb{{1, 1, 1}}) < 1e-9);
    }

    void textRoundTrip()
    {
        QVERIFY(format(Spec{}).isEmpty());
        QVERIFY(isIdentity(QString()));
        QVERIFY(isIdentity(QStringLiteral("nonsense")));
        QVERIFY(isIdentity(QStringLiteral("cw1|hsp|900x-3|zz;1,1;9,9,1,1,1|||")));

        Spec spec;
        spec.model = Model::Hsy;
        spec.web.resize(12, 8);
        spec.web.nodes[size_t(spec.web.index(4, 3))] = {0.125, -0.25, 0.5, false};
        spec.web.nodes[size_t(spec.web.index(1, 2))].pinned = true;
        spec.tone.resize(8, 4);
        spec.tone.axis = 180;
        spec.tone.nodes[size_t(spec.tone.index(7, 2))] = {0.0, -0.1, 0.0, false};
        spec.tone.nodes[size_t(spec.tone.index(4, 4))].pinned = true;
        const QString text = format(spec);
        QCOMPARE(text, QStringLiteral("cw1|hsy|12x8|4,3,0.125,-0.25,0.5|1,2|8x4@180|7,2,0,-0.1|4,4"));
        QCOMPARE(format(parse(text)), text);
        QVERIFY(!isIdentity(text));
        // Pins alone change no colour.
        QVERIFY(isIdentity(QStringLiteral("cw1|hsp|6x6||1,2|6x6@240||")));
    }

    void damagedValuesAreDropped()
    {
        const Spec spec = parse(QStringLiteral("cw1|hsp|6x6|1,1,nan,0,0;2,1,1e9,0,0;3,1,0.1,0,3;99,1,0.1,0,0|||"));
        QVERIFY(!spec.web.nodes[size_t(spec.web.index(1, 1))].moved());
        QVERIFY(!spec.web.nodes[size_t(spec.web.index(2, 1))].moved());
        QCOMPARE(spec.web.nodes[size_t(spec.web.index(3, 1))].lum, 1.0);
    }

    void turningEveryHueIsExact()
    {
        Spec spec;
        const double turn = 40.0 / 360.0 * 6.283185307179586;
        for (int k = 0; k < spec.web.count(); ++k) {
            const Point p = spec.web.home(k);
            spec.web.nodes[size_t(k)].dx = p.x * std::cos(turn) - p.y * std::sin(turn) - p.x;
            spec.web.nodes[size_t(k)].dy = p.x * std::sin(turn) + p.y * std::cos(turn) - p.y;
        }
        for (const double hue : {5.0, 33.0, 95.0, 210.0, 340.0}) {
            const Rgb out = warped(spec, colour(hue, 0.43, 0.5));
            QVERIFY(difference(out, colour(hue + 40.0, 0.43, 0.5)) < 1e-6);
        }
    }

    void moreSaturationIsExactAndGreyStays()
    {
        Spec spec;
        for (int k = 0; k < spec.web.count(); ++k) {
            const Point p = spec.web.home(k);
            spec.web.nodes[size_t(k)].dx = p.x * -0.25;
            spec.web.nodes[size_t(k)].dy = p.y * -0.25;
        }
        QVERIFY(difference(warped(spec, colour(133, 0.6, 0.5)), colour(133, 0.45, 0.5)) < 1e-6);
        QVERIFY(difference(warped(spec, kSnow), kSnow) < 1e-12);
    }

    void aDraggedColourLandsWhereItWasDragged()
    {
        Spec spec;
        spec.web.resize(12, 6);
        // Green (120 degrees, 0.5) to cyan-green (150, 0.5).
        moveColor(&spec, 120, 0.5, 150, 0.5, 0.0, 1);
        const Rgb out = warped(spec, colour(120, 0.5, 0.5));
        QVERIFY(difference(out, colour(150, 0.5, 0.5)) < 1e-6);
        // Halfway to a point that stayed, the colour keeps its saturation: no grey seam.
        const Hsb between = toHsb(warped(spec, colour(105, 0.5, 0.5)).c, Model::Hsp);
        QVERIFY2(between.sat > 0.45, qPrintable(QString::number(between.sat)));
        QVERIFY(between.hue * 360.0 > 106.0 && between.hue * 360.0 < 150.0);
    }

    void autoLockKeepsNeighbours()
    {
        // The video's case: turn the foliage, keep the skin.
        Spec loose;
        loose.web.resize(12, 6);
        Spec locked = loose;
        const Hsb skin = toHsb(kSkin.c, Model::Hsp);
        moveColor(&loose, 90, 0.7, 40, 0.7, 0.0, 0);
        moveColor(&locked, 90, 0.7, 40, 0.7, 0.0, 1);
        QVERIFY2(difference(warped(locked, kSkin), kSkin) < 1e-12, qPrintable(QString::number(skin.hue * 360)));
        QVERIFY(difference(warped(loose, kSkin), kSkin) > 0.002);
        QVERIFY(difference(warped(locked, kGrass), kGrass) > 0.05);
        QVERIFY(difference(warped(locked, kSky), kSky) < 1e-12);
        QVERIFY(difference(warped(loose, kSnow), kSnow) < 1e-12);
        QVERIFY(difference(warped(loose, kSky), kSky) < 1e-12); // too far to be pulled along
    }

    void pinsHoldAndShield()
    {
        Web web;
        web.resize(12, 6);
        const int dragged = web.index(4, 3);
        const int beside = web.index(5, 3);
        const int behind = web.index(6, 3);
        const std::vector<double> loose = dragWeights(web, {dragged}, 0);
        QCOMPARE(loose[size_t(dragged)], 1.0);
        QVERIFY(loose[size_t(beside)] > loose[size_t(behind)]);
        QCOMPARE(loose[0], 0.0);
        web.nodes[size_t(beside)].pinned = true;
        const std::vector<double> pinned = dragWeights(web, {dragged}, 0);
        QCOMPARE(pinned[size_t(beside)], 0.0);
        QVERIFY(pinned[size_t(behind)] < loose[size_t(behind)]);
        // A pinned point that is dragged itself does move.
        QCOMPARE(dragWeights(web, {beside}, 1)[size_t(beside)], 1.0);
        const std::vector<double> two = dragWeights(web, {dragged}, 2);
        QVERIFY(two[size_t(web.index(3, 3))] > 0.0);
        QCOMPARE(two[size_t(behind)], 0.0);
    }

    void deeperSkyLeavesSnowAndGrass()
    {
        Spec spec;
        const Hsb sky = toHsb(kSky.c, Model::Hsp);
        const Point at = tonePointOf(sky, spec.tone.axis);
        const std::vector<double> weights = dragWeights(spec.tone, {nearestNode(spec.tone, at)}, 1);
        spec.tone = dragged(spec.tone, weights, 0.0, -0.15);
        QVERIFY(toHsb(warped(spec, kSky).c, Model::Hsp).bright < sky.bright - 0.04);
        QVERIFY(difference(warped(spec, kSnow), kSnow) < 1e-12);
        QVERIFY(difference(warped(spec, kGrass), kGrass) < 1e-12);
        QVERIFY(std::abs(hueOf(warped(spec, kSky)) - hueOf(kSky)) < 1e-6);
    }

    void brightnessOfOneColour()
    {
        Spec spec;
        spec.web.resize(12, 6);
        moveColor(&spec, 210, 0.7, 210, 0.7, -0.5, 1);
        const Hsb before = toHsb(kSky.c, Model::Hsp);
        const Hsb after = toHsb(warped(spec, kSky).c, Model::Hsp);
        QVERIFY(after.bright < before.bright);
        QVERIFY(std::abs(after.sat - before.sat) < 1e-9);
        QVERIFY(difference(warped(spec, kSkin), kSkin) < 1e-12);
    }

    void aFinerGridKeepsTheEffect()
    {
        Spec coarse;
        moveColor(&coarse, 120, 0.5, 160, 0.6, 0.2, 0);
        Spec fine = coarse;
        fine.web = resampled(coarse.web, 24, 12);
        QCOMPARE(fine.web.count(), 1 + 24 * 12);
        for (const Rgb &c : {kGrass, kSky, kSkin, kSnow})
            QVERIFY(difference(warped(coarse, c), warped(fine, c)) < 0.03);
        aFinerToneGrid();
    }

    void cubeMatchesTheWarp()
    {
        Spec spec;
        spec.web.resize(12, 6);
        moveColor(&spec, 90, 0.7, 140, 0.5, 0.1, 1);
        const QByteArray cube = bakeCube(format(spec));
        QCOMPARE(cube.size(), qsizetype(33 * 33 * 33 * 4 * sizeof(float)));
        const auto *px = reinterpret_cast<const float *>(cube.constData());
        // r 12/32, g 18/32, b 5/32.
        const Rgb want = warped(spec, {{12 / 32.0, 18 / 32.0, 5 / 32.0}});
        const float *at = px + (18 * 33 * 33 + 5 * 33 + 12) * 4;
        for (int c = 0; c < 3; ++c)
            QVERIFY(std::abs(at[c] - want.c[c]) < 2e-3); // the text keeps four decimals
        // Untouched colours are the exact cube entries.
        const float *red = px + (4 * 33 * 33 + 4 * 33 + 30) * 4;
        QCOMPARE(red[0], 30 / 32.f);
        QCOMPARE(red[1], 4 / 32.f);
    }

    // GIMPCraft reads the same text; its test (app/tests/test-color-warper.c) holds these numbers too.
    void sameAsGimpCraft()
    {
        const QString text = QStringLiteral(
            "cw1|hsp|12x6|0,0,0.02,-0.03,0;3,4,-0.1,0.2,0.25;4,4,0.05,0.1,0|2,4|6x6@240|4,3,0,-0.08;5,3,0.05,-0.1|3,3");
        const Spec spec = parse(text);
        QCOMPARE(format(spec), text);
        const Rgb out[4] = {warped(spec, kGrass), warped(spec, kSky), warped(spec, kSkin), warped(spec, kSnow)};
        const Rgb want[4] = {{{0.326980, 0.665946, 0.079593}},
                             {{0.156091, 0.379376, 0.764662}},
                             {{0.800000, 0.580000, 0.470000}},
                             {{0.950203, 0.915943, 0.948096}}};
        for (int i = 0; i < 4; ++i)
            QVERIFY2(difference(out[i], want[i]) < 1e-5,
                     qPrintable(QStringLiteral("%1: %2 %3 %4").arg(i).arg(out[i].c[0], 0, 'f', 6)
                                    .arg(out[i].c[1], 0, 'f', 6).arg(out[i].c[2], 0, 'f', 6)));
    }

private:
    void aFinerToneGrid()
    {
        Tone tone;
        tone.nodes[size_t(tone.index(5, 3))].dy = -0.2;
        const Tone finer = resampled(tone, 12, 12);
        QCOMPARE(finer.nodes[size_t(finer.index(10, 6))].dy, -0.2);
        QCOMPARE(finer.nodes[size_t(finer.index(6, 6))].dy, 0.0);
    }
};

QTEST_APPLESS_MAIN(TestColorWarp)
#include "tst_colorwarp.moc"
