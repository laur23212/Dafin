#pragma once

// Dafin: the native Scene Title renderer (docs/scene-titles.md). A scene is drawn in one Skia pass
// per frame onto a premultiplied, transparent layer, with the maths of its render profile:
//
// - sprite2x: text is drawn at 2x from the scene's exact font file, reduced with the same Lanczos
//   filter the proofs used and laid at whole pixels ("ss": 1 draws it once at 1x, no reduction);
//   rects are solid; lines, routes and circles are antialiased strokes; a flattened group draws
//   its texts at its own factor (2 or 3) and its shapes as Skia vectors. fitBox / after /
//   fillGroup are measured once per build (scene::resolveLayout) before the texts are drawn.
// - mask1x: text is a 1x HarfBuzz-shaped mask, cut by clipTo and scaled by opacity; rects replace
//   what is under them, alpha included.
//
// Everything that does not change per frame (fonts, text sprites and masks, constrained widths)
// lives in an immutable SceneRenderer built once per document + param values; painters only add
// the frame's design time, so a static frame keeps one cache key. Skia-free header.

#include "core/scene/SceneMotion.h"
#include "core/scene/SceneTitle.h"
#include "engine/render2d/skia/VectorPainter.h"

#include <QImage>
#include <QJsonObject>
#include <QRectF>
#include <QSize>
#include <QStringList>
#include <QVector>

#include <memory>

namespace drift::skia {

class SceneRenderer;

struct SceneBuild
{
    std::shared_ptr<const SceneRenderer> renderer; // null on error
    QString error;
};

// Font folders searched for a scene's files, in this order: `extra`, the system font folders,
// <appDir>/scene-fonts, then the source tree's scene-fonts/ (developer and test builds).
QStringList sceneFontDirs(const QStringList &extra = {});

// Loads, resolves and measures. Cached by document + params + extra font dirs (a few dozen kept).
SceneBuild sceneRenderer(const QJsonObject &doc, const QJsonObject &params = {},
                         const QStringList &extraFontDirs = {});

const scene::Scene &sceneOf(const SceneRenderer &renderer);

// A painter of the scene at design time `designT` (seconds). The scene's canvas is fitted into
// `size` (device px) by height and centred, as a 16:9 design fills a 16:9 layer exactly.
std::shared_ptr<const VectorPainter> makeScenePainter(std::shared_ptr<const SceneRenderer> renderer,
                                                      double designT, QSize size);

// CPU frame, premultiplied ARGB32 of `size` (the scene canvas when empty).
QImage renderSceneFrame(const std::shared_ptr<const SceneRenderer> &renderer, double designT,
                        QSize size = {});

// Where a frame sits on the clip, for any scene (v1 and v2). A v2 scene (camera, nulls, parenting,
// motion blur: docs/scene-titles.md "Camera and motion (v2)") needs clip time, not only design
// time: its shake runs on clip time and its blur samples sit around the frame time before the
// stretch. A v1 scene draws designTime(scene, clipDuration, fps, clipT) exactly as before.
struct SceneFrameTime
{
    double clipT = 0.0;        // seconds from the clip start (frame i at i / fps), before cadence
    double clipDuration = 0.0; // the clip's length on the timeline; <= 0 means the scene's own
    double fps = 0.0;          // the render (project) fps; <= 0 means the scene's own
    scene::motion::BlurMode blur = scene::motion::BlurMode::Final;
};
std::shared_ptr<const VectorPainter> makeScenePainter(std::shared_ptr<const SceneRenderer> renderer,
                                                      const SceneFrameTime &time, QSize size);
QImage renderSceneFrame(const std::shared_ptr<const SceneRenderer> &renderer, const SceneFrameTime &time,
                        QSize size = {});

// The v2 matrix contract of one frame (motion::frameMatrices with this renderer's rest boxes), as
// tools/scene-ref/motion/golden/matrices.json holds it. Empty for v1 scenes.
QJsonArray sceneFrameMatrices(const SceneRenderer &renderer, const SceneFrameTime &time);

// The BASE matte of the Stage13+ proofs (DARK + 7.2·x + 3.2·(1−y)), RGB32.
QImage sceneBaseMatte(QSize size, scene::Rgba dark = {9, 12, 17, 255});

// The scene's own preview matte: BASE, or the flat colour of preview.background.kind "solid".
QImage scenePreviewMatte(const scene::Scene &scene, QSize size);

// The frame laid over a matte the way the proofs did (uint8(clip(dst·(1−a) + src·a))).
QImage compositeOverMatte(const QImage &premultipliedFrame, const QImage &matte);

// The whole pixel PIL puts a pen on when ImageDraw.text gets a fractional coordinate: int(x)
// towards zero, the fraction taken to 26.6 half away from zero, then FreeType's PIXEL()
// ((v + 32) >> 6). 10.495 → 11 (not floor(x + 0.5) = 10), −9.5078125 → −10. render.py's
// pil_pen_px is the same rule; mask1x letterSpacing places every character with it.
int pilPenPixel(double x);

// The pens of a letterSpaced mask1x text, whole design px, one per code point, as render.py
// draws it: x from `penX`, each character at pilPenPixel(x), then x += advance + letterSpacing.
// Empty when the font file cannot be read. For tests.
QVector<int> spacedPenPixels(const QString &fontPath, double size, const QString &text, double letterSpacing,
                             double penX);

// Rest boxes of every drawn actor in design px, for comparisons and the inspector.
QHash<QString, QRectF> sceneRestBoxes(const SceneRenderer &renderer);

// Dafin: where the editor's caret goes in each drawn text actor, design px: its rest box and the x of
// every caret position 0…text.size() (the left edge of each UTF-16 unit, then the end; both halves of
// a surrogate pair share one x). Empty bounds when the font cannot be measured.
struct SceneTextCaret
{
    QRectF box;
    QVector<double> bounds;
    // Dafin: a text wrapped onto several lines (gold1x box text): each caret position's line top and
    // height, beside `bounds`. Empty for a text drawn on one line (the box's top and height apply).
    QVector<double> tops, heights;
    // Dafin: the box the text wraps in, design px (0 when the text does not wrap), centred on `box`.
    double wrapWidth = 0.0;
};
QHash<QString, SceneTextCaret> sceneTextCarets(const SceneRenderer &renderer);

} // namespace drift::skia
