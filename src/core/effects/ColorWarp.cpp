#include "core/effects/ColorWarp.h"

#include <QStringList>

#include <algorithm>
#include <cmath>
#include <queue>

namespace drift::colorwarp {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTau = 2.0 * kPi;
// How strongly an unpinned node of a 6 x 6 grid is held where it is, against its neighbours pulling it
// along. A finer grid holds each node less, so that a pull reaches as far in colour on any grid.
constexpr double kHold = 0.12;
// A pull weaker than this is none.
constexpr double kFade = 0.08;
constexpr double kMoved = 5e-5; // below what the text keeps

bool finiteIn(double v, double limit)
{
    return std::isfinite(v) && std::abs(v) <= limit;
}

// Harmonic mean of two neighbouring slopes, 0 where they disagree: the curve through the nodes never
// overshoots, and a cell between two still nodes is perfectly still (what pins rely on).
double tangent(double before, double after)
{
    return before * after > 0.0 ? 2.0 * before * after / (before + after) : 0.0;
}

double cubic(double y0, double y1, double m0, double m1, double t)
{
    const double u = 1.0 - t;
    return y0 + t * t * (3.0 - 2.0 * t) * (y1 - y0) + t * u * u * m0 - t * t * u * m1;
}

// Values at -1, 0, 1, 2, read between 0 and 1.
double along(double before, double y0, double y1, double after, double t)
{
    return cubic(y0, y1, tangent(y0 - before, y1 - y0), tangent(y1 - y0, after - y1), t);
}

double brightness(const double c[3], Model model)
{
    switch (model) {
    case Model::Hsy:
        return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2];
    case Model::Hsv:
        return std::max({c[0], c[1], c[2]});
    case Model::Hsp:
        break;
    }
    return std::sqrt(0.299 * c[0] * c[0] + 0.587 * c[1] * c[1] + 0.114 * c[2] * c[2]);
}

QString number(double v)
{
    QString s = QString::number(v, 'f', 4);
    while (s.endsWith(QLatin1Char('0')))
        s.chop(1);
    if (s.endsWith(QLatin1Char('.')))
        s.chop(1);
    return s == QLatin1String("-0") ? QStringLiteral("0") : s;
}

// "6x6" within the limits; leaves the values alone when unreadable.
bool parseSize(const QString &text, int minA, int maxA, int minB, int maxB, int *a, int *b)
{
    const QStringList parts = text.split(QLatin1Char('x'));
    if (parts.size() != 2)
        return false;
    bool okA = false;
    bool okB = false;
    const int va = parts.at(0).toInt(&okA);
    const int vb = parts.at(1).toInt(&okB);
    if (!okA || !okB || va < minA || va > maxA || vb < minB || vb > maxB)
        return false;
    *a = va;
    *b = vb;
    return true;
}

// Calls add(i, j, values) for every readable "i,j,v,v,..." entry.
template<typename Add>
void eachEntry(const QString &text, int values, Add add)
{
    for (const QString &entry : text.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QStringList f = entry.split(QLatin1Char(','));
        if (f.size() < 2 + values)
            continue;
        bool okI = false;
        bool okJ = false;
        const int i = f.at(0).toInt(&okI);
        const int j = f.at(1).toInt(&okJ);
        double v[3] = {0.0, 0.0, 0.0};
        bool ok = okI && okJ;
        for (int k = 0; ok && k < values; ++k) {
            v[k] = f.at(2 + k).toDouble(&ok);
            ok = ok && finiteIn(v[k], 4.0);
        }
        if (ok)
            add(i, j, v);
    }
}

// Membrane weights over any grid: selected nodes 1, fixed nodes 0, the rest settle between their
// neighbours and their own hold.
std::vector<double> settle(const std::vector<std::vector<int>> &neighbours, const std::vector<int> &selected,
                           std::vector<bool> fixed, int lockDistance, double cells)
{
    const double hold = kHold * 36.0 / cells;
    const size_t n = neighbours.size();
    std::vector<double> w(n, 0.0);
    std::vector<int> steps(n, -1);
    std::queue<int> open;
    for (const int s : selected) {
        if (s < 0 || size_t(s) >= n || steps[size_t(s)] == 0)
            continue;
        steps[size_t(s)] = 0;
        w[size_t(s)] = 1.0;
        open.push(s);
    }
    while (!open.empty()) {
        const int at = open.front();
        open.pop();
        for (const int next : neighbours[size_t(at)]) {
            if (steps[size_t(next)] < 0) {
                steps[size_t(next)] = steps[size_t(at)] + 1;
                open.push(next);
            }
        }
    }
    for (size_t k = 0; k < n; ++k) {
        if (steps[k] == 0)
            fixed[k] = true;
        else if (steps[k] < 0 || (lockDistance > 0 && steps[k] >= lockDistance))
            fixed[k] = true;
    }
    for (int pass = 0; pass < 200; ++pass) {
        double change = 0.0;
        for (size_t k = 0; k < n; ++k) {
            if (fixed[k])
                continue;
            double sum = 0.0;
            for (const int next : neighbours[k])
                sum += w[size_t(next)];
            const double v = sum / (double(neighbours[k].size()) * (1.0 + hold));
            change = std::max(change, std::abs(v - w[k]));
            w[k] = v;
        }
        if (change < 1e-5)
            break;
    }
    // A pull fades out within a few steps, so dragging the grass never creeps into the sky.
    for (double &v : w)
        v = std::max(0.0, (v - kFade) / (1.0 - kFade));
    return w;
}

} // namespace

// ---- Grids ---------------------------------------------------------------------------------------

void Web::resize(int newHues, int newSats)
{
    hues = std::clamp(newHues, kMinHues, kMaxHues);
    sats = std::clamp(newSats, kMinSats, kMaxSats);
    nodes.assign(size_t(count()), Node{});
}

Point Web::home(int node) const
{
    const double r = double(ringOf(node)) / sats;
    const double a = kTau * hueOf(node) / hues;
    return {r * std::cos(a), r * std::sin(a)};
}

Point Web::target(int node) const
{
    const Point p = home(node);
    const Node &n = nodes[size_t(node)];
    return {p.x + n.dx, p.y + n.dy};
}

void Tone::resize(int newCols, int newRows)
{
    cols = std::clamp(newCols, kMinTone, kMaxTone);
    rows = std::clamp(newRows, kMinTone, kMaxTone);
    // Neutral has to lie on a line of nodes, or no pin could hold greys.
    cols += cols % 2;
    nodes.assign(size_t(count()), Node{});
}

Point Tone::home(int node) const
{
    return {double(colOf(node)) / cols, double(rowOf(node)) / rows};
}

Point Tone::target(int node) const
{
    const Point p = home(node);
    const Node &n = nodes[size_t(node)];
    return {p.x + n.dx, p.y + n.dy};
}

// ---- Text ----------------------------------------------------------------------------------------

QString modelName(Model model)
{
    return model == Model::Hsy ? QStringLiteral("hsy") : model == Model::Hsv ? QStringLiteral("hsv")
                                                                            : QStringLiteral("hsp");
}

Model modelFromName(const QString &name)
{
    return name == QLatin1String("hsy") ? Model::Hsy : name == QLatin1String("hsv") ? Model::Hsv : Model::Hsp;
}

Spec parse(const QString &text)
{
    Spec spec;
    const QStringList f = text.trimmed().split(QLatin1Char('|'));
    if (f.size() < 3 || f.at(0) != QLatin1String("cw1"))
        return spec;
    spec.model = modelFromName(f.at(1));

    int a = 0;
    int b = 0;
    if (parseSize(f.at(2), kMinHues, kMaxHues, kMinSats, kMaxSats, &a, &b))
        spec.web.resize(a, b);
    Web &web = spec.web;
    const auto webNode = [&web](int i, int j) {
        return i >= 0 && i < web.hues && j >= 0 && j <= web.sats ? web.index(i, j) : -1;
    };
    if (f.size() > 3) {
        eachEntry(f.at(3), 3, [&](int i, int j, const double *v) {
            const int k = webNode(i, j);
            if (k < 0)
                return;
            web.nodes[size_t(k)].dx = v[0];
            web.nodes[size_t(k)].dy = v[1];
            web.nodes[size_t(k)].lum = std::clamp(v[2], -1.0, 1.0);
        });
    }
    if (f.size() > 4) {
        eachEntry(f.at(4), 0, [&](int i, int j, const double *) {
            const int k = webNode(i, j);
            if (k >= 0)
                web.nodes[size_t(k)].pinned = true;
        });
    }

    Tone &tone = spec.tone;
    if (f.size() > 5) {
        const QStringList parts = f.at(5).split(QLatin1Char('@'));
        if (parseSize(parts.at(0), kMinTone, kMaxTone, kMinTone, kMaxTone, &a, &b))
            tone.resize(a, b);
        bool ok = false;
        const double axis = parts.size() > 1 ? parts.at(1).toDouble(&ok) : 0.0;
        if (ok && finiteIn(axis, 3600.0))
            tone.axis = std::fmod(std::fmod(axis, 360.0) + 360.0, 360.0);
    }
    const auto toneNode = [&tone](int i, int j) {
        return i >= 0 && i <= tone.cols && j >= 0 && j <= tone.rows ? tone.index(i, j) : -1;
    };
    if (f.size() > 6) {
        eachEntry(f.at(6), 2, [&](int i, int j, const double *v) {
            const int k = toneNode(i, j);
            if (k < 0)
                return;
            tone.nodes[size_t(k)].dx = v[0];
            tone.nodes[size_t(k)].dy = v[1];
        });
    }
    if (f.size() > 7) {
        eachEntry(f.at(7), 0, [&](int i, int j, const double *) {
            const int k = toneNode(i, j);
            if (k >= 0)
                tone.nodes[size_t(k)].pinned = true;
        });
    }
    return spec;
}

QString format(const Spec &spec)
{
    QStringList webMoved, webPins, toneMoved, tonePins;
    const Web &web = spec.web;
    for (int k = 0; k < web.count(); ++k) {
        const Node &n = web.nodes[size_t(k)];
        const QString at = QStringLiteral("%1,%2").arg(web.hueOf(k)).arg(web.ringOf(k));
        if (std::abs(n.dx) >= kMoved || std::abs(n.dy) >= kMoved || std::abs(n.lum) >= kMoved)
            webMoved.append(QStringList{at, number(n.dx), number(n.dy), number(n.lum)}.join(QLatin1Char(',')));
        if (n.pinned)
            webPins.append(at);
    }
    const Tone &tone = spec.tone;
    for (int k = 0; k < tone.count(); ++k) {
        const Node &n = tone.nodes[size_t(k)];
        const QString at = QStringLiteral("%1,%2").arg(tone.colOf(k)).arg(tone.rowOf(k));
        if (std::abs(n.dx) >= kMoved || std::abs(n.dy) >= kMoved)
            toneMoved.append(QStringList{at, number(n.dx), number(n.dy)}.join(QLatin1Char(',')));
        if (n.pinned)
            tonePins.append(at);
    }
    const Spec fresh;
    if (webMoved.isEmpty() && webPins.isEmpty() && toneMoved.isEmpty() && tonePins.isEmpty()
        && spec.model == fresh.model && web.hues == fresh.web.hues && web.sats == fresh.web.sats
        && tone.cols == fresh.tone.cols && tone.rows == fresh.tone.rows && tone.axis == fresh.tone.axis)
        return {};
    const QLatin1Char sep(';');
    return QStringList{QStringLiteral("cw1"),
                       modelName(spec.model),
                       QStringLiteral("%1x%2").arg(web.hues).arg(web.sats),
                       webMoved.join(sep),
                       webPins.join(sep),
                       QStringLiteral("%1x%2@%3").arg(tone.cols).arg(tone.rows).arg(number(tone.axis)),
                       toneMoved.join(sep),
                       tonePins.join(sep)}
        .join(QLatin1Char('|'));
}

bool webMoves(const Web &web)
{
    return std::any_of(web.nodes.cbegin(), web.nodes.cend(), [](const Node &n) { return n.moved(); });
}

bool toneMoves(const Tone &tone)
{
    return std::any_of(tone.nodes.cbegin(), tone.nodes.cend(),
                       [](const Node &n) { return n.dx != 0.0 || n.dy != 0.0; });
}

bool isIdentity(const Spec &spec)
{
    return !webMoves(spec.web) && !toneMoves(spec.tone);
}

bool isIdentity(const QString &text)
{
    return text.isEmpty() || isIdentity(parse(text));
}

// ---- Colour --------------------------------------------------------------------------------------

Hsb toHsb(const double rgb[3], Model model)
{
    const double mx = std::max({rgb[0], rgb[1], rgb[2]});
    const double mn = std::min({rgb[0], rgb[1], rgb[2]});
    const double chroma = mx - mn;
    Hsb out;
    out.bright = brightness(rgb, model);
    if (chroma <= 1e-9 || mx <= 1e-9)
        return out;
    double h = 0.0;
    if (rgb[0] >= mx)
        h = (rgb[1] - rgb[2]) / chroma;
    else if (rgb[1] >= mx)
        h = 2.0 + (rgb[2] - rgb[0]) / chroma;
    else
        h = 4.0 + (rgb[0] - rgb[1]) / chroma;
    h /= 6.0;
    out.hue = h - std::floor(h);
    out.sat = chroma / mx;
    return out;
}

void fromHsb(const Hsb &hsb, Model model, double rgb[3])
{
    const double h = (hsb.hue - std::floor(hsb.hue)) * 6.0;
    const double s = std::clamp(hsb.sat, 0.0, 1.0);
    const double bright = std::clamp(hsb.bright, 0.0, 1.0);
    for (int c = 0; c < 3; ++c) {
        // Distance from the channel's own hue, in sixths of the wheel.
        const double d = std::abs(std::fmod(h + (c == 0 ? 3.0 : c == 1 ? 1.0 : 5.0), 6.0) - 3.0);
        rgb[c] = 1.0 - s * std::clamp(d - 1.0, 0.0, 1.0);
    }
    const double full = brightness(rgb, model);
    const double v = full > 1e-9 ? bright / full : 0.0;
    for (int c = 0; c < 3; ++c)
        rgb[c] *= v;
    // Brighter than this colour can be: keep the brightness and give up saturation.
    if (v > 1.0) {
        const double keep = bright >= 1.0 ? 0.0 : (1.0 - bright) / (v - bright);
        for (int c = 0; c < 3; ++c)
            rgb[c] = std::clamp(bright + (rgb[c] - bright) * keep, 0.0, 1.0);
    }
}

Point planeOf(const Hsb &hsb)
{
    return {hsb.sat * std::cos(kTau * hsb.hue), hsb.sat * std::sin(kTau * hsb.hue)};
}

Point webToView(const Point &p)
{
    // A third of a turn: red sits at 120 degrees.
    constexpr double c = -0.5;
    constexpr double s = 0.86602540378443864676;
    return {p.x * c - p.y * s, p.x * s + p.y * c};
}

Point viewToWeb(const Point &v)
{
    constexpr double c = -0.5;
    constexpr double s = 0.86602540378443864676;
    return {v.x * c + v.y * s, -v.x * s + v.y * c};
}

Point tonePointOf(const Hsb &hsb, double axisDegrees)
{
    return {(hsb.sat * std::cos(kTau * hsb.hue - axisDegrees * kPi / 180.0) + 1.0) / 2.0, hsb.bright};
}

// ---- The warp ------------------------------------------------------------------------------------

Warp::Warp(const Spec &spec)
    : m_spec(spec)
    , m_web(webMoves(spec.web))
    , m_tone(toneMoves(spec.tone))
{
    if (!m_web)
        return;
    const Web &web = m_spec.web;
    m_local.resize(web.nodes.size());
    for (int k = 0; k < web.count(); ++k) {
        const Node &n = web.nodes[size_t(k)];
        const double a = kTau * web.hueOf(k) / web.hues;
        const Point to = web.target(k);
        Local &l = m_local[size_t(k)];
        l.re = n.dx * std::cos(a) + n.dy * std::sin(a);
        l.im = -n.dx * std::sin(a) + n.dy * std::cos(a);
        l.radius = n.moved() ? std::hypot(to.x, to.y) - double(web.ringOf(k)) / web.sats : 0.0;
        l.lum = n.lum;
    }
}

// The offset at a colour, seen from that colour: re outwards, im around the wheel. Working with
// offsets that turn along with the hue makes "turn all hues" and "more saturation" exact.
Warp::Local Warp::webAt(double hue, double sat) const
{
    const Web &web = m_spec.web;
    const double u = hue * web.hues;
    const int i = int(std::floor(u));
    const double fu = u - i;
    const double v = std::clamp(sat, 0.0, 1.0) * web.sats;
    const int j = std::min(int(std::floor(v)), web.sats - 1);
    const double fv = v - j;

    Local ring[4];
    bool have[4] = {false, false, false, false};
    for (int r = 0; r < 4; ++r) {
        const int at = j - 1 + r;
        if (at < 0 || at > web.sats)
            continue;
        have[r] = true;
        Local &out = ring[r];
        if (at == 0) {
            // The centre is one colour, so its offset is the same from every side.
            const double a = kTau * hue;
            const Node &n = web.nodes[0];
            out.re = n.dx * std::cos(a) + n.dy * std::sin(a);
            out.im = -n.dx * std::sin(a) + n.dy * std::cos(a);
            out.lum = n.lum;
            continue;
        }
        const Local &a = m_local[size_t(web.index(i - 1, at))];
        const Local &b = m_local[size_t(web.index(i, at))];
        const Local &c = m_local[size_t(web.index(i + 1, at))];
        const Local &d = m_local[size_t(web.index(i + 2, at))];
        out.re = along(a.re, b.re, c.re, d.re, fu);
        out.im = along(a.im, b.im, c.im, d.im, fu);
        out.lum = along(a.lum, b.lum, c.lum, d.lum, fu);
        // Between two points at different hues the straight line cuts inside the circle, which would
        // grey the colours in between. Give them the saturation of their neighbours back, except
        // where the points lie on opposite sides and the way really leads through grey.
        const double radius = along(a.radius, b.radius, c.radius, d.radius, fu);
        const double want = double(at) / web.sats + radius;
        const double re = double(at) / web.sats + out.re;
        const double got = std::hypot(re, out.im);
        if (want > 1e-9 && got > 1e-9) {
            const double t = std::clamp(got / want / 0.5, 0.0, 1.0);
            const double fix = want * t * t * (3.0 - 2.0 * t) / got;
            if (std::abs(fix - 1.0) > 1e-12) {
                out.re = re * fix - double(at) / web.sats;
                out.im *= fix;
            }
        }
    }
    const auto pick = [&](double Local::*m) {
        const double y0 = ring[1].*m;
        const double y1 = ring[2].*m;
        const double slope = y1 - y0;
        const double m0 = have[0] ? tangent(y0 - ring[0].*m, slope) : slope;
        const double m1 = have[3] ? tangent(slope, ring[3].*m - y1) : slope;
        return cubic(y0, y1, m0, m1, fv);
    };
    Local out;
    out.re = pick(&Local::re);
    out.im = pick(&Local::im);
    out.lum = pick(&Local::lum);
    return out;
}

Point Warp::toneAt(double x, double y) const
{
    const Tone &tone = m_spec.tone;
    const double u = std::clamp(x, 0.0, 1.0) * tone.cols;
    const double v = std::clamp(y, 0.0, 1.0) * tone.rows;
    const int i = std::min(int(std::floor(u)), tone.cols - 1);
    const int j = std::min(int(std::floor(v)), tone.rows - 1);
    const auto line = [](const double *y4, bool first, bool last, double t) {
        const double slope = y4[2] - y4[1];
        return cubic(y4[1], y4[2], first ? slope : tangent(y4[1] - y4[0], slope),
                     last ? slope : tangent(slope, y4[3] - y4[2]), t);
    };
    double rx[4] = {0, 0, 0, 0};
    double ry[4] = {0, 0, 0, 0};
    for (int r = 0; r < 4; ++r) {
        const int row = j - 1 + r;
        if (row < 0 || row > tone.rows)
            continue;
        double nx[4] = {0, 0, 0, 0};
        double ny[4] = {0, 0, 0, 0};
        for (int c = 0; c < 4; ++c) {
            const int col = i - 1 + c;
            if (col < 0 || col > tone.cols)
                continue;
            nx[c] = tone.nodes[size_t(tone.index(col, row))].dx;
            ny[c] = tone.nodes[size_t(tone.index(col, row))].dy;
        }
        rx[r] = line(nx, i == 0, i == tone.cols - 1, u - i);
        ry[r] = line(ny, i == 0, i == tone.cols - 1, u - i);
    }
    return {line(rx, j == 0, j == tone.rows - 1, v - j), line(ry, j == 0, j == tone.rows - 1, v - j)};
}

void Warp::apply(const double in[3], double out[3]) const
{
    if (identity()) {
        std::copy(in, in + 3, out);
        return;
    }
    Hsb c = toHsb(in, m_spec.model);
    bool changed = false;
    if (m_web) {
        const Local l = webAt(c.hue, c.sat);
        if (l.re != 0.0 || l.im != 0.0 || l.lum != 0.0) {
            changed = true;
            const double re = c.sat + l.re;
            const double sat = std::hypot(re, l.im);
            if (sat > 1e-9) {
                const double hue = c.hue + std::atan2(l.im, re) / kTau;
                c.hue = hue - std::floor(hue);
            }
            c.sat = std::min(sat, 1.0);
            c.bright = std::min(c.bright * std::exp2(l.lum), 1.0);
        }
    }
    if (m_tone) {
        const double a = kTau * c.hue - m_spec.tone.axis * kPi / 180.0;
        const double across = c.sat * std::cos(a);
        const double beside = c.sat * std::sin(a);
        const Point d = toneAt((across + 1.0) / 2.0, c.bright);
        if (d.x != 0.0 || d.y != 0.0) {
            changed = true;
            const double x = std::clamp(across + 2.0 * d.x, -1.0, 1.0);
            const double sat = std::hypot(x, beside);
            if (sat > 1e-9) {
                const double hue = (std::atan2(beside, x) + m_spec.tone.axis * kPi / 180.0) / kTau;
                c.hue = hue - std::floor(hue);
            }
            c.sat = std::min(sat, 1.0);
            c.bright = std::clamp(c.bright + d.y, 0.0, 1.0);
        }
    }
    if (!changed) {
        std::copy(in, in + 3, out);
        return;
    }
    fromHsb(c, m_spec.model, out);
}

QByteArray bakeCube(const QString &text)
{
    const Warp warp(parse(text));
    QByteArray bytes(qsizetype(kCube) * kCube * kCube * 4 * qsizetype(sizeof(float)), Qt::Uninitialized);
    auto *px = reinterpret_cast<float *>(bytes.data());
    const double top = kCube - 1;
    for (int g = 0; g < kCube; ++g) {
        for (int b = 0; b < kCube; ++b) {
            for (int r = 0; r < kCube; ++r) {
                const double in[3] = {r / top, g / top, b / top};
                double out[3];
                warp.apply(in, out);
                for (int c = 0; c < 3; ++c)
                    *px++ = float(out[c]);
                *px++ = 1.f;
            }
        }
    }
    return bytes;
}

// ---- Editing -------------------------------------------------------------------------------------

Web resampled(const Web &web, int hues, int sats)
{
    Web out;
    out.resize(hues, sats);
    if (!webMoves(web))
        return out;
    Spec spec;
    spec.web = web;
    const Warp warp(spec);
    for (int k = 0; k < out.count(); ++k) {
        const double hue = double(out.hueOf(k)) / out.hues;
        const Warp::Local l = warp.webAt(hue, double(out.ringOf(k)) / out.sats);
        const double a = kTau * hue;
        Node &n = out.nodes[size_t(k)];
        n.dx = l.re * std::cos(a) - l.im * std::sin(a);
        n.dy = l.re * std::sin(a) + l.im * std::cos(a);
        n.lum = l.lum;
    }
    return out;
}

Tone resampled(const Tone &tone, int cols, int rows)
{
    Tone out;
    out.axis = tone.axis;
    out.resize(cols, rows);
    if (!toneMoves(tone))
        return out;
    Spec spec;
    spec.tone = tone;
    const Warp warp(spec);
    for (int k = 0; k < out.count(); ++k) {
        const Point at = out.home(k);
        const Point d = warp.toneAt(at.x, at.y);
        out.nodes[size_t(k)].dx = d.x;
        out.nodes[size_t(k)].dy = d.y;
    }
    return out;
}

Web dragged(const Web &start, const std::vector<double> &weights, double dx, double dy)
{
    Web out = start;
    for (int k = 0; k < out.count(); ++k) {
        const double w = weights[size_t(k)];
        if (w <= 0.0)
            continue;
        Node &n = out.nodes[size_t(k)];
        n.dx += w * dx;
        n.dy += w * dy;
        const Point to = out.target(k);
        const double r = std::hypot(to.x, to.y);
        if (r > 1.0) {
            n.dx += to.x / r - to.x;
            n.dy += to.y / r - to.y;
        }
    }
    return out;
}

Tone dragged(const Tone &start, const std::vector<double> &weights, double dx, double dy)
{
    Tone out = start;
    for (int k = 0; k < out.count(); ++k) {
        const double w = weights[size_t(k)];
        if (w <= 0.0)
            continue;
        Node &n = out.nodes[size_t(k)];
        const Point at = out.home(k);
        n.dx = std::clamp(at.x + n.dx + w * dx, 0.0, 1.0) - at.x;
        n.dy = std::clamp(at.y + n.dy + w * dy, 0.0, 1.0) - at.y;
    }
    return out;
}

namespace {

template<typename Grid>
int nearestIn(const Grid &grid, const Point &at)
{
    int best = 0;
    double bestD = 1e9;
    for (int k = 0; k < grid.count(); ++k) {
        const Point p = grid.target(k);
        const double d = (p.x - at.x) * (p.x - at.x) + (p.y - at.y) * (p.y - at.y);
        if (d < bestD) {
            bestD = d;
            best = k;
        }
    }
    return best;
}

} // namespace

int nearestNode(const Web &web, const Point &at)
{
    return nearestIn(web, at);
}

int nearestNode(const Tone &tone, const Point &at)
{
    return nearestIn(tone, at);
}

void moveColor(Spec *spec, double hue, double sat, double toHue, double toSat, double lum, int lockDistance)
{
    const Point from = planeOf({hue / 360.0, std::clamp(sat, 0.0, 1.0), 0.0});
    const Point to = planeOf({toHue / 360.0, std::clamp(toSat, 0.0, 1.0), 0.0});
    Web &web = spec->web;
    const std::vector<double> weights = dragWeights(web, {nearestNode(web, from)}, lockDistance);
    web = dragged(web, weights, to.x - from.x, to.y - from.y);
    for (int k = 0; k < web.count(); ++k) {
        Node &n = web.nodes[size_t(k)];
        n.lum = std::clamp(n.lum + weights[size_t(k)] * lum, -1.0, 1.0);
    }
}

std::vector<double> dragWeights(const Web &web, const std::vector<int> &selected, int lockDistance)
{
    std::vector<std::vector<int>> next(size_t(web.count()));
    std::vector<bool> fixed(size_t(web.count()), false);
    for (int k = 0; k < web.count(); ++k) {
        fixed[size_t(k)] = web.nodes[size_t(k)].pinned || k == 0;
        const int ring = web.ringOf(k);
        const int hue = web.hueOf(k);
        if (ring == 0) {
            for (int i = 0; i < web.hues; ++i)
                next[0].push_back(web.index(i, 1));
            continue;
        }
        next[size_t(k)] = {web.index(hue - 1, ring), web.index(hue + 1, ring), web.index(hue, ring - 1)};
        if (ring < web.sats)
            next[size_t(k)].push_back(web.index(hue, ring + 1));
    }
    return settle(next, selected, fixed, lockDistance, web.hues * web.sats);
}

std::vector<double> dragWeights(const Tone &tone, const std::vector<int> &selected, int lockDistance)
{
    std::vector<std::vector<int>> next(size_t(tone.count()));
    std::vector<bool> fixed(size_t(tone.count()), false);
    // The middle column is grey: it only follows when a grey is what is being dragged.
    const bool greys = std::any_of(selected.cbegin(), selected.cend(),
                                   [&tone](int k) { return tone.colOf(k) == tone.cols / 2; });
    for (int k = 0; k < tone.count(); ++k) {
        fixed[size_t(k)] = tone.nodes[size_t(k)].pinned || (!greys && tone.colOf(k) == tone.cols / 2);
        const int col = tone.colOf(k);
        const int row = tone.rowOf(k);
        if (col > 0)
            next[size_t(k)].push_back(tone.index(col - 1, row));
        if (col < tone.cols)
            next[size_t(k)].push_back(tone.index(col + 1, row));
        if (row > 0)
            next[size_t(k)].push_back(tone.index(col, row - 1));
        if (row < tone.rows)
            next[size_t(k)].push_back(tone.index(col, row + 1));
    }
    return settle(next, selected, fixed, lockDistance, tone.cols * tone.rows);
}

} // namespace drift::colorwarp
