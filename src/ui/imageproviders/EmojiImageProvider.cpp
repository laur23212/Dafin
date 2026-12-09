#include "ui/imageproviders/EmojiImageProvider.h"

#include "engine/packages/assets/EmojiCatalog.h"

#include <QImageReader>
#include <QUrl>

EmojiImageProvider::EmojiImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage EmojiImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    if (size)
        *size = QSize();

    const QString emoji = QUrl::fromPercentEncoding(id.toUtf8());
    if (emoji.isEmpty())
        return {};

    // Renders on first use, then it is a file read.
    const QString path = emojiImagePath(emoji);
    if (path.isEmpty())
        return {};

    QImageReader reader(path);
    const QSize sourceSize = reader.size();
    if (sourceSize.isValid() && requestedSize.width() > 0 && requestedSize.height() > 0) {
        const QSize scaled = sourceSize.scaled(requestedSize, Qt::KeepAspectRatio);
        if (scaled.width() < sourceSize.width() && scaled.height() < sourceSize.height())
            reader.setScaledSize(scaled);
    }

    QImage image = reader.read();
    if (image.isNull())
        return {};
    image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (size)
        *size = image.size();
    return image;
}
