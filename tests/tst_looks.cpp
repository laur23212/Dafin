// Dafin: reliability of looks: out-of-range .cube files, a look replaced on disk, and the
// thumbnail frame's ownership (stale, failed and cancelled renders, project change, closing).
// No GPU: the thumbnail service gets a launcher whose futures the test finishes by hand.

#include "app/color/LookThumbnailService.h"
#include "core/project/Project.h"
#include "engine/color/CubeLut.h"
#include "engine/packages/looks/LookCatalog.h"
#include "ui/imageproviders/color/ColorImageProvider.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPromise>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QtConcurrent>

#include <atomic>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {

QByteArray solidCube(int r, int g, int b)
{
    const QByteArray row = QByteArray::number(r) + ' ' + QByteArray::number(g) + ' ' + QByteArray::number(b) + '\n';
    return "LUT_3D_SIZE 2\n" + row.repeated(8);
}

bool put(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data) == data.size();
}

QImage solid(const QColor &color)
{
    QImage image(8, 8, QImage::Format_ARGB32);
    image.fill(color);
    return image;
}

QColor shown(const QString &id)
{
    ColorImageProvider provider;
    QSize size;
    return provider.requestImage(id, &size, {}).pixelColor(0, 0);
}

// Renders the test finishes itself, in the order the service started them.
struct FakeRenders
{
    std::vector<std::shared_ptr<QPromise<QImage>>> started;

    LookThumbnailService::Launcher launcher()
    {
        return [this](std::shared_ptr<const drift::Project>, qint64) {
            auto promise = std::make_shared<QPromise<QImage>>();
            promise->start();
            started.push_back(promise);
            return promise->future();
        };
    }
    void finish(size_t i, const QImage &image)
    {
        started.at(i)->addResult(image);
        started.at(i)->finish();
    }
};

bool waitForRenders(const FakeRenders &renders, size_t count)
{
    return QTest::qWaitFor([&] { return renders.started.size() >= count; }, 3000);
}

} // namespace

class LooksTest : public QObject
{
    Q_OBJECT

private slots:
    void cleanup();
    void rejectsNumbersAFloatCannotHold_data();
    void rejectsNumbersAFloatCannotHold();
    void acceptsLargeButRepresentableNumbers();
    void extremeLatticeStaysFinite();
    void reloadReadsAReplacedFileWithTheSameTimestamp();
    void invalidLookRecoversAfterReload();
    void reloadsDuringReadsNeverLeaveTheOldLook();
    void thumbnailFollowsAReplacedLook();
    void publishesOnTheOwnersThreadAndCoalesces();
    void sameTargetShowsProgress();
    void dropsRenderOfAnotherTarget();
    void dropsRenderOfAReplacedProject();
    void dropsRenderFinishingWhileHidden();
    void failedRendersDoNotStall_data();
    void failedRendersDoNotStall();
    void throwingSnapshotDoesNotStall();
    void retireWaitsOnlyForItsOwnRender();
    void lutCacheKeepsTheMostRecentLooks();
};

void LooksTest::cleanup()
{
    drift::reloadLookCatalog({});
    unpublishColorImage(QStringLiteral("look/none"));
}

void LooksTest::rejectsNumbersAFloatCannotHold_data()
{
    QTest::addColumn<QByteArray>("text");
    const QByteArray rows = solidCube(0, 0, 0).mid(QByteArray("LUT_3D_SIZE 2\n").size());
    const auto withDomain = [&](const char *lo, const char *hi) {
        return QByteArray("LUT_3D_SIZE 2\nDOMAIN_MIN ") + lo + ' ' + lo + ' ' + lo + "\nDOMAIN_MAX " + hi + ' ' + hi
            + ' ' + hi + '\n' + rows;
    };
    QTest::newRow("domain collapses as float") << withDomain("1", "1.000000000001");
    QTest::newRow("domain bound overflows") << withDomain("0", "1e39");
    QTest::newRow("domain width overflows") << withDomain("-3e38", "3e38");
    QTest::newRow("lattice value overflows") << QByteArray("LUT_3D_SIZE 2\n1e39 0 0\n" + rows.mid(6));
    QTest::newRow("1D value overflows") << QByteArray("LUT_1D_SIZE 2\n0 0 0\n1 -1e39 1\n");
}

void LooksTest::rejectsNumbersAFloatCannotHold()
{
    QFETCH(QByteArray, text);
    drift::CubeLut lut;
    QString error;
    QVERIFY(!drift::parseCube(text, &lut, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!lut.isValid());
}

void LooksTest::acceptsLargeButRepresentableNumbers()
{
    drift::CubeLut lut;
    QString error;
    // Extended range output and a wide domain are legitimate and stay as written.
    QVERIFY2(drift::parseCube("LUT_3D_SIZE 2\nDOMAIN_MIN -8 -8 -8\nDOMAIN_MAX 64 64 64\n"
                                  + QByteArray("-0.5 4 1000\n").repeated(8),
                              &lut, &error),
             qPrintable(error));
    QCOMPARE(lut.rgb.at(0), -0.5f);
    QCOMPARE(lut.rgb.at(2), 1000.0f);
    QCOMPARE(lut.domainMax[0], 64.0f);
}

void LooksTest::extremeLatticeStaysFinite()
{
    drift::CubeLut lut;
    QString error;
    const QByteArray max = "3.4028234e38";
    QVERIFY2(drift::parseCube("LUT_3D_SIZE 2\n" + QByteArray(max + ' ' + max + " -" + max + '\n').repeated(8), &lut,
                              &error),
             qPrintable(error));
    const drift::CubeLut resampled = drift::resampledLut(lut, 33);
    for (float v : resampled.rgb)
        QVERIFY(std::isfinite(v));
}

void LooksTest::reloadReadsAReplacedFileWithTheSameTimestamp()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("swap/look.cube"));
    QVERIFY(put(path, solidCube(1, 0, 0)));
    const QDateTime stamp = QFileInfo(path).lastModified();
    drift::reloadLookCatalog({dir.path()});
    const auto red = drift::resampledLutForId(QStringLiteral("swap"));
    QVERIFY(red);
    QCOMPARE(red->rgb.at(0), 1.0f);

    QVERIFY(put(path, solidCube(0, 1, 0)));
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(stamp, QFileDevice::FileModificationTime));
    }
    QCOMPARE(QFileInfo(path).lastModified(), stamp);
    drift::reloadLookCatalog({dir.path()});
    const auto green = drift::resampledLutForId(QStringLiteral("swap"));
    QVERIFY(green);
    QCOMPARE(green->rgb.at(0), 0.0f);
    QCOMPARE(green->rgb.at(1), 1.0f);
    const auto baked = drift::bakedLutForId(QStringLiteral("swap"));
    QVERIFY(baked);
    QCOMPARE(uchar(baked->at(1)), uchar(255));
}

void LooksTest::invalidLookRecoversAfterReload()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("broken/look.cube"));
    QVERIFY(put(path, "LUT_3D_SIZE 2\n0 0 0\n"));
    drift::reloadLookCatalog({dir.path()});
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("cannot use look 'broken'")));
    QVERIFY(!drift::resampledLutForId(QStringLiteral("broken")));
    QVERIFY(put(path, solidCube(0, 0, 1)));
    drift::reloadLookCatalog({dir.path()});
    QVERIFY(drift::resampledLutForId(QStringLiteral("broken")));
}

void LooksTest::reloadsDuringReadsNeverLeaveTheOldLook()
{
    QTemporaryDir dir;
    const QString red = dir.filePath(QStringLiteral("red.cube"));
    const QString green = dir.filePath(QStringLiteral("green.cube"));
    QVERIFY(put(red, solidCube(1, 0, 0)));
    QVERIFY(put(green, solidCube(0, 1, 0)));

    // A read held inside the resolver, with the old answer, while the catalog changes under it.
    QSemaphore inside;
    QSemaphore release;
    std::atomic<bool> replaced{false};
    std::atomic<bool> held{false};
    drift::setLutResolver([&](const QString &) {
        const QString answer = replaced.load() ? green : red;
        if (!held.exchange(true)) {
            inside.release();
            release.acquire();
        }
        return answer;
    });
    drift::invalidateLutLookups();
    std::shared_ptr<const drift::CubeLut> late;
    std::thread reader([&] { late = drift::resampledLutForId(QStringLiteral("race")); });
    inside.acquire();
    replaced = true;
    drift::invalidateLutLookups();
    release.release();
    reader.join();
    const auto next = drift::resampledLutForId(QStringLiteral("race"));
    drift::setLutResolver(&drift::lookCubePathForId);

    QVERIFY(late);
    QCOMPARE(late->rgb.at(1), 1.0f); // it noticed and read again
    QVERIFY(next);
    QCOMPARE(next->rgb.at(1), 1.0f); // and the old answer was never cached
}

void LooksTest::thumbnailFollowsAReplacedLook()
{
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("card/look.cube"));
    QVERIFY(put(path, solidCube(1, 0, 0)));
    drift::reloadLookCatalog({dir.path()});
    publishColorImage(QStringLiteral("look/none"), solid(Qt::gray));
    QCOMPARE(shown(QStringLiteral("look/card?s=1")), QColor(Qt::red));

    // Same id, same base frame.
    QVERIFY(put(path, solidCube(0, 0, 1)));
    drift::reloadLookCatalog({dir.path()});
    QCOMPARE(shown(QStringLiteral("look/card?s=2")), QColor(Qt::blue));

    // Removed: the ungraded frame, not the last graded one.
    QVERIFY(QFile::remove(path));
    drift::reloadLookCatalog({dir.path()});
    QCOMPARE(shown(QStringLiteral("look/card?s=3")), QColor(Qt::gray));

    unpublishColorImage(QStringLiteral("look/none"));
    QCOMPARE(shown(QStringLiteral("look/card?s=4")).alpha(), 0);
}

void LooksTest::publishesOnTheOwnersThreadAndCoalesces()
{
    FakeRenders renders;
    LookThumbnailService service([] { return drift::Project(); }, nullptr, renders.launcher());
    QSignalSpy changed(&service, &LookThumbnailService::baseChanged);
    service.request(0, QStringLiteral("a"), {}, -1);
    QTest::qWait(400);
    QCOMPARE(renders.started.size(), size_t(0)); // inactive: ignored

    service.setActive(true);
    for (int i = 0; i < 5; ++i)
        service.request(i, QStringLiteral("a"), {}, -1);
    QVERIFY(waitForRenders(renders, 1));
    renders.finish(0, solid(Qt::green));
    QVERIFY(publishedColorImage(QStringLiteral("look/none")).isNull()); // not from the worker
    QTRY_COMPARE(changed.count(), 1);
    QCOMPARE(publishedColorImage(QStringLiteral("look/none")).pixelColor(0, 0), QColor(Qt::green));
    QTest::qWait(400);
    QCOMPARE(renders.started.size(), size_t(1));
}

void LooksTest::sameTargetShowsProgress()
{
    FakeRenders renders;
    LookThumbnailService service([] { return drift::Project(); }, nullptr, renders.launcher());
    QSignalSpy changed(&service, &LookThumbnailService::baseChanged);
    service.setActive(true);
    service.request(0, QStringLiteral("a"), {}, -1);
    QVERIFY(waitForRenders(renders, 1));
    service.request(1, QStringLiteral("a"), {}, -1);
    QTest::qWait(400); // the newer request is now queued behind the render
    renders.finish(0, solid(Qt::red));
    QTRY_COMPARE(changed.count(), 1);
    QVERIFY(waitForRenders(renders, 2));
    renders.finish(1, solid(Qt::green));
    QTRY_COMPARE(changed.count(), 2);
    QCOMPARE(publishedColorImage(QStringLiteral("look/none")).pixelColor(0, 0), QColor(Qt::green));
}

void LooksTest::dropsRenderOfAnotherTarget()
{
    FakeRenders renders;
    LookThumbnailService service([] { return drift::Project(); }, nullptr, renders.launcher());
    QSignalSpy changed(&service, &LookThumbnailService::baseChanged);
    service.setActive(true);
    service.request(0, QStringLiteral("a"), {}, -1);
    QVERIFY(waitForRenders(renders, 1));
    service.request(0, QStringLiteral("b"), {}, -1);
    renders.finish(0, solid(Qt::red));
    QVERIFY(waitForRenders(renders, 2));
    QCOMPARE(changed.count(), 0);
    QVERIFY(publishedColorImage(QStringLiteral("look/none")).isNull());
    renders.finish(1, solid(Qt::green));
    QTRY_COMPARE(changed.count(), 1);
}

void LooksTest::dropsRenderOfAReplacedProject()
{
    FakeRenders renders;
    LookThumbnailService service([] { return drift::Project(); }, nullptr, renders.launcher());
    QSignalSpy changed(&service, &LookThumbnailService::baseChanged);
    service.setActive(true);
    service.request(0, QStringLiteral("a"), {}, -1);
    QVERIFY(waitForRenders(renders, 1));
    renders.finish(0, solid(Qt::red));
    QTRY_COMPARE(changed.count(), 1);

    service.request(1, QStringLiteral("a"), {}, -1);
    QVERIFY(waitForRenders(renders, 2));
    service.reset();
    QCOMPARE(changed.count(), 2); // the old project's frame is withdrawn
    QVERIFY(publishedColorImage(QStringLiteral("look/none")).isNull());
    // The next project reuses the clip id.
    service.request(0, QStringLiteral("a"), {}, -1);
    QTest::qWait(400);
    renders.finish(1, solid(Qt::red));
    QVERIFY(waitForRenders(renders, 3));
    QCOMPARE(changed.count(), 2);
    QVERIFY(publishedColorImage(QStringLiteral("look/none")).isNull());
    renders.finish(2, solid(Qt::green));
    QTRY_COMPARE(changed.count(), 3);
    QCOMPARE(publishedColorImage(QStringLiteral("look/none")).pixelColor(0, 0), QColor(Qt::green));
}

void LooksTest::dropsRenderFinishingWhileHidden()
{
    FakeRenders renders;
    LookThumbnailService service([] { return drift::Project(); }, nullptr, renders.launcher());
    QSignalSpy changed(&service, &LookThumbnailService::baseChanged);
    service.setActive(true);
    service.request(0, QStringLiteral("a"), {}, -1);
    QVERIFY(waitForRenders(renders, 1));
    service.setActive(false);
    renders.finish(0, solid(Qt::red));
    QTest::qWait(50);
    QCOMPARE(changed.count(), 0);
    service.setActive(true);
    service.request(0, QStringLiteral("a"), {}, -1);
    QVERIFY(waitForRenders(renders, 2));
    renders.finish(1, solid(Qt::green));
    QTRY_COMPARE(changed.count(), 1);
}

void LooksTest::failedRendersDoNotStall_data()
{
    QTest::addColumn<int>("failure");
    QTest::newRow("no frame") << 0;
    QTest::newRow("exception") << 1;
    QTest::newRow("cancelled") << 2;
    QTest::newRow("finished without a result") << 3;
}

void LooksTest::failedRendersDoNotStall()
{
    QFETCH(int, failure);
    FakeRenders renders;
    LookThumbnailService service([] { return drift::Project(); }, nullptr, renders.launcher());
    QSignalSpy changed(&service, &LookThumbnailService::baseChanged);
    service.setActive(true);
    service.request(0, QStringLiteral("a"), {}, -1);
    QVERIFY(waitForRenders(renders, 1));
    renders.finish(0, solid(Qt::red));
    QTRY_COMPARE(changed.count(), 1);

    const auto fail = [&](size_t i) {
        QPromise<QImage> &promise = *renders.started.at(i);
        if (failure == 0)
            promise.addResult(QImage());
        else if (failure == 1)
            promise.setException(std::make_exception_ptr(std::runtime_error("boom")));
        else if (failure == 2)
            promise.future().cancel();
        promise.finish();
    };

    // Same target: the frame on show stays.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("thumbnails not updated")));
    service.request(1, QStringLiteral("a"), {}, -1);
    QVERIFY(waitForRenders(renders, 2));
    fail(1);
    QTest::qWait(50);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(publishedColorImage(QStringLiteral("look/none")).pixelColor(0, 0), QColor(Qt::red));

    // Another target: that frame would pass for the new one, so it goes.
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("thumbnails not updated")));
    service.request(0, QStringLiteral("b"), {}, -1);
    QVERIFY(waitForRenders(renders, 3));
    fail(2);
    QTRY_COMPARE(changed.count(), 2);
    QVERIFY(publishedColorImage(QStringLiteral("look/none")).isNull());

    service.request(0, QStringLiteral("b"), {}, -1);
    QVERIFY(waitForRenders(renders, 4));
    renders.finish(3, solid(Qt::green));
    QTRY_COMPARE(changed.count(), 3);
}

void LooksTest::throwingSnapshotDoesNotStall()
{
    FakeRenders renders;
    bool throwNow = true;
    LookThumbnailService service(
        [&] {
            if (throwNow)
                throw std::runtime_error("no memory");
            return drift::Project();
        },
        nullptr, renders.launcher());
    service.setActive(true);
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("thumbnails not updated")));
    service.request(0, QStringLiteral("a"), {}, -1);
    QTest::qWait(450);
    QCOMPARE(renders.started.size(), size_t(0));
    throwNow = false;
    service.request(0, QStringLiteral("a"), {}, -1);
    QVERIFY(waitForRenders(renders, 1));
    renders.finish(0, solid(Qt::green));
    QTRY_VERIFY(!publishedColorImage(QStringLiteral("look/none")).isNull());
}

void LooksTest::retireWaitsOnlyForItsOwnRender()
{
    QThreadPool::globalInstance()->setMaxThreadCount(4);
    std::atomic<bool> releaseOther{false};
    QFuture<void> other = QtConcurrent::run([&] {
        while (!releaseOther.load())
            QThread::msleep(5);
    });
    std::atomic<bool> started{false};
    std::atomic<bool> finished{false};
    int launches = 0;
    auto service = std::make_unique<LookThumbnailService>(
        [] { return drift::Project(); }, nullptr,
        [&](std::shared_ptr<const drift::Project>, qint64) {
            ++launches;
            return QtConcurrent::run([&] {
                started = true;
                QThread::msleep(300);
                finished = true;
                return solid(Qt::red);
            });
        });
    QSignalSpy changed(service.get(), &LookThumbnailService::baseChanged);
    service->setActive(true);
    service->request(0, QStringLiteral("a"), {}, -1);
    QTRY_VERIFY(started.load());

    service->retire();
    QVERIFY(finished.load());
    QVERIFY(!other.isFinished());
    // Closed for good.
    service->setActive(true);
    service->request(0, QStringLiteral("a"), {}, -1);
    QTest::qWait(450);
    QCOMPARE(launches, 1);
    QCOMPARE(changed.count(), 0);
    QVERIFY(publishedColorImage(QStringLiteral("look/none")).isNull());
    service.reset();
    releaseOther = true;
    other.waitForFinished();
}

// Dafin: scrolling a big look pack kept every parsed look (~0.57 MB each) for the session. The
// cache now keeps the 64 most recently used.
void LooksTest::lutCacheKeepsTheMostRecentLooks()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    constexpr int kLooks = 80;
    for (int i = 0; i < kLooks; ++i)
        QVERIFY(put(dir.filePath(QStringLiteral("look%1.cube").arg(i)), solidCube(i % 2, 0, 1)));
    drift::setLutResolver([&dir](const QString &id) { return dir.filePath(id + QStringLiteral(".cube")); });
    drift::invalidateLutLookups();

    for (int i = 0; i < kLooks; ++i)
        QVERIFY(drift::resampledLutForId(QStringLiteral("look%1").arg(i)));
    QCOMPARE(drift::cachedLutCount(), 64);
    QVERIFY(drift::resampledLutForId(QStringLiteral("look%1").arg(kLooks - 1)));

    drift::setLutResolver(&drift::lookCubePathForId);
    drift::invalidateLutLookups();
    QCOMPARE(drift::cachedLutCount(), 0);
}

QTEST_MAIN(LooksTest)
#include "tst_looks.moc"
