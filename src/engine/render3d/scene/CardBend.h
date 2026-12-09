#pragma once

// Dafin: bending a flat clip (a title, a video, a picture) that stands in the 3D scene
// (docs/pilot-keyframe-camera.md, "Bend and twist"). Plain C++ with no Qt: the compositor's vertex
// shader (GpuCompositor.cpp, kBendVertexShader) is this same function in GLSL, and
// tests/tst_pilotflight.cpp checks it natively.
//
// The card's own frame: px from the card's centre, +x right, +y down, +z away from the viewer (the
// world's directions before the clip's own turn). Three keyframable amounts, applied in this order:
//
//   bendH  degrees of arc the card's width wraps round a vertical axis. + curls the left and right
//          edges toward the viewer (a curved screen seen from inside), - away from it (a column
//          seen from outside). 360 closes it into a cylinder.
//   twist  degrees between the top and bottom edges, turning each row about the card's vertical
//          centre line: + takes the bottom row's right end away from the viewer and the top row's
//          toward it, like wringing a ribbon.
//   bendV  degrees of arc the card's height wraps round a horizontal axis. + curls the top and
//          bottom edges toward the viewer.
//
// Every bend keeps lengths along the card (a page bent, not stretched) and leaves its centre where
// it was, so a bent clip stays where its layout and 3D pose put it.
namespace drift::bend {

struct CardBend
{
    double bendH = 0.0; // degrees
    double bendV = 0.0;
    double twist = 0.0;

    bool isActive() const;
};

inline constexpr double kMaxBend = 360.0;
inline constexpr double kMaxTwist = 720.0;

double clampBend(double degrees);
double clampTwist(double degrees);

struct Point3
{
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

// Where the card's point (x, y), px from its centre, lands once bent, in the card's own frame. The
// card is 2 * halfWidth by 2 * halfHeight px.
Point3 bendCardPoint(const CardBend &bend, double x, double y, double halfWidth, double halfHeight);

// How finely the bent card is drawn: columns and rows of the grid, enough that no cell spans more
// than about 3 degrees of arc. A flat card is one cell.
void bendGridSize(const CardBend &bend, int *columns, int *rows);

// The two helpers the shader also has: sin(a)/a and (1 - cos(a))/a, exact at a = 0.
double sinc(double a);
double versinc(double a);

} // namespace drift::bend
