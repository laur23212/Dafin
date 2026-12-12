#include "ui/imageproviders/segment/SegmentImageProvider.h"

#include "ui/imageproviders/segment/SegmentImageStore.h"

namespace {

// The mask as coverage in alpha over white, so an overlay can tint just the object.
QImage coverageInAlpha(const QImage &mask)
{
    if (mask.isNull())
        return {};
    QImage image(mask.size(), QImage::Format_ARGB32);
    image.fill(Qt::white);
    // Soft low coverage everywhere would tint the whole frame faintly.
    QImage coverage = mask.convertToFormat(QImage::Format_Grayscale8);
    for (int y = 0; y < coverage.height(); ++y) {
        uchar *row = coverage.scanLine(y);
        for (int x = 0; x < coverage.width(); ++x) {
            if (row[x] < 128)
                row[x] = 0;
        }
    }
    image.setAlphaChannel(coverage);
    return image;
}

} // namespace

SegmentImageProvider::SegmentImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage SegmentImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    // Callers append a revision (image://segment/mask?rev=7) to defeat QML's URL-keyed cache; the
    // query itself carries no meaning here.
    const QString kind = id.section(QLatin1Char('?'), 0, 0);

    QImage image;
    if (kind == QLatin1String("frame"))
        image = SegmentImageStore::frame();
    else if (kind == QLatin1String("mask"))
        image = SegmentImageStore::mask();
    else if (kind == QLatin1String("maskAlpha"))
        image = coverageInAlpha(SegmentImageStore::mask());
    else if (kind == QLatin1String("hover"))
        image = SegmentImageStore::hover();
    else if (kind == QLatin1String("hoverAlpha"))
        image = coverageInAlpha(SegmentImageStore::hover());
    else if (kind == QLatin1String("restore-original"))
        image = SegmentImageStore::restoreOriginal();
    else if (kind == QLatin1String("restore-enhanced"))
        image = SegmentImageStore::restoreEnhanced();

    if (image.isNull()) {
        if (size)
            *size = QSize();
        return {};
    }

    if (requestedSize.isValid() && requestedSize.width() > 0 && requestedSize.height() > 0)
        image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    if (size)
        *size = image.size();
    return image;
}
