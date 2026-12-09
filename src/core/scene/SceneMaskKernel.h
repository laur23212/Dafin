#pragma once

// Dafin: Scene Title v2 masks and track mattes, the pixel maths (docs/scene-titles.md, "Masks and
// mattes (v2)"). Mirror of tools/scene-ref/scene_masks.py. No Qt, no Skia: plain C++17 and
// binary64, so a headless build can check it against the reference (tools/scene-ref/
// test_mask_kernel.py builds tests/tools/maskkernel_cli.cpp and compares) and the painter only
// has to hand it evaluated numbers. SceneMaskKernel.cpp is compiled without FMA contraction or
// fast-math, like SceneMotion.cpp.
//
// A mask is shape -> project through the actor's homography H -> expansion -> feather ->
// invert -> opacity, then combined in list order. Coverage planes are row-major, height x width,
// binary64, 0..1; pixel i spans [i, i + 1).

#include <array>
#include <vector>

namespace drift::scene::maskkernel {

inline constexpr int kEllipseSegments = 256;  // the flattening of an ellipse
inline constexpr int kSubscanlines = 8;       // vertical samples per pixel row (x is exact)
inline constexpr double kMiterLimit = 4.0;    // an expansion moves a vertex by at most 4 x |e|
inline constexpr double kWClip = 0.5;         // homogeneous clip plane, before the divide
inline constexpr int kMaxMasks = 32;          // per actor
inline constexpr int kMaxPoints = 512;        // per path mask
inline constexpr double kMaxFeather = 1000.0, kMaxExpansion = 2000.0;
inline constexpr double kLumaR = 0.2126, kLumaG = 0.7152, kLumaB = 0.0722; // Rec.709, on gamma values

enum class Shape { Rect, Ellipse, Path };
enum class Mode { Add, Subtract, Intersect };
enum class MatteMode { Alpha, Luma };

using Pt = std::array<double, 2>;
using Poly = std::vector<Pt>;
using Mat3 = std::array<double, 9>; // row-major, (x, y, 1) -> (X, Y, W)

// One mask evaluated at one sample time (the loader keeps the tracks; the painter evaluates).
struct Mask
{
    Shape shape = Shape::Rect;
    Mode mode = Mode::Add;
    std::array<double, 4> box{};      // Rect: x0, y0, x1, y1
    std::array<double, 2> center{};   // Ellipse
    std::array<double, 2> radii{};    // Ellipse
    double rotationDeg = 0.0;         // Rect and Ellipse, about the centre
    Poly points;                      // Path
    double feather = 0.0;             // px, Gaussian sigma = feather / 2
    double expansion = 0.0;           // px, outward when positive
    double opacity = 1.0;
    bool invert = false;
};

// The outline in the actor's own coordinates.
Poly flatten(const Mask &m);
// Through H, cut at W = kWClip, divided. False when nothing is left (out is empty then).
bool project(const Poly &p, const Mat3 &H, Poly *out);
double signedArea(const Poly &p);
// Mitred offset by e px (inward when negative). False when the outline collapsed or turned over.
bool offset(const Poly &p, double e, Poly *out);
// Non-zero winding, exact in x, kSubscanlines in y. `cov` is resized to width x height.
void rasterize(const Poly &p, int width, int height, std::vector<double> *cov);
// Gaussian blur, sigma = f / 2, radius ceil(3 sigma), border clamped. No-op for f <= 0.
void feather(std::vector<double> *cov, int width, int height, double f);

// shape -> expansion -> feather -> invert. `finalOutline` (optional) gets the projected, expanded
// outline (empty when none): the contract compare.py masks checks.
std::vector<double> maskPlane(const Mask &m, const Mat3 &H, int width, int height, Poly *finalOutline = nullptr);

struct Plane
{
    Mode mode = Mode::Add;
    std::vector<double> cov;
    double opacity = 1.0;
};
// Folds enabled masks in order; the first seeds the accumulator whatever its mode says. False for an
// empty list (nothing to cut).
bool combine(const std::vector<Plane> &planes, std::vector<double> *out);

// A track matte from a premultiplied RGBA float32 layer (height x width x 4, as the painter's
// accumulator): alpha, or alpha x Rec.709 luma of the unpremultiplied colour; inverted is 1 - m.
std::vector<double> mattePlane(const float *premulRgba, int width, int height, MatteMode mode, bool invert);

} // namespace drift::scene::maskkernel
