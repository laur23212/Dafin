// Dafin: .gltf packages (a .gltf with its .bin and textures, or a zip of them as Sketchfab ships
// them) packed into one .glb at import. CPU only: the result is read back through the model loader
// the compositor uses, without a GL context.

#include "core/base/ZipArchive.h"
#include "core/project/sources/GltfPackage.h"
#include "engine/render3d/models/ModelAsset.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>

namespace {

const QString kFixtures = QStringLiteral(DRIFT_TEST_DATA_DIR "/model/gltf");

QByteArray readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool writeFile(const QString &path, const QByteArray &bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
}

// The JSON chunk of a .glb, checking the container on the way.
QJsonObject glbJson(const QByteArray &glb)
{
    if (glb.size() < 20 || qFromLittleEndian<quint32>(glb.constData()) != 0x46546C67
        || qFromLittleEndian<quint32>(glb.constData() + 4) != 2
        || qFromLittleEndian<quint32>(glb.constData() + 8) != quint32(glb.size())
        || qFromLittleEndian<quint32>(glb.constData() + 16) != 0x4E4F534A) {
        return {};
    }
    const quint32 length = qFromLittleEndian<quint32>(glb.constData() + 12);
    if (length % 4 != 0 || 20 + qint64(length) > glb.size())
        return {};
    return QJsonDocument::fromJson(glb.mid(20, int(length))).object();
}

// A zip of `files` (stored), in the order given.
bool writeZip(const QString &path, const QList<QPair<QString, QByteArray>> &files)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    drift::zip::Writer writer(&file);
    for (const auto &entry : files) {
        if (!writer.addData(entry.first, entry.second))
            return false;
    }
    return writer.finish();
}

QByteArray gltfWithBufferUri(const QString &uri, int byteLength = 4)
{
    const QJsonObject root{
        {QStringLiteral("asset"), QJsonObject{{QStringLiteral("version"), QStringLiteral("2.0")}}},
        {QStringLiteral("buffers"),
         QJsonArray{QJsonObject{{QStringLiteral("uri"), uri}, {QStringLiteral("byteLength"), byteLength}}}},
    };
    return QJsonDocument(root).toJson();
}

QByteArray fixtureGltf()
{
    return readAll(kFixtures + QStringLiteral("/textured/scene.gltf"));
}

} // namespace

class GltfPackageTest : public QObject
{
    Q_OBJECT

private slots:
    void recognisesPackages();
    void looseGltfPacksIntoOneGlb();
    void sketchfabZipPacksTheSame();
    void convertIsContentAddressed();
    void urisMayNotLeaveThePackage();
    void missingTextureGetsAStandIn();
    void zipBombIsCut();
    void compressedMeshesKeepTheLoaderMessage();
    void severalModelsInOneArchiveAreRefused();
    void cappedExtractRespectsTheLimit();
};

void GltfPackageTest::recognisesPackages()
{
    using drift::gltf::isGltfPackagePath;
    QVERIFY(isGltfPackagePath(kFixtures + QStringLiteral("/textured/scene.gltf")));
    QVERIFY(isGltfPackagePath(kFixtures + QStringLiteral("/textured-sketchfab.zip")));
    QVERIFY(!isGltfPackagePath(QStringLiteral(DRIFT_TEST_DATA_DIR "/cube.glb")));

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString plain = dir.filePath(QStringLiteral("photos.zip"));
    QVERIFY(writeZip(plain, {{QStringLiteral("a.png"), QByteArray("x")}}));
    QVERIFY(!isGltfPackagePath(plain));
    // A Dafin project in a ZIP opens as a project, whatever media it carries.
    const QString project = dir.filePath(QStringLiteral("project.zip"));
    QVERIFY(writeZip(project, {{QStringLiteral("dafin/project.json"), QByteArray("{}")},
                               {QStringLiteral("scene.gltf"), fixtureGltf()}}));
    QVERIFY(!isGltfPackagePath(project));
    // Too deep to be "the" model of the archive.
    const QString deep = dir.filePath(QStringLiteral("deep.zip"));
    QVERIFY(writeZip(deep, {{QStringLiteral("a/b/scene.gltf"), fixtureGltf()}}));
    QVERIFY(!isGltfPackagePath(deep));
    // One folder down is how many archives wrap a model.
    const QString wrapped = dir.filePath(QStringLiteral("wrapped.zip"));
    QVERIFY(writeZip(wrapped, {{QStringLiteral("car/scene.gltf"), fixtureGltf()}}));
    QVERIFY(isGltfPackagePath(wrapped));
}

void GltfPackageTest::looseGltfPacksIntoOneGlb()
{
    const drift::gltf::PackResult packed = drift::gltf::packGltf(kFixtures + QStringLiteral("/textured/scene.gltf"));
    QVERIFY2(!packed.glb.isEmpty(), qPrintable(packed.error));
    QVERIFY2(packed.warnings.isEmpty(), qPrintable(packed.warnings.join(QStringLiteral("; "))));

    const QJsonObject json = glbJson(packed.glb);
    QVERIFY(!json.isEmpty());
    const QJsonArray buffers = json.value(QStringLiteral("buffers")).toArray();
    QCOMPARE(buffers.size(), 1);
    QVERIFY(!buffers.at(0).toObject().contains(QStringLiteral("uri")));
    const QJsonObject image = json.value(QStringLiteral("images")).toArray().at(0).toObject();
    QVERIFY(!image.contains(QStringLiteral("uri")));
    QCOMPARE(image.value(QStringLiteral("mimeType")).toString(), QStringLiteral("image/png"));
    const QJsonArray views = json.value(QStringLiteral("bufferViews")).toArray();
    QCOMPARE(views.size(), 5); // the four of the mesh plus the texture's
    for (const QJsonValue &view : views) {
        QCOMPARE(view.toObject().value(QStringLiteral("buffer")).toInt(), 0);
        QCOMPARE(qint64(view.toObject().value(QStringLiteral("byteOffset")).toDouble()) % 4, 0);
    }
    // Everything else of the file is kept as it was.
    QCOMPARE(json.value(QStringLiteral("materials")).toArray().at(0).toObject().value(QStringLiteral("name")).toString(),
             QStringLiteral("checker"));

    // The texture's bytes are the file's, at the offset its view gives.
    const QByteArray png = readAll(kFixtures + QStringLiteral("/textured/textures/checker tile.png"));
    const QJsonObject pngView = views.at(image.value(QStringLiteral("bufferView")).toInt()).toObject();
    const quint32 jsonLength = qFromLittleEndian<quint32>(packed.glb.constData() + 12);
    const qint64 binStart = 20 + jsonLength + 8;
    QCOMPARE(packed.glb.mid(int(binStart + qint64(pngView.value(QStringLiteral("byteOffset")).toDouble())),
                            pngView.value(QStringLiteral("byteLength")).toInt()),
             png);

    // And the loader the compositor uses reads it: the quad and its texture.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString glbPath = dir.filePath(QStringLiteral("scene.glb"));
    QVERIFY(writeFile(glbPath, packed.glb));
    QString warning;
    const auto asset = drift::loadModelAsset(glbPath, &warning);
    QVERIFY2(asset, qPrintable(warning));
    QCOMPARE(asset->vertexCount(), 4);
    QCOMPARE(asset->images.size(), 1);
    QCOMPARE(asset->images.first().size(), QSize(4, 4));
    QCOMPARE(asset->materials.size(), 1);
    QCOMPARE(asset->materials.first().baseColorTexture, 0);
}

void GltfPackageTest::sketchfabZipPacksTheSame()
{
    const drift::gltf::PackResult loose = drift::gltf::packGltf(kFixtures + QStringLiteral("/textured/scene.gltf"));
    const drift::gltf::PackResult zipped = drift::gltf::packGltf(kFixtures + QStringLiteral("/textured-sketchfab.zip"));
    QVERIFY2(!zipped.glb.isEmpty(), qPrintable(zipped.error));
    QVERIFY(zipped.warnings.isEmpty());
    // Same .gltf text, same .bin and texture: the same bytes, whether read from a folder or a zip.
    QCOMPARE(zipped.glb, loose.glb);

    // Wrapped in a folder (car/scene.gltf …) works the same.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString wrapped = dir.filePath(QStringLiteral("car.zip"));
    QVERIFY(writeZip(wrapped,
                     {{QStringLiteral("car/scene.gltf"), fixtureGltf()},
                      {QStringLiteral("car/scene.bin"), readAll(kFixtures + QStringLiteral("/textured/scene.bin"))},
                      {QStringLiteral("car/textures/checker tile.png"),
                       readAll(kFixtures + QStringLiteral("/textured/textures/checker tile.png"))}}));
    QCOMPARE(drift::gltf::packGltf(wrapped).glb, loose.glb);
}

void GltfPackageTest::convertIsContentAddressed()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QString error;
    const QString zipPath = kFixtures + QStringLiteral("/textured-sketchfab.zip");
    const QString first = drift::gltf::convertGltfPackage(zipPath, dir.path(), &error);
    QVERIFY2(!first.isEmpty(), qPrintable(error));
    QCOMPARE(QFileInfo(first).fileName(), QStringLiteral("textured-sketchfab.glb"));
    QVERIFY(first.startsWith(dir.path()));
    const QDateTime written = QFileInfo(first).lastModified();
    QTest::qWait(20);
    const QString again = drift::gltf::convertGltfPackage(zipPath, dir.path(), &error);
    QCOMPARE(again, first);
    QCOMPARE(QFileInfo(again).lastModified(), written); // reused, not rewritten
    QVERIFY(drift::loadModelAsset(first) != nullptr);
}

void GltfPackageTest::urisMayNotLeaveThePackage()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QVERIFY(writeFile(dir.filePath(QStringLiteral("outside.bin")), QByteArray(4, '\1')));
    const QStringList refused = {
        QStringLiteral("../outside.bin"),
        QStringLiteral("sub/../../outside.bin"),
        QStringLiteral("%2E%2E/outside.bin"),
        dir.filePath(QStringLiteral("outside.bin")), // absolute
        QStringLiteral("file:///etc/hostname"),
        QStringLiteral("https://example.com/scene.bin"),
        QStringLiteral("C:/Windows/win.ini"),
        QStringLiteral("..\\outside.bin"),
    };
    for (const QString &uri : refused) {
        const QString gltf = dir.filePath(QStringLiteral("model/scene.gltf"));
        QVERIFY(writeFile(gltf, gltfWithBufferUri(uri)));
        const drift::gltf::PackResult loose = drift::gltf::packGltf(gltf);
        QVERIFY2(loose.glb.isEmpty(), qPrintable(uri));
        QVERIFY2(loose.error.contains(QStringLiteral("outside")), qPrintable(uri + QStringLiteral(": ") + loose.error));

        const QString zipPath = dir.filePath(QStringLiteral("evil.zip"));
        QVERIFY(writeZip(zipPath, {{QStringLiteral("scene.gltf"), gltfWithBufferUri(uri)},
                                   {QStringLiteral("scene.bin"), QByteArray(4, '\2')}}));
        const drift::gltf::PackResult zipped = drift::gltf::packGltf(zipPath);
        QVERIFY2(zipped.glb.isEmpty(), qPrintable(uri));
        QVERIFY2(zipped.error.contains(QStringLiteral("outside")), qPrintable(uri + QStringLiteral(": ") + zipped.error));
    }

    // A symbolic link out of the folder is leaving it too.
    // (Windows makes a "link.bin.lnk" shortcut instead, which nothing opens as link.bin: only a link
    // that really sits at that path counts.)
    if (QFile::link(dir.filePath(QStringLiteral("outside.bin")), dir.filePath(QStringLiteral("model/link.bin")))
        && QFileInfo(dir.filePath(QStringLiteral("model/link.bin"))).isSymLink()) {
        QVERIFY(writeFile(dir.filePath(QStringLiteral("model/scene.gltf")), gltfWithBufferUri(QStringLiteral("link.bin"))));
        const drift::gltf::PackResult linked = drift::gltf::packGltf(dir.filePath(QStringLiteral("model/scene.gltf")));
        QVERIFY(linked.glb.isEmpty());
        QVERIFY(linked.error.contains(QStringLiteral("outside")));
    }

    // Inside is fine, also through a folder and back.
    QVERIFY(writeFile(dir.filePath(QStringLiteral("model/data/scene.bin")), QByteArray(4, '\3')));
    QVERIFY(writeFile(dir.filePath(QStringLiteral("model/scene.gltf")),
                      gltfWithBufferUri(QStringLiteral("textures/../data/scene.bin"))));
    const drift::gltf::PackResult inside = drift::gltf::packGltf(dir.filePath(QStringLiteral("model/scene.gltf")));
    QVERIFY2(!inside.glb.isEmpty(), qPrintable(inside.error));

    // A missing buffer is an error (no geometry), not a stand-in.
    QVERIFY(writeFile(dir.filePath(QStringLiteral("model/scene.gltf")), gltfWithBufferUri(QStringLiteral("nope.bin"))));
    const drift::gltf::PackResult missing = drift::gltf::packGltf(dir.filePath(QStringLiteral("model/scene.gltf")));
    QVERIFY(missing.glb.isEmpty());
    QVERIFY(missing.error.contains(QStringLiteral("nope.bin")));
}

void GltfPackageTest::missingTextureGetsAStandIn()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString zipPath = dir.filePath(QStringLiteral("notex.zip"));
    QVERIFY(writeZip(zipPath, {{QStringLiteral("scene.gltf"), fixtureGltf()},
                               {QStringLiteral("scene.bin"), readAll(kFixtures + QStringLiteral("/textured/scene.bin"))}}));
    const drift::gltf::PackResult packed = drift::gltf::packGltf(zipPath);
    QVERIFY2(!packed.glb.isEmpty(), qPrintable(packed.error));
    QCOMPARE(packed.warnings.size(), 1);
    QVERIFY(packed.warnings.first().contains(QStringLiteral("checker tile.png")));

    const QString glbPath = dir.filePath(QStringLiteral("notex.glb"));
    QVERIFY(writeFile(glbPath, packed.glb));
    QString warning;
    const auto asset = drift::loadModelAsset(glbPath, &warning);
    QVERIFY2(asset, qPrintable(warning));
    QCOMPARE(asset->images.size(), 1);
    QCOMPARE(asset->images.first().size(), QSize(1, 1));
}

void GltfPackageTest::zipBombIsCut()
{
    // scene.bin says 142 bytes and inflates to 130 MiB of zeros.
    QElapsedTimer timer;
    timer.start();
    const drift::gltf::PackResult packed = drift::gltf::packGltf(kFixtures + QStringLiteral("/bomb.zip"));
    QVERIFY(packed.glb.isEmpty());
    QVERIFY2(packed.error.contains(QStringLiteral("scene.bin")), qPrintable(packed.error));
    // Stopped at the stated size, not after inflating everything.
    QVERIFY2(timer.elapsed() < 2000, qPrintable(QString::number(timer.elapsed())));
}

void GltfPackageTest::compressedMeshesKeepTheLoaderMessage()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    QJsonObject root = QJsonDocument::fromJson(fixtureGltf()).object();
    root.insert(QStringLiteral("extensionsUsed"), QJsonArray{QStringLiteral("KHR_draco_mesh_compression")});
    root.insert(QStringLiteral("extensionsRequired"), QJsonArray{QStringLiteral("KHR_draco_mesh_compression")});
    const QString zipPath = dir.filePath(QStringLiteral("draco.zip"));
    QVERIFY(writeZip(zipPath, {{QStringLiteral("scene.gltf"), QJsonDocument(root).toJson()},
                               {QStringLiteral("scene.bin"), readAll(kFixtures + QStringLiteral("/textured/scene.bin"))}}));
    const drift::gltf::PackResult packed = drift::gltf::packGltf(zipPath);
    QVERIFY(packed.glb.isEmpty());
    QCOMPARE(packed.error,
             QStringLiteral("compressed mesh (Draco) is not supported — re-export without mesh compression"));
}

void GltfPackageTest::severalModelsInOneArchiveAreRefused()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString zipPath = dir.filePath(QStringLiteral("two.zip"));
    QVERIFY(writeZip(zipPath, {{QStringLiteral("car.gltf"), fixtureGltf()},
                               {QStringLiteral("truck.gltf"), fixtureGltf()}}));
    const drift::gltf::PackResult packed = drift::gltf::packGltf(zipPath);
    QVERIFY(packed.glb.isEmpty());
    QVERIFY2(packed.error.contains(QStringLiteral("several")), qPrintable(packed.error));

    // …unless one of them is scene.gltf, Sketchfab's name for the model.
    const QString withScene = dir.filePath(QStringLiteral("scene.zip"));
    QVERIFY(writeZip(withScene,
                     {{QStringLiteral("preview.gltf"), gltfWithBufferUri(QStringLiteral("nope.bin"))},
                      {QStringLiteral("scene.gltf"), fixtureGltf()},
                      {QStringLiteral("scene.bin"), readAll(kFixtures + QStringLiteral("/textured/scene.bin"))},
                      {QStringLiteral("textures/checker tile.png"),
                       readAll(kFixtures + QStringLiteral("/textured/textures/checker tile.png"))}}));
    const drift::gltf::PackResult picked = drift::gltf::packGltf(withScene);
    QVERIFY2(!picked.glb.isEmpty(), qPrintable(picked.error));
}

void GltfPackageTest::cappedExtractRespectsTheLimit()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString zipPath = dir.filePath(QStringLiteral("cap.zip"));
    QVERIFY(writeZip(zipPath, {{QStringLiteral("a.bin"), QByteArray(1000, 'a')}}));
    QFile file(zipPath);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QList<drift::zip::Entry> entries = drift::zip::readEntries(file, nullptr);
    QCOMPARE(entries.size(), 1);
    QByteArray out;
    QVERIFY(!drift::zip::extractEntry(file, entries.first(), out, 999));
    QVERIFY(out.isEmpty());
    QVERIFY(drift::zip::extractEntry(file, entries.first(), out, 1000));
    QCOMPARE(out, QByteArray(1000, 'a'));
    // The uncapped form is unchanged.
    QVERIFY(drift::zip::extractEntry(file, entries.first(), out));
    QCOMPARE(out.size(), 1000);
}

QTEST_GUILESS_MAIN(GltfPackageTest)
#include "tst_gltfpackage.moc"
