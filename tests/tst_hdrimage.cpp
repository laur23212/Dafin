// Dafin: the native OpenEXR / Radiance reader (engine/decode/probe/HdrImage). The pictures are
// the small files tests/data/hdr/make_fixtures.py writes with the reference OpenEXR library; their
// values are a formula, repeated here, so every compression is checked pixel by pixel.
#include "engine/decode/probe/HdrImage.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>

using drift::HdrFloatImage;

namespace {

constexpr int W = 71;
constexpr int H = 45;

double formula(int x, int y, int c)
{
    switch (c) {
    case 0: return 0.02 + 8.0 * std::pow(double(x) / (W - 1), 2);
    case 1: return 0.5 * y / (H - 1) + 0.25 * std::sin(x * 0.3) + 0.3;
    case 2: return 1.5 * (1 + std::cos(0.2 * (x + y))) / 2;
    default: return double(x + y) / (W + H - 2);
    }
}

QString fixture(const char *name)
{
    return QStringLiteral(DAFIN_SOURCE_DIR "/tests/data/hdr/") + QLatin1String(name);
}

// The value a half-precision file holds for the formula.
float asHalf(double v) { return float(qfloat16(float(v))); }

HdrFloatImage load(const char *name, QString *error = nullptr)
{
    HdrFloatImage image;
    QString e;
    const bool ok = drift::readHdrFloatImage(fixture(name), 0, 0, &image, &e);
    if (error)
        *error = e;
    if (!ok)
        qWarning() << name << e;
    return image;
}

// Largest difference to the formula, as a fraction of max(|value|, 1). With sharedExponent the
// fraction is of the pixel's brightest colour instead (what an RGBE pixel's three colours share).
double worstError(const HdrFloatImage &im, bool half, bool gray = false, bool sharedExponent = false)
{
    double worst = 0;
    for (int y = 0; y < im.height; ++y) {
        for (int x = 0; x < im.width; ++x) {
            for (int c = 0; c < 3; ++c) {
                const double want = half ? asHalf(formula(x, y, gray ? 1 : c)) : float(formula(x, y, gray ? 1 : c));
                const double got = im.rgba[(size_t(y) * im.width + x) * 4 + c];
                double scale = std::max(std::abs(want), 1.0);
                if (sharedExponent)
                    scale = std::max({formula(x, y, 0), formula(x, y, 1), formula(x, y, 2)});
                worst = std::max(worst, std::abs(got - want) / scale);
            }
        }
    }
    return worst;
}

} // namespace

class TstHdrImage : public QObject
{
    Q_OBJECT

private slots:
    void losslessCompressionsMatchTheFormulaExactly_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<bool>("half");
        for (const char *n : {"half_no", "half_rle", "half_zips", "half_zip", "half_piz", "half_pxr24"})
            QTest::newRow(n) << QString::fromLatin1(n) << true;
        for (const char *n : {"float_no", "float_zip", "float_piz"})
            QTest::newRow(n) << QString::fromLatin1(n) << false;
    }
    void losslessCompressionsMatchTheFormulaExactly()
    {
        QFETCH(QString, file);
        QFETCH(bool, half);
        const HdrFloatImage im = load((file + QStringLiteral(".exr")).toLatin1().constData());
        QCOMPARE(im.width, W);
        QCOMPARE(im.height, H);
        QVERIFY(!im.hasAlpha);
        // Half files round the formula to 10 bits; the test's own rounding may differ by one step.
        const double limit = half ? 1e-3 : 1e-6;
        QVERIFY2(worstError(im, half) < limit, qPrintable(QString::number(worstError(im, half))));
    }

    // PXR24 keeps 24 of a float's 32 bits; B44 stores 4x4 cells as a base value plus small steps.
    void lossyCompressionsStayClose()
    {
        QVERIFY(worstError(load("float_pxr24.exr"), false) < 1e-4);
        QVERIFY2(worstError(load("half_b44.exr"), true) < 0.05, "B44");
        QVERIFY2(worstError(load("half_b44a.exr"), true) < 0.05, "B44A");
    }

    void alphaIsReadAndChannelOrderDoesNotMatter()
    {
        const HdrFloatImage im = load("rgba_half_zip.exr");
        QVERIFY(im.hasAlpha);
        QVERIFY(worstError(im, true) < 1e-3);
        const double want = asHalf(formula(40, 20, 3));
        QCOMPARE_NE(im.rgba[(size_t(20) * W + 40) * 4 + 3], 1.0f);
        QVERIFY(std::abs(im.rgba[(size_t(20) * W + 40) * 4 + 3] - want) < 1e-3);
    }

    void aGreyPictureFillsAllThreeColours()
    {
        const HdrFloatImage im = load("gray_half_zip.exr");
        QVERIFY(worstError(im, true, true) < 1e-3);
    }

    // DWAA is lossy, so the picture is close to the formula, not equal to it.
    void dwaCompressedPicturesDecode()
    {
        const HdrFloatImage im = load("half_dwaa.exr");
        QCOMPARE(im.width, W);
        QCOMPARE(im.height, H);
        QVERIFY2(worstError(im, true) < 0.05, qPrintable(QString::number(worstError(im, true))));
        QCOMPARE(drift::hdrImageSize(fixture("half_dwaa.exr")), QSize(W, H));
    }

    void radianceFilesMatchTheFormula_data()
    {
        QTest::addColumn<QString>("file");
        for (const char *n : {"radiance_rle", "radiance_flat", "radiance_flipy"})
            QTest::newRow(n) << QString::fromLatin1(n);
    }
    void radianceFilesMatchTheFormula()
    {
        QFETCH(QString, file);
        const HdrFloatImage im = load((file + QStringLiteral(".hdr")).toLatin1().constData());
        QCOMPARE(im.width, W);
        QCOMPARE(im.height, H);
        // RGBE keeps an 8-bit mantissa shared by the three colours.
        const double err = worstError(im, false, false, true);
        QVERIFY2(err < 0.01, qPrintable(QString::number(err)));
    }

    void aBoundAveragesInsteadOfSkipping()
    {
        HdrFloatImage im;
        QVERIFY(drift::readHdrFloatImage(fixture("half_zip.exr"), 10, 10, &im));
        QVERIFY(im.width <= 10 && im.height <= 10);
        QCOMPARE(im.sourceWidth, W);
        // The mean of the whole picture is the same whatever size it is reduced to.
        double full = 0, reduced = 0;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                full += asHalf(formula(x, y, 0));
        full /= W * H;
        for (int i = 0; i < im.width * im.height; ++i)
            reduced += im.rgba[size_t(i) * 4];
        reduced /= im.width * im.height;
        QVERIFY2(std::abs(full - reduced) / full < 0.03, qPrintable(QString("%1 vs %2").arg(full).arg(reduced)));

        // Never upscaled.
        HdrFloatImage big;
        QVERIFY(drift::readHdrFloatImage(fixture("half_zip.exr"), 4000, 4000, &big));
        QCOMPARE(big.width, W);
    }

    void sizeComesFromTheHeaderAlone()
    {
        QCOMPARE(drift::hdrImageSize(fixture("half_piz.exr")), QSize(W, H));
        QCOMPARE(drift::hdrImageSize(fixture("radiance_rle.hdr")), QSize(W, H));
        QVERIFY(drift::hdrImageSize(fixture("nope.exr")).isEmpty());
    }

    void suffixesAreTheTwoHdrFormats()
    {
        QVERIFY(drift::isHdrStillSuffix(QStringLiteral("a/b/Sky.EXR")));
        QVERIFY(drift::isHdrStillSuffix(QStringLiteral("sky.hdr")));
        QVERIFY(!drift::isHdrStillSuffix(QStringLiteral("sky.png")));
    }

    void damagedFilesFailInsteadOfCrashing()
    {
        QTemporaryDir dir;
        QFile src(fixture("half_piz.exr"));
        QVERIFY(src.open(QIODevice::ReadOnly));
        const QByteArray whole = src.readAll();
        // Cut in the header, in the offset table and in the data.
        for (int cut : {10, 150, 400, int(whole.size() / 2)}) {
            const QString path = dir.filePath(QStringLiteral("cut.exr"));
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(whole.left(cut));
            f.close();
            HdrFloatImage im;
            QString error;
            QVERIFY2(!drift::readHdrFloatImage(path, 0, 0, &im, &error), qPrintable(QString::number(cut)));
            QVERIFY(!error.isEmpty());
        }
        // Flipped bytes in the data must not crash either (the result may be wrong or an error).
        QByteArray noisy = whole;
        for (int i = 300; i < noisy.size(); i += 37)
            noisy[i] = char(noisy[i] ^ 0x5a);
        const QString path = dir.filePath(QStringLiteral("noisy.exr"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(noisy);
        f.close();
        HdrFloatImage im;
        drift::readHdrFloatImage(path, 0, 0, &im);

        QFile junk(dir.filePath(QStringLiteral("junk.hdr")));
        QVERIFY(junk.open(QIODevice::WriteOnly));
        junk.write("this is not a picture");
        junk.close();
        QVERIFY(drift::decodeHdrImage(junk.fileName(), 0, 0).isNull());
    }

    void ordinaryRangePicturesAreOnlyGammaEncoded()
    {
        HdrFloatImage im;
        im.width = 2;
        im.height = 1;
        im.rgba = {0.5f, 0.5f, 0.5f, 1.f, 0.f, 0.f, 0.f, 1.f};
        const QImage img = drift::toneMapHdrImage(im);
        QCOMPARE(img.size(), QSize(2, 1));
        QCOMPARE(qRed(img.pixel(0, 0)), 188); // 0.5 linear is 188 in sRGB
        QCOMPARE(qRed(img.pixel(1, 0)), 0);
    }

    void brightPicturesKeepDetailInTheHighlights()
    {
        HdrFloatImage im;
        im.width = 3;
        im.height = 1;
        im.rgba = {0.18f, 0.18f, 0.18f, 1.f, 20.f, 20.f, 20.f, 1.f, 60.f, 60.f, 60.f, 1.f};
        const QImage img = drift::toneMapHdrImage(im);
        const int mid = qRed(img.pixel(0, 0)), bright = qRed(img.pixel(1, 0)), sun = qRed(img.pixel(2, 0));
        QVERIFY(mid > 20 && mid < 235);
        QVERIFY(bright >= mid);
        QVERIFY(sun >= bright);
        QVERIFY(sun - bright < 40); // not a hard clip at the first highlight
    }

    void aFullPictureComesBackAsAnImage()
    {
        const QImage img = drift::decodeHdrImage(fixture("half_zip.exr"), 0, 0);
        QCOMPARE(img.size(), QSize(W, H));
        QVERIFY(!img.hasAlphaChannel());
        QVERIFY(!drift::decodeHdrImage(fixture("rgba_half_zip.exr"), 0, 0).isNull());
        QVERIFY(drift::decodeHdrImage(fixture("rgba_half_zip.exr"), 0, 0).hasAlphaChannel());
    }
};

QTEST_MAIN(TstHdrImage)
#include "tst_hdrimage.moc"
