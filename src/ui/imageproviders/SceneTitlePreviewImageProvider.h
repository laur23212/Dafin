#pragma once

#include <QImage>
#include <QQuickAsyncImageProvider>
#include <QThreadPool>

// Dafin: a Scene Title card for Titles › Scenes, drawn by the native scene renderer (the same
// pixels the timeline gets) over the proofs' BASE matte. image://scenetitle/<sceneId>?t=<seconds>
// picks the design instant; without t it is the middle of the hold. A scene that cannot be drawn
// (a missing font) gives a dark card, and its error is in the install report.
//
// Asynchronous, on two threads of its own: Qt draws every plain image provider (stickers, title
// styles, Lottie frames…) one at a time on a single loader thread, so a slow scene used to hold
// up every other card behind it. Drawn cards are kept (by scene, time and size), so a hover loop
// draws each of its frames once.
class SceneTitlePreviewImageProvider : public QQuickAsyncImageProvider
{
public:
    SceneTitlePreviewImageProvider();
    ~SceneTitlePreviewImageProvider() override;

    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

    // The card itself, drawn on the calling thread (also what the responses run). `keep` false
    // leaves the card cache alone: CardFramePlayer's hover frames are kept by the player, and would
    // otherwise push the grid's stills out.
    static QImage render(const QString &id, const QSize &requestedSize, bool keep = true);
    // Changes whenever the scene behind `sceneId` does (a reinstall under the same id), so frames
    // kept elsewhere can be told apart. Empty for an unknown scene.
    static QString contentKey(const QString &sceneId);

private:
    QThreadPool m_pool;
};
