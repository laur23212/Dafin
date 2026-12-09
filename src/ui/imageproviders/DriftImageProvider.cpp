#include "ui/imageproviders/DriftImageProvider.h"

#include "core/base/CacheRoot.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QSaveFile>
#include <QUrl>
#include <QUrlQuery>

namespace {

// Dafin: a picture bigger than this is worth keeping a small copy of (see thumbCachePath). Smaller
// files decode faster than the cache can be looked up.
constexpr qint64 kThumbMinSourceBytes = 48 * 1024;

// Where the small copy of `info` at `size` lives: <cache>/sticker-thumbs/<2 hex>/<sha1>.png. The
// key holds the path, the file's size and modified time, and the size asked for, so an edited file
// or another card size never finds a stale copy. Empty when there is no cache folder.
QString thumbCachePath(const QFileInfo &info, const QSize &size)
{
    const QString root = drift::cacheRoot();
    if (root.isEmpty())
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.addData(info.absoluteFilePath().toUtf8());
    hash.addData(QByteArrayLiteral("|"));
    hash.addData(QByteArray::number(info.size()));
    hash.addData(QByteArrayLiteral("|"));
    hash.addData(QByteArray::number(info.lastModified().toMSecsSinceEpoch()));
    hash.addData(QByteArrayLiteral("|"));
    hash.addData(QByteArray::number(size.width()));
    hash.addData(QByteArrayLiteral("x"));
    hash.addData(QByteArray::number(size.height()));
    const QString key = QString::fromLatin1(hash.result().toHex());
    return root + QStringLiteral("/sticker-thumbs/") + key.left(2) + QLatin1Char('/') + key
           + QStringLiteral(".png");
}

} // namespace

DriftImageProvider::DriftImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage DriftImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    // Optional "?frame=<i>&count=<n>" selects one frame of a filmstrip so each tile can
    // request a distinct sub-image (a shared source URL would collapse to a single cached
    // frame). The path itself is percent-encoded, so a literal '?' only ever starts the query.
    int frame = -1;
    int frameCount = 0;
    // Dafin: "?thumb=1" asks for the picture as a small cached copy (see thumbCachePath).
    bool wantThumb = false;
    QString encodedPath = id;
    const int queryStart = id.indexOf(QLatin1Char('?'));
    if (queryStart >= 0) {
        encodedPath = id.left(queryStart);
        const QUrlQuery query(id.mid(queryStart + 1));
        frame = query.queryItemValue(QStringLiteral("frame")).toInt();
        frameCount = query.queryItemValue(QStringLiteral("count")).toInt();
        wantThumb = query.queryItemValue(QStringLiteral("thumb")) == QLatin1String("1");
    }

    const QString path = QUrl::fromPercentEncoding(encodedPath.toUtf8());
    if (path.isEmpty()) {
        if (size)
            *size = QSize();
        return {};
    }

    const bool isResource = path.startsWith(QStringLiteral("qrc:")) || path.startsWith(QStringLiteral(":/"));
    // Dafin: never a picture. QImageReader would sniff such a file against every image format
    // it has, and TGA carries no signature: a video can pass for one and be "decoded" into a
    // garbage image as large as the reader allows (a sticker grid asked for one per card).
    static const QStringList kNotPictures = {
        QStringLiteral("mp4"),  QStringLiteral("mov"),  QStringLiteral("m4v"),  QStringLiteral("mkv"),
        QStringLiteral("webm"), QStringLiteral("avi"),  QStringLiteral("mxf"),  QStringLiteral("mts"),
        QStringLiteral("m2ts"), QStringLiteral("ts"),   QStringLiteral("wmv"),  QStringLiteral("flv"),
        QStringLiteral("mpg"),  QStringLiteral("mpeg"), QStringLiteral("mp3"),  QStringLiteral("wav"),
        QStringLiteral("aac"),  QStringLiteral("flac"), QStringLiteral("ogg"),  QStringLiteral("m4a"),
        QStringLiteral("json"), QStringLiteral("lottie")};
    if (!isResource && kNotPictures.contains(QFileInfo(path).suffix().toLower())) {
        if (size)
            *size = QSize();
        return {};
    }
    if (!isResource && !QFileInfo::exists(path)) {
        if (size)
            *size = QSize();
        return {};
    }

    // Dafin: the Stickers grid shows hundreds of linked pictures, often far bigger than a card.
    // Decoding them whole at every visit held the one image-reading thread for seconds, and
    // every other picture in the app (clip thumbnails, filmstrips) waited behind them. A big
    // picture is decoded once, and its card-sized copy kept as a small PNG; the next visit reads
    // that instead.
    const bool cacheable = wantThumb && !isResource && frameCount <= 0
                           && requestedSize.width() > 0 && requestedSize.height() > 0;
    QString thumbPath;
    if (cacheable) {
        const QFileInfo info(path);
        if (info.size() >= kThumbMinSourceBytes) {
            thumbPath = thumbCachePath(info, requestedSize);
            if (!thumbPath.isEmpty()) {
                QImage cached(thumbPath);
                if (!cached.isNull()) {
                    cached = cached.convertToFormat(QImage::Format_ARGB32_Premultiplied);
                    if (size)
                        *size = cached.size();
                    return cached;
                }
            }
        }
    }

    // Decode through QImageReader so a smaller requested size is decoded small (JPEG scales in
    // the decoder), rather than decoding the full file and scaling the result.
    QImageReader reader(path);
    QSize sourceSize = reader.size();

    // Crop out the requested filmstrip frame before any rescale, so the returned image is a
    // single frame at its native resolution.
    if (frameCount > 0 && frame >= 0 && sourceSize.width() >= frameCount) {
        const int frameW = sourceSize.width() / frameCount;
        const int x = qMin(frame, frameCount - 1) * frameW;
        reader.setClipRect(QRect(x, 0, frameW, sourceSize.height()));
        sourceSize = QSize(frameW, sourceSize.height());
    }

    // Same result as scaling with KeepAspectRatioByExpanding, but only ever downscales. A request
    // with one side 0 fits the other side and keeps the aspect ratio.
    if (sourceSize.isValid() && requestedSize.isValid()
        && (requestedSize.width() > 0 || requestedSize.height() > 0)) {
        QSize target = requestedSize;
        if (target.width() <= 0)
            target.setWidth(qMax(1, qRound(double(sourceSize.width()) * target.height() / sourceSize.height())));
        else if (target.height() <= 0)
            target.setHeight(qMax(1, qRound(double(sourceSize.height()) * target.width() / sourceSize.width())));
        const QSize scaled = sourceSize.scaled(target, Qt::KeepAspectRatioByExpanding);
        if (scaled.width() < sourceSize.width() && scaled.height() < sourceSize.height())
            reader.setScaledSize(scaled);
    }

    QImage image = reader.read();
    if (image.isNull()) {
        if (size)
            *size = QSize();
        return {};
    }

    // A format that can't report its size up front was read whole; crop and scale it here.
    if (!sourceSize.isValid()) {
        if (frameCount > 0 && frame >= 0 && image.width() >= frameCount) {
            const int frameW = image.width() / frameCount;
            image = image.copy(QRect(qMin(frame, frameCount - 1) * frameW, 0, frameW, image.height()));
        }
        if (requestedSize.width() > 0 && requestedSize.height() > 0)
            image = image.scaled(requestedSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    }

    // Everything leaves here premultiplied ARGB, whatever it was read as. Two reasons, and the
    // second one only shows up on a device: soft-alpha package thumbs (e.g. audio-effect AuraBlur
    // PNGs) blend as nearly invisible mud against the card background without it, and Android
    // draws a Format_RGB32 provider image — which is every JPEG in the thumbnail cache — as fully
    // transparent, so bin cards and filmstrips came up blank while the Image itself reported
    // Ready. convertToFormat is a no-op when the format already matches.
    image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);

    // Keep the card-sized copy. A failed write only means the next visit decodes again.
    if (!thumbPath.isEmpty() && QDir().mkpath(QFileInfo(thumbPath).absolutePath())) {
        QSaveFile out(thumbPath);
        if (out.open(QIODevice::WriteOnly)) {
            if (image.save(&out, "PNG"))
                out.commit();
            else
                out.cancelWriting();
        }
    }

    if (size)
        *size = image.size();
    return image;
}
