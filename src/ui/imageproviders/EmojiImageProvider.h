#pragma once

#include <QQuickImageProvider>

// Dafin: image://emoji/<percent-encoded emoji>, one emoji as a picture. The emoji picker used to
// lay out its ~1,900 cells as text in the 43 MB colour emoji font on the GUI thread, which froze
// the window for seconds when it opened. This draws each one through emojiImagePath (the same
// 160 px PNG an emoji clip uses, kept on disk after the first time) on the image-reading thread.
class EmojiImageProvider : public QQuickImageProvider
{
public:
    EmojiImageProvider();

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;
};
