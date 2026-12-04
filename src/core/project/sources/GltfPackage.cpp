#include "core/project/sources/GltfPackage.h"

#include "core/base/ZipArchive.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

#include <functional>
#include <memory>
#include <optional>

namespace drift::gltf {
namespace {

constexpr quint32 kGlbMagic = 0x46546C67; // "glTF"
constexpr quint32 kGlbVersion = 2;
constexpr quint32 kChunkJson = 0x4E4F534A; // "JSON"
constexpr quint32 kChunkBin = 0x004E4942;  // "BIN\0"

// Stands in for a texture the package names but does not hold: one white pixel, so the material
// keeps its base colour and the image index every texture points at stays valid.
const QByteArray &placeholderPng()
{
    static const QByteArray png(
        "\x89\x50\x4e\x47\x0d\x0a\x1a\x0a\x00\x00\x00\x0d\x49\x48\x44\x52\x00\x00\x00\x01\x00\x00"
        "\x00\x01\x08\x06\x00\x00\x00\x1f\x15\xc4\x89\x00\x00\x00\x0d\x49\x44\x41\x54\x78\xda\x63"
        "\xf8\xff\xff\xff\x7f\x00\x09\xfb\x03\xfd\xf5\xd8\xf1\x9a\x00\x00\x00\x00\x49\x45\x4e\x44"
        "\xae\x42\x60\x82",
        70);
    return png;
}

void appendU32(QByteArray &out, quint32 v)
{
    for (int shift = 0; shift < 32; shift += 8)
        out.append(char((v >> shift) & 0xff));
}

void padTo4(QByteArray &bytes, char fill)
{
    while (bytes.size() % 4 != 0)
        bytes.append(fill);
}

bool isMacMetadata(const QString &entryPath)
{
    return entryPath.startsWith(QLatin1String("__MACOSX/")) || QFileInfo(entryPath).fileName().startsWith(QLatin1String("._"));
}

bool isGltfName(const QString &name)
{
    return name.endsWith(QLatin1String(".gltf"), Qt::CaseInsensitive);
}

// Depth of an archive path: 0 at the root, 1 one folder down.
int entryDepth(const QString &entryPath)
{
    return int(entryPath.count(QLatin1Char('/')));
}

// The archive's .gltf: scene.gltf at the shallowest level when there is one (Sketchfab), else the
// only .gltf at the shallowest level. Deeper than one folder is not looked at, so a project zip's
// media folder or a model collection is not mistaken for one model.
std::optional<zip::Entry> pickGltfEntry(const QList<zip::Entry> &entries, QString *error)
{
    QList<zip::Entry> candidates;
    for (const zip::Entry &entry : entries) {
        if (entry.isDir || isMacMetadata(entry.path) || !isGltfName(entry.path) || entryDepth(entry.path) > 1)
            continue;
        candidates.append(entry);
    }
    if (candidates.isEmpty()) {
        if (error)
            *error = QStringLiteral("the archive holds no .gltf file");
        return std::nullopt;
    }
    int shallowest = 2;
    for (const zip::Entry &entry : candidates)
        shallowest = qMin(shallowest, entryDepth(entry.path));
    QList<zip::Entry> top;
    for (const zip::Entry &entry : candidates) {
        if (entryDepth(entry.path) == shallowest)
            top.append(entry);
    }
    if (top.size() == 1)
        return top.first();
    for (const zip::Entry &entry : top) {
        if (QFileInfo(entry.path).fileName().compare(QLatin1String("scene.gltf"), Qt::CaseInsensitive) == 0)
            return entry;
    }
    if (error) {
        QStringList names;
        for (const zip::Entry &entry : top)
            names.append(entry.path);
        *error = QStringLiteral("the archive holds several glTF models (%1); unpack it and import one")
                     .arg(names.join(QStringLiteral(", ")));
    }
    return std::nullopt;
}

bool isDafinProjectArchive(const QList<zip::Entry> &entries)
{
    for (const zip::Entry &entry : entries) {
        if (entry.path == QLatin1String("dafin/project.json"))
            return true;
    }
    return false;
}

// What a URI in the .gltf points at, relative to the .gltf's folder. Empty with `error` when it
// would leave the package: a scheme (http:, file:, C:), an absolute path or ".." past the top.
QString packageRelativePath(const QString &uri, QString *error)
{
    QString path = QUrl::fromPercentEncoding(uri.toUtf8());
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]*:"));
    if (path.isEmpty() || path.startsWith(QLatin1Char('/')) || scheme.match(path).hasMatch()) {
        *error = QStringLiteral("refused “%1”: it points outside the model's folder").arg(uri);
        return {};
    }
    const QString cleaned = QDir::cleanPath(path);
    if (cleaned == QLatin1String("..") || cleaned.startsWith(QLatin1String("../"))
        || cleaned == QLatin1String(".")) {
        *error = QStringLiteral("refused “%1”: it points outside the model's folder").arg(uri);
        return {};
    }
    return cleaned;
}

// Reads a file of the package by its package-relative path. `missing` is set when the path was
// allowed but nothing is there (so a texture can be patched over); other failures are fatal.
using Reader = std::function<bool(const QString &relative, QByteArray *out, bool *missing, QString *error)>;

Reader looseFileReader(const QString &gltfPath)
{
    const QString baseDir = QFileInfo(gltfPath).absolutePath();
    const QString baseCanonical = QFileInfo(baseDir).canonicalFilePath();
    return [baseDir, baseCanonical](const QString &relative, QByteArray *out, bool *missing, QString *error) {
        const QString joined = QDir::cleanPath(QDir(baseDir).filePath(relative));
        const QFileInfo info(joined);
        if (!info.exists()) {
            *missing = true;
            *error = QStringLiteral("“%1” is missing next to the .gltf").arg(relative);
            return false;
        }
        // A symbolic link out of the folder counts as leaving it.
        const QString canonical = info.canonicalFilePath();
        if (baseCanonical.isEmpty() || !canonical.startsWith(baseCanonical + QLatin1Char('/'))) {
            *error = QStringLiteral("refused “%1”: it points outside the model's folder").arg(relative);
            return false;
        }
        if (!info.isFile()) {
            *missing = true;
            *error = QStringLiteral("“%1” is not a file").arg(relative);
            return false;
        }
        if (info.size() > kMaxPackageBytes) {
            *error = QStringLiteral("“%1” is larger than %2 MB").arg(relative).arg(kMaxPackageBytes >> 20);
            return false;
        }
        QFile file(joined);
        if (!file.open(QIODevice::ReadOnly)) {
            *error = QStringLiteral("cannot read “%1”").arg(relative);
            return false;
        }
        *out = file.readAll();
        return true;
    };
}

Reader archiveReader(const std::shared_ptr<QFile> &archive, const QList<zip::Entry> &entries,
                     const QString &gltfDir)
{
    QHash<QString, zip::Entry> exact;
    QHash<QString, zip::Entry> folded;
    for (const zip::Entry &entry : entries) {
        if (entry.isDir)
            continue;
        exact.insert(entry.path, entry);
        folded.insert(entry.path.toLower(), entry);
    }
    return [archive, exact, folded, gltfDir](const QString &relative, QByteArray *out, bool *missing,
                                             QString *error) {
        const QString inArchive = QDir::cleanPath(gltfDir.isEmpty() ? relative : gltfDir + QLatin1Char('/') + relative);
        if (inArchive == QLatin1String("..") || inArchive.startsWith(QLatin1String("../"))
            || inArchive.startsWith(QLatin1Char('/'))) {
            *error = QStringLiteral("refused “%1”: it points outside the archive").arg(relative);
            return false;
        }
        auto it = exact.constFind(inArchive);
        // Archives made on Windows sometimes disagree with the .gltf on letter case.
        if (it == exact.cend()) {
            it = folded.constFind(inArchive.toLower());
            if (it == folded.cend()) {
                *missing = true;
                *error = QStringLiteral("“%1” is not in the archive").arg(inArchive);
                return false;
            }
        }
        if (qint64(it->uncompressedSize) > kMaxPackageBytes) {
            *error = QStringLiteral("“%1” is larger than %2 MB").arg(inArchive).arg(kMaxPackageBytes >> 20);
            return false;
        }
        if (!zip::extractEntry(*archive, *it, *out, kMaxPackageBytes)) {
            *error = QStringLiteral("cannot unpack “%1” (damaged, or larger than %2 MB)")
                         .arg(inArchive)
                         .arg(kMaxPackageBytes >> 20);
            return false;
        }
        return true;
    };
}

bool decodeDataUri(const QString &uri, QByteArray *out, QString *mime)
{
    const int comma = uri.indexOf(QLatin1Char(','));
    if (comma < 0)
        return false;
    const QString header = uri.mid(5, comma - 5); // after "data:"
    const QByteArray payload = uri.mid(comma + 1).toLatin1();
    const int semicolon = header.indexOf(QLatin1Char(';'));
    *mime = semicolon < 0 ? header : header.left(semicolon);
    *out = header.contains(QLatin1String(";base64")) ? QByteArray::fromBase64(payload)
                                                      : QByteArray::fromPercentEncoding(payload);
    return true;
}

QString imageMimeType(const QString &relative, const QByteArray &bytes)
{
    if (bytes.startsWith("\x89PNG"))
        return QStringLiteral("image/png");
    if (bytes.startsWith("\xff\xd8\xff"))
        return QStringLiteral("image/jpeg");
    if (bytes.size() >= 12 && bytes.startsWith("RIFF") && bytes.mid(8, 4) == "WEBP")
        return QStringLiteral("image/webp");
    if (bytes.startsWith("\xabKTX 20\xbb"))
        return QStringLiteral("image/ktx2");
    const QString suffix = QFileInfo(relative).suffix().toLower();
    if (suffix == QLatin1String("png"))
        return QStringLiteral("image/png");
    if (suffix == QLatin1String("jpg") || suffix == QLatin1String("jpeg"))
        return QStringLiteral("image/jpeg");
    if (suffix == QLatin1String("webp"))
        return QStringLiteral("image/webp");
    if (suffix == QLatin1String("ktx2"))
        return QStringLiteral("image/ktx2");
    return {};
}

PackResult fail(const QString &message)
{
    PackResult result;
    result.error = message;
    return result;
}

PackResult packJson(const QByteArray &jsonBytes, const Reader &read)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return fail(QStringLiteral("the .gltf is not valid JSON (%1)").arg(parseError.errorString()));
    QJsonObject root = doc.object();

    const QString version = root.value(QStringLiteral("asset")).toObject().value(QStringLiteral("version")).toString();
    if (!version.startsWith(QLatin1String("2.")))
        return fail(QStringLiteral("only glTF 2.0 is supported (this file says “%1”)").arg(version));

    // The loader refuses these; say so now, in its words, rather than write a .glb that cannot load.
    for (const QJsonValue &required : root.value(QStringLiteral("extensionsRequired")).toArray()) {
        const QString name = required.toString();
        if (name == QLatin1String("KHR_draco_mesh_compression") || name == QLatin1String("EXT_meshopt_compression"))
            return fail(QStringLiteral("compressed mesh (Draco) is not supported — re-export without mesh compression"));
    }

    PackResult result;
    QByteArray bin;
    auto fits = [&](qint64 more) { return qint64(bin.size()) + more + 3 <= kMaxPackageBytes; };

    // Buffers, in order, each starting on a 4-byte boundary so every accessor keeps its alignment.
    QJsonArray buffers = root.value(QStringLiteral("buffers")).toArray();
    QList<qint64> bufferBase;
    for (int i = 0; i < buffers.size(); ++i) {
        const QJsonObject buffer = buffers.at(i).toObject();
        const qint64 byteLength = qint64(buffer.value(QStringLiteral("byteLength")).toDouble(-1));
        const QString uri = buffer.value(QStringLiteral("uri")).toString();
        if (byteLength < 0)
            return fail(QStringLiteral("buffer %1 has no byteLength").arg(i));
        if (uri.isEmpty())
            return fail(QStringLiteral("buffer %1 has no data (no uri)").arg(i));
        if (!fits(byteLength))
            return fail(QStringLiteral("the model is larger than %1 MB").arg(kMaxPackageBytes >> 20));
        QByteArray bytes;
        if (uri.startsWith(QLatin1String("data:"))) {
            QString mime;
            if (!decodeDataUri(uri, &bytes, &mime))
                return fail(QStringLiteral("buffer %1 has a malformed data URI").arg(i));
        } else {
            QString error;
            const QString relative = packageRelativePath(uri, &error);
            if (relative.isEmpty())
                return fail(error);
            bool missing = false;
            if (!read(relative, &bytes, &missing, &error))
                return fail(error);
        }
        if (qint64(bytes.size()) < byteLength)
            return fail(QStringLiteral("buffer %1 (%2) is shorter than the .gltf says").arg(i).arg(uri.left(80)));
        padTo4(bin, '\0');
        bufferBase.append(bin.size());
        bin.append(bytes.constData(), qsizetype(byteLength));
    }

    QJsonArray views = root.value(QStringLiteral("bufferViews")).toArray();
    for (int i = 0; i < views.size(); ++i) {
        QJsonObject view = views.at(i).toObject();
        const int buffer = view.value(QStringLiteral("buffer")).toInt(-1);
        if (buffer < 0 || buffer >= bufferBase.size())
            return fail(QStringLiteral("buffer view %1 names a buffer that does not exist").arg(i));
        const qint64 offset = qint64(view.value(QStringLiteral("byteOffset")).toDouble(0));
        view.insert(QStringLiteral("buffer"), 0);
        view.insert(QStringLiteral("byteOffset"), double(bufferBase.at(buffer) + offset));
        views.replace(i, view);
    }

    // External and data-URI images become buffer views of the one buffer.
    QJsonArray images = root.value(QStringLiteral("images")).toArray();
    for (int i = 0; i < images.size(); ++i) {
        QJsonObject image = images.at(i).toObject();
        const QString uri = image.value(QStringLiteral("uri")).toString();
        if (uri.isEmpty())
            continue; // already a buffer view
        QByteArray bytes;
        QString mime;
        QString label = uri;
        if (uri.startsWith(QLatin1String("data:"))) {
            label = QStringLiteral("image %1").arg(i);
            if (!decodeDataUri(uri, &bytes, &mime) || bytes.isEmpty()) {
                result.warnings.append(QStringLiteral("image %1 has a malformed data URI; a white texture stands in").arg(i));
                bytes = placeholderPng();
                mime = QStringLiteral("image/png");
            }
        } else {
            QString error;
            const QString relative = packageRelativePath(uri, &error);
            if (relative.isEmpty())
                return fail(error);
            label = relative;
            bool missing = false;
            if (!read(relative, &bytes, &missing, &error)) {
                if (!missing)
                    return fail(error);
                result.warnings.append(error + QStringLiteral("; a white texture stands in"));
                bytes = placeholderPng();
            }
        }
        if (mime.isEmpty() || !mime.startsWith(QLatin1String("image/")))
            mime = imageMimeType(label, bytes);
        if (mime.isEmpty()) {
            result.warnings.append(QStringLiteral("“%1” is not an image format glTF knows; a white texture stands in").arg(label));
            bytes = placeholderPng();
            mime = QStringLiteral("image/png");
        }
        if (!fits(bytes.size()))
            return fail(QStringLiteral("the model is larger than %1 MB").arg(kMaxPackageBytes >> 20));
        padTo4(bin, '\0');
        QJsonObject view;
        view.insert(QStringLiteral("buffer"), 0);
        view.insert(QStringLiteral("byteOffset"), double(bin.size()));
        view.insert(QStringLiteral("byteLength"), double(bytes.size()));
        bin.append(bytes);
        views.append(view);
        image.remove(QStringLiteral("uri"));
        image.insert(QStringLiteral("bufferView"), views.size() - 1);
        image.insert(QStringLiteral("mimeType"), mime);
        images.replace(i, image);
    }

    if (!bin.isEmpty() || !buffers.isEmpty()) {
        QJsonObject only;
        only.insert(QStringLiteral("byteLength"), double(bin.size()));
        root.insert(QStringLiteral("buffers"), QJsonArray{only});
    }
    if (!views.isEmpty())
        root.insert(QStringLiteral("bufferViews"), views);
    if (!images.isEmpty())
        root.insert(QStringLiteral("images"), images);

    QByteArray json = QJsonDocument(root).toJson(QJsonDocument::Compact);
    padTo4(json, ' ');
    padTo4(bin, '\0');
    const qint64 total = 12 + 8 + qint64(json.size()) + (bin.isEmpty() ? 0 : 8 + qint64(bin.size()));
    if (total > kMaxPackageBytes)
        return fail(QStringLiteral("the model is larger than %1 MB").arg(kMaxPackageBytes >> 20));

    QByteArray glb;
    glb.reserve(qsizetype(total));
    appendU32(glb, kGlbMagic);
    appendU32(glb, kGlbVersion);
    appendU32(glb, quint32(total));
    appendU32(glb, quint32(json.size()));
    appendU32(glb, kChunkJson);
    glb.append(json);
    if (!bin.isEmpty()) {
        appendU32(glb, quint32(bin.size()));
        appendU32(glb, kChunkBin);
        glb.append(bin);
    }
    result.glb = glb;
    return result;
}

// A file name the converted copy can carry on every platform.
QString safeBaseName(const QString &name)
{
    static const QString reserved = QStringLiteral("/\\:*?\"<>|");
    QString out;
    for (const QChar ch : name)
        out.append(ch.unicode() < 0x20 || reserved.contains(ch) ? QLatin1Char('_') : ch);
    out = out.trimmed();
    while (out.endsWith(QLatin1Char('.')))
        out.chop(1);
    if (out.size() > 80)
        out.truncate(80);
    return out.isEmpty() ? QStringLiteral("model") : out;
}

} // namespace

bool isGltfPackagePath(const QString &path)
{
    const QFileInfo info(path);
    const QString suffix = info.suffix().toLower();
    if (suffix == QLatin1String("gltf"))
        return true;
    if (suffix != QLatin1String("zip") || !info.isFile())
        return false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || !zip::looksLikeZip(file.peek(4)))
        return false;
    const QList<zip::Entry> entries = zip::readEntries(file, nullptr);
    if (entries.isEmpty() || entries.size() > kMaxArchiveEntries || isDafinProjectArchive(entries))
        return false;
    for (const zip::Entry &entry : entries) {
        if (!entry.isDir && !isMacMetadata(entry.path) && isGltfName(entry.path) && entryDepth(entry.path) <= 1)
            return true;
    }
    return false;
}

PackResult packGltf(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isFile())
        return fail(QStringLiteral("file not found"));

    if (info.suffix().compare(QLatin1String("gltf"), Qt::CaseInsensitive) == 0) {
        if (info.size() > kMaxJsonBytes)
            return fail(QStringLiteral("the .gltf is larger than %1 MB").arg(kMaxJsonBytes >> 20));
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            return fail(QStringLiteral("cannot read the .gltf"));
        return packJson(file.readAll(), looseFileReader(info.absoluteFilePath()));
    }

    auto archive = std::make_shared<QFile>(path);
    if (!archive->open(QIODevice::ReadOnly) || !zip::looksLikeZip(archive->peek(4)))
        return fail(QStringLiteral("not a zip archive"));
    QString zipError;
    const QList<zip::Entry> entries = zip::readEntries(*archive, &zipError);
    if (entries.isEmpty())
        return fail(zipError.isEmpty() ? QStringLiteral("the archive is empty") : zipError);
    if (entries.size() > kMaxArchiveEntries)
        return fail(QStringLiteral("the archive holds more than %1 files").arg(kMaxArchiveEntries));
    QString pickError;
    const std::optional<zip::Entry> gltf = pickGltfEntry(entries, &pickError);
    if (!gltf)
        return fail(pickError);
    if (qint64(gltf->uncompressedSize) > kMaxJsonBytes)
        return fail(QStringLiteral("the .gltf is larger than %1 MB").arg(kMaxJsonBytes >> 20));
    QByteArray json;
    if (!zip::extractEntry(*archive, *gltf, json, kMaxJsonBytes))
        return fail(QStringLiteral("cannot unpack “%1”").arg(gltf->path));
    const QString gltfDir = gltf->path.contains(QLatin1Char('/'))
                                ? gltf->path.left(gltf->path.lastIndexOf(QLatin1Char('/')))
                                : QString();
    return packJson(json, archiveReader(archive, entries, gltfDir));
}

QString convertGltfPackage(const QString &path, const QString &destRoot, QString *error, QStringList *warnings)
{
    const PackResult packed = packGltf(path);
    if (warnings)
        *warnings = packed.warnings;
    if (packed.glb.isEmpty()) {
        if (error)
            *error = packed.error;
        return {};
    }
    const QString hash = QString::fromLatin1(
        QCryptographicHash::hash(packed.glb, QCryptographicHash::Sha256).toHex().left(24));
    const QString folder = QDir(destRoot).filePath(hash);
    if (!QDir().mkpath(folder)) {
        if (error)
            *error = QStringLiteral("cannot create ") + folder;
        return {};
    }
    const QString target =
        QDir(folder).filePath(safeBaseName(QFileInfo(path).completeBaseName()) + QStringLiteral(".glb"));
    const QFileInfo existing(target);
    if (existing.isFile() && existing.size() == packed.glb.size())
        return target;
    QSaveFile out(target);
    if (!out.open(QIODevice::WriteOnly) || out.write(packed.glb) != packed.glb.size() || !out.commit()) {
        if (error)
            *error = QStringLiteral("cannot write ") + target;
        return {};
    }
    return target;
}

QString convertedModelRoot()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("models"));
}

} // namespace drift::gltf
