#pragma once

// Dafin: CardBend.h's bendCardPoint as GLSL, written once. The compositor pastes kCardBendGlsl into
// its bend vertex shader; tests/tst_pilotflight.cpp expands DAFIN_CARD_BEND_GLSL_BODY as C++ (float
// read as double, vec3 a small struct) and checks it against bendCardPoint, so the shader and the
// C++ cannot drift apart. Keep the body to what both languages read alike: scalar floats, vec3(...)
// built and returned, abs/max/sin/cos, no swizzles, no preprocessor lines, no out parameters.
//
// Angles are radians and already clamped by the caller (CardBend's clampBend / clampTwist).
#define DAFIN_CARD_BEND_GLSL_BODY                                                                 \
    float dafinSinc(float a)                                                                      \
    {                                                                                             \
        return abs(a) < 0.0001 ? 1.0 - a * a / 6.0 : sin(a) / a;                                  \
    }                                                                                             \
    float dafinVersinc(float a)                                                                   \
    {                                                                                             \
        return abs(a) < 0.0001 ? a * 0.5 - a * a * a / 24.0 : (1.0 - cos(a)) / a;                 \
    }                                                                                             \
    vec3 dafinBendCard(float x, float y, float hw, float hh, float bendH, float bendV, float twist) \
    {                                                                                             \
        float w = max(2.0 * hw, 0.000000001);                                                     \
        float h = max(2.0 * hh, 0.000000001);                                                     \
        float z = 0.0;                                                                            \
        float phi = bendH * x / w;                                                                \
        float nx = x * dafinSinc(phi) + z * sin(phi);                                             \
        z = -x * dafinVersinc(phi) + z * cos(phi);                                                \
        x = nx;                                                                                   \
        float al = twist * y / h;                                                                 \
        float tx = x * cos(al) - z * sin(al);                                                     \
        z = x * sin(al) + z * cos(al);                                                            \
        x = tx;                                                                                   \
        float psi = bendV * y / h;                                                                \
        float ny = y * dafinSinc(psi) + z * sin(psi);                                             \
        z = -y * dafinVersinc(psi) + z * cos(psi);                                                \
        y = ny;                                                                                   \
        return vec3(x, y, z);                                                                     \
    }

#define DAFIN_CARD_BEND_STR2(...) #__VA_ARGS__
#define DAFIN_CARD_BEND_STR(...) DAFIN_CARD_BEND_STR2(__VA_ARGS__)

namespace drift::bend {
inline constexpr const char *kCardBendGlsl = DAFIN_CARD_BEND_STR(DAFIN_CARD_BEND_GLSL_BODY);
} // namespace drift::bend
