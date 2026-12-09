#pragma once

#include <string>

// Dafin: 360°, 180° and VR (stereo) video as a sky (Clip::sky; docs/pilot-keyframe-camera.md,
// "360°, 180° and VR video"). Plain C++ with no Qt. Sky.h turns a canvas pixel into a view
// direction; this file turns that direction into a place on the picture for each format, and says
// which part of a stereo picture each eye is. GpuCompositor's sky shader is DAFIN_SKY_FORMAT_GLSL_BODY
// below; tests/tst_pilotflight.cpp compiles the same body as C++ and checks it against these.
//
// Directions are the world's (ClipTransform3d.h): +x right, +y down, +z ahead (away from the viewer).
namespace drift::sky {

// What the picture covers. Values are stored in projects; never renumber.
enum class Projection
{
    Equirect360 = 0, // the whole sphere, 2:1 per eye
    Equirect180 = 1, // the front half (VR180), 1:1 per eye; nothing is drawn behind
};

// How a stereo (VR) picture holds its two eyes. Values are stored in projects; never renumber.
enum class Stereo
{
    Mono = 0,
    TopBottom = 1,  // left eye on top (YouTube's and the Spherical Video V2 order)
    SideBySide = 2, // left eye on the left
};

// What is shown of a stereo picture. Values are stored in projects; never renumber.
enum class View
{
    Merged = 0,   // one normal picture, as a flat 360° player shows VR video (the left eye's)
    LeftEye = 1,
    RightEye = 2,
    BothEyes = 3, // the left eye's view on the left half of the frame and the right eye's on the right
    Anaglyph = 4, // red/cyan glasses: red from the left eye, green and blue from the right
};

Projection projectionFromInt(int value);
Stereo stereoFromInt(int value);
View viewFromInt(int value);
const char *projectionName(Projection projection); // "360", "180"
const char *stereoName(Stereo stereo);             // "mono", "top-bottom", "side-by-side"
const char *viewName(View view);                   // "merged", "left", "right", "both", "anaglyph"
bool projectionFromName(const std::string &name, Projection *out);
bool stereoFromName(const std::string &name, Stereo *out);
bool viewFromName(const std::string &name, View *out);

// A part of the texture, normalised 0..1, v down.
struct EyeRect
{
    double x = 0.0;
    double y = 0.0;
    double w = 1.0;
    double h = 1.0;
};

// Eye 0 is the left, 1 the right. `swapped` when the file stores the right eye first (the
// Stereo3D "invert" flag). Mono gives the whole picture for both.
EyeRect eyeRect(Stereo stereo, int eye, bool swapped);

// The eye `view` shows, for the single-eye views (Merged and LeftEye: 0; RightEye: 1). BothEyes and
// Anaglyph use both; this returns 0 for them.
int primaryEye(View view);

// Where a direction lands in one eye's picture: u across (0.5 straight ahead at +z after turning by
// `headingDeg`, increasing to the right), v down (0 at the zenith, 0.5 on the horizon, 1 at the
// nadir). For 180° pictures `inside` is false behind the viewer (more than 90° from the front).
struct PanoramaUv
{
    double u = 0.0;
    double v = 0.0;
    bool inside = true;
};
PanoramaUv panoramaUv(double dx, double dy, double dz, double headingDeg, Projection projection);

// For the BothEyes view: the eye a canvas column belongs to (0 left half, 1 right half), and the
// column the ray is aimed through, so each half shows the view centred on its own middle, as a
// headset's two screens do.
int bothEyesColumn(double px, double canvasWidth, double *aimPx);

// The picture's own size per eye, for a picture `width` x `height` stored with `stereo`.
void eyePictureSize(Stereo stereo, double width, double height, double *eyeWidth, double *eyeHeight);

// A best guess from the size alone, for a file without spherical tags: 2:1 is 360° mono, 1:1 is
// 360° top-bottom (two 2:1 eyes stacked), 4:1 is 360° side-by-side; anything else is 360° mono.
// A 2:1 file can also be VR180 side-by-side; only its tags can tell.
void guessFormat(double width, double height, Projection *projection, Stereo *stereo);

// From the container's tags as FFmpeg reports them: `sphericalCoverage` is the fraction of the full
// 360° width the equirectangular picture spans (1 for 360°, 0.5 for VR180; 0 when there is no
// spherical tag) and `stereoType` FFmpeg's AVStereo3DType name ("2D", "side by side", "top and
// bottom", ...; empty when none). False when the file says nothing usable.
bool formatFromTags(double sphericalCoverage, const std::string &stereoType, Projection *projection,
                    Stereo *stereo);

} // namespace drift::sky

// The sky shader's mapping, written once for GLSL and the native test (see CardBendGlsl.h for the
// rules this body follows). Angles in radians. dafinPanoramaUv returns (u, v, inside).
#define DAFIN_SKY_FORMAT_GLSL_BODY                                                                \
    vec3 dafinPanoramaUv(float dx, float dy, float dz, float heading, float projection)           \
    {                                                                                             \
        float longitude = atan(dx, dz) - heading;                                                 \
        longitude = longitude - 6.283185307179586 * floor((longitude + 3.141592653589793) / 6.283185307179586); \
        float len = max(sqrt(dx * dx + dy * dy + dz * dz), 0.000000001);                          \
        float latitude = asin(clamp(-dy / len, -1.0, 1.0));                                       \
        float v = 0.5 - latitude / 3.141592653589793;                                             \
        float u = 0.5 + longitude / 6.283185307179586;                                            \
        float inside = 1.0;                                                                       \
        if (projection > 0.5) {                                                                   \
            u = 0.5 + longitude / 3.141592653589793;                                              \
            if (abs(longitude) > 1.5707963267948966)                                              \
                inside = 0.0;                                                                     \
        }                                                                                         \
        return vec3(u, v, inside);                                                                \
    }                                                                                             \
    float dafinBothEyesAim(float px, float canvasWidth)                                           \
    {                                                                                             \
        float halfWidth = canvasWidth * 0.5;                                                      \
        return px < halfWidth ? px + halfWidth * 0.5 : px - halfWidth * 0.5;                      \
    }

#define DAFIN_SKY_FORMAT_STR2(...) #__VA_ARGS__
#define DAFIN_SKY_FORMAT_STR(...) DAFIN_SKY_FORMAT_STR2(__VA_ARGS__)

namespace drift::sky {
inline constexpr const char *kSkyFormatGlsl = DAFIN_SKY_FORMAT_STR(DAFIN_SKY_FORMAT_GLSL_BODY);
} // namespace drift::sky
