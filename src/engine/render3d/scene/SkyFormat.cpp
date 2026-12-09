#include "engine/render3d/scene/SkyFormat.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace drift::sky {

namespace {

constexpr double kPi = 3.14159265358979323846;

std::string lowered(const std::string &text)
{
    std::string out = text;
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return out;
}

} // namespace

Projection projectionFromInt(int value)
{
    return value == 1 ? Projection::Equirect180 : Projection::Equirect360;
}

Stereo stereoFromInt(int value)
{
    return value == 1 ? Stereo::TopBottom : value == 2 ? Stereo::SideBySide : Stereo::Mono;
}

View viewFromInt(int value)
{
    return value >= 1 && value <= 4 ? View(value) : View::Merged;
}

const char *projectionName(Projection projection)
{
    return projection == Projection::Equirect180 ? "180" : "360";
}

const char *stereoName(Stereo stereo)
{
    switch (stereo) {
    case Stereo::TopBottom:
        return "top-bottom";
    case Stereo::SideBySide:
        return "side-by-side";
    case Stereo::Mono:
        break;
    }
    return "mono";
}

const char *viewName(View view)
{
    switch (view) {
    case View::LeftEye:
        return "left";
    case View::RightEye:
        return "right";
    case View::BothEyes:
        return "both";
    case View::Anaglyph:
        return "anaglyph";
    case View::Merged:
        break;
    }
    return "merged";
}

bool projectionFromName(const std::string &name, Projection *out)
{
    const std::string n = lowered(name);
    if (n == "360" || n == "equirect360" || n == "equirectangular") {
        *out = Projection::Equirect360;
        return true;
    }
    if (n == "180" || n == "vr180" || n == "equirect180") {
        *out = Projection::Equirect180;
        return true;
    }
    return false;
}

bool stereoFromName(const std::string &name, Stereo *out)
{
    const std::string n = lowered(name);
    if (n == "mono" || n == "2d" || n == "none") {
        *out = Stereo::Mono;
        return true;
    }
    if (n == "top-bottom" || n == "topbottom" || n == "over-under" || n == "tb") {
        *out = Stereo::TopBottom;
        return true;
    }
    if (n == "side-by-side" || n == "sidebyside" || n == "sbs" || n == "left-right") {
        *out = Stereo::SideBySide;
        return true;
    }
    return false;
}

bool viewFromName(const std::string &name, View *out)
{
    const std::string n = lowered(name);
    static const std::pair<const char *, View> names[] = {
        {"merged", View::Merged},  {"normal", View::Merged},    {"left", View::LeftEye},
        {"right", View::RightEye}, {"both", View::BothEyes},    {"both-eyes", View::BothEyes},
        {"anaglyph", View::Anaglyph}, {"red-cyan", View::Anaglyph}};
    for (const auto &[key, view] : names) {
        if (n == key) {
            *out = view;
            return true;
        }
    }
    return false;
}

EyeRect eyeRect(Stereo stereo, int eye, bool swapped)
{
    const int stored = (eye == 1) != swapped ? 1 : 0; // which half holds this eye
    switch (stereo) {
    case Stereo::TopBottom:
        return {0.0, stored == 0 ? 0.0 : 0.5, 1.0, 0.5};
    case Stereo::SideBySide:
        return {stored == 0 ? 0.0 : 0.5, 0.0, 0.5, 1.0};
    case Stereo::Mono:
        break;
    }
    return {};
}

int primaryEye(View view)
{
    return view == View::RightEye ? 1 : 0;
}

PanoramaUv panoramaUv(double dx, double dy, double dz, double headingDeg, Projection projection)
{
    double longitude = std::atan2(dx, dz) - headingDeg * kPi / 180.0;
    longitude -= 2.0 * kPi * std::floor((longitude + kPi) / (2.0 * kPi));
    const double len = std::max(std::sqrt(dx * dx + dy * dy + dz * dz), 1e-9);
    const double latitude = std::asin(std::clamp(-dy / len, -1.0, 1.0));
    PanoramaUv uv;
    uv.v = 0.5 - latitude / kPi;
    if (projection == Projection::Equirect180) {
        uv.u = 0.5 + longitude / kPi;
        uv.inside = std::abs(longitude) <= kPi * 0.5;
    } else {
        uv.u = 0.5 + longitude / (2.0 * kPi);
    }
    return uv;
}

int bothEyesColumn(double px, double canvasWidth, double *aimPx)
{
    const double half = canvasWidth * 0.5;
    if (px < half) {
        *aimPx = px + half * 0.5;
        return 0;
    }
    *aimPx = px - half * 0.5;
    return 1;
}

void eyePictureSize(Stereo stereo, double width, double height, double *eyeWidth, double *eyeHeight)
{
    *eyeWidth = stereo == Stereo::SideBySide ? width * 0.5 : width;
    *eyeHeight = stereo == Stereo::TopBottom ? height * 0.5 : height;
}

void guessFormat(double width, double height, Projection *projection, Stereo *stereo)
{
    *projection = Projection::Equirect360;
    *stereo = Stereo::Mono;
    if (width <= 0.0 || height <= 0.0)
        return;
    const double aspect = width / height;
    if (std::abs(aspect - 1.0) < 0.02)
        *stereo = Stereo::TopBottom;
    else if (std::abs(aspect - 4.0) < 0.08)
        *stereo = Stereo::SideBySide;
}

bool formatFromTags(double sphericalCoverage, const std::string &stereoType, Projection *projection,
                    Stereo *stereo)
{
    bool known = false;
    *projection = Projection::Equirect360;
    *stereo = Stereo::Mono;
    if (sphericalCoverage > 0.0) {
        *projection = sphericalCoverage < 0.75 ? Projection::Equirect180 : Projection::Equirect360;
        known = true;
    }
    const std::string t = lowered(stereoType);
    if (t == "side by side" || t == "sidebyside" || t == "side-by-side") {
        *stereo = Stereo::SideBySide;
        known = true;
    } else if (t == "top and bottom" || t == "topbottom" || t == "top-bottom") {
        *stereo = Stereo::TopBottom;
        known = true;
    } else if (t == "2d") {
        known = true;
    }
    return known;
}

} // namespace drift::sky
