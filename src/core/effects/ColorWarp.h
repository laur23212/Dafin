#pragma once

#include <QByteArray>
#include <QString>

#include <vector>

// Dafin: the Color Warper. Colours sit on a web (hue around, saturation outwards) and on a tone grid
// (one colour axis across, brightness up). Dragging a grid point moves every colour near it; what is
// between points is interpolated. The whole warp is one short text, the grade's "warp" parameter,
// and is baked to the same 33-step cube a look uses.
//
// The text, readable by GIMPCraft too (app/operations/gimpcolorwarp.c is the same maths in C):
//   cw1|hsp|6x6|i,j,dx,dy,lum;...|i,j;...|6x6@240|i,j,dx,dy;...|i,j;...
//   version, colour model, web size (hues x saturations), moved web points, pinned web points, tone
//   size (colour x brightness) @ the hue on its right, moved tone points, pinned tone points.
// An empty text is no warp.
namespace drift::colorwarp {

// What "brightness" is held while hue and saturation move. Hue and saturation are HSV's in all three.
enum class Model {
    Hsp, // perceived brightness, sqrt(.299 R² + .587 G² + .114 B²)
    Hsy, // Rec. 709 luma
    Hsv, // the largest channel
};

constexpr int kMinHues = 3;
constexpr int kMaxHues = 24;
constexpr int kMinSats = 2;
constexpr int kMaxSats = 16;
constexpr int kMinTone = 2;
constexpr int kMaxTone = 16;

struct Node
{
    // Web: offset in the colour plane (x = sat * cos hue, y = sat * sin hue). Tone grid: offset in
    // grid space, both axes 0..1.
    double dx = 0.0;
    double dy = 0.0;
    // Web only: brightness in stops of the model's brightness, -1..1.
    double lum = 0.0;
    bool pinned = false;

    bool moved() const { return dx != 0.0 || dy != 0.0 || lum != 0.0; }
};

struct Point
{
    double x = 0.0;
    double y = 0.0;
};

struct Web
{
    int hues = 6;
    int sats = 6;
    // 0 is the centre (neutral), then ring 1 .. sats, each hue 0 .. hues - 1.
    std::vector<Node> nodes = std::vector<Node>(37);

    int index(int hue, int ring) const { return ring <= 0 ? 0 : 1 + (ring - 1) * hues + ((hue % hues) + hues) % hues; }
    int ringOf(int node) const { return node <= 0 ? 0 : 1 + (node - 1) / hues; }
    int hueOf(int node) const { return node <= 0 ? 0 : (node - 1) % hues; }
    int count() const { return 1 + hues * sats; }
    void resize(int newHues, int newSats);
    // Where the node rests, and where it is now, in the colour plane.
    Point home(int node) const;
    Point target(int node) const;
};

struct Tone
{
    int cols = 6;
    int rows = 6;
    double axis = 240.0; // the hue at the right edge, degrees; its opposite is on the left
    std::vector<Node> nodes = std::vector<Node>(49);

    int index(int col, int row) const { return row * (cols + 1) + col; }
    int colOf(int node) const { return node % (cols + 1); }
    int rowOf(int node) const { return node / (cols + 1); }
    int count() const { return (cols + 1) * (rows + 1); }
    void resize(int newCols, int newRows);
    Point home(int node) const;
    Point target(int node) const;
};

struct Spec
{
    Model model = Model::Hsp;
    Web web;
    Tone tone;
};

QString modelName(Model model);
Model modelFromName(const QString &name);

// Anything unreadable falls back to its default, so a damaged text never breaks a grade.
Spec parse(const QString &text);
// Empty when nothing differs from a new warp.
QString format(const Spec &spec);
bool webMoves(const Web &web);
bool toneMoves(const Tone &tone);
// True when no colour changes (pins and grid sizes alone do nothing).
bool isIdentity(const Spec &spec);
bool isIdentity(const QString &text);

// The same warp on another grid size: the new points take their offsets from the old warp.
Web resampled(const Web &web, int hues, int sats);
Tone resampled(const Tone &tone, int cols, int rows);

// Colours are display RGB, 0..1.
struct Hsb
{
    double hue = 0.0; // turns, 0..1
    double sat = 0.0;
    double bright = 0.0;
};
Hsb toHsb(const double rgb[3], Model model);
void fromHsb(const Hsb &hsb, Model model, double rgb[3]);
Point planeOf(const Hsb &hsb);
Point tonePointOf(const Hsb &hsb, double axisDegrees);

// The web as it is drawn, y up and as a vectorscope has it: red upper left, yellow left, blue right.
Point webToView(const Point &plane);
Point viewToWeb(const Point &view);
// The share of the plot's half side that the web's outer ring reaches.
constexpr double kWebReach = 0.92;

// How far each node follows a drag of `selected`, 0..1. `lockDistance` 0 lets the web stretch, more
// weakly further away; n >= 1 (Auto Lock) keeps every node n or more steps away still. Pinned nodes
// stay, unless they are the ones dragged, and so do greys (the web's centre, the tone grid's middle
// column) unless a grey is dragged.
std::vector<double> dragWeights(const Web &web, const std::vector<int> &selected, int lockDistance);
std::vector<double> dragWeights(const Tone &tone, const std::vector<int> &selected, int lockDistance);

// `start` with every node moved by its weight times (dx, dy). Nodes stay on the wheel / in the grid.
Web dragged(const Web &start, const std::vector<double> &weights, double dx, double dy);
Tone dragged(const Tone &start, const std::vector<double> &weights, double dx, double dy);
// The node whose present place is nearest.
int nearestNode(const Web &web, const Point &at);
int nearestNode(const Tone &tone, const Point &at);
// One change in words, for assistants: colours near (hue degrees, sat) go to (toHue, toSat) and get
// `lum` stops brighter. The nearest web point is dragged, its neighbours follow as dragWeights says.
void moveColor(Spec *spec, double hue, double sat, double toHue, double toSat, double lum, int lockDistance);

// Prepared for many colours.
class Warp
{
public:
    explicit Warp(const Spec &spec);
    void apply(const double in[3], double out[3]) const;
    bool identity() const { return !m_web && !m_tone; }

private:
    friend Web resampled(const Web &web, int hues, int sats);
    friend Tone resampled(const Tone &tone, int cols, int rows);

    struct Local
    {
        double re = 0.0, im = 0.0; // the offset seen from the node: outwards, and around
        double radius = 0.0;       // change of the distance from the centre
        double lum = 0.0;
    };
    Local webAt(double hue, double sat) const;
    Point toneAt(double x, double y) const;

    Spec m_spec;
    std::vector<Local> m_local;
    bool m_web = false;
    bool m_tone = false;
};

constexpr int kCube = 33;
// The warp as 33 tiles of 33 x 33 side by side (1089 x 33): red across a tile, green down, blue per
// tile. RGBA floats, so unchanged colours stay exact.
QByteArray bakeCube(const QString &text);

} // namespace drift::colorwarp
