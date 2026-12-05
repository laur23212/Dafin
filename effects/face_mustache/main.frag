#version 330 core
// ---- face prelude: tools/face-effects/prelude.glsl, kept in step by sync_prelude.py ----
in vec2 v_texCoord; out vec4 fragColor;
uniform sampler2D u_currentTexture; uniform vec2 u_resolution; uniform float u_time;
uniform float u_faceValid;
uniform float u_faceLeftEyeX; uniform float u_faceLeftEyeY;
uniform float u_faceRightEyeX; uniform float u_faceRightEyeY;
uniform float u_faceNoseX; uniform float u_faceNoseY;
uniform float u_faceMouthX; uniform float u_faceMouthY;
uniform float u_faceMouthLeftX; uniform float u_faceMouthLeftY;
uniform float u_faceMouthRightX; uniform float u_faceMouthRightY;
uniform float u_faceChinX; uniform float u_faceChinY;

// Anchors arrive in uv (y down). Lengths work in width-normalized space, uv with y scaled by the
// frame's aspect, so a circle stays round. Every effect then works in the face's own frame: ex runs
// across the face from the image-left eye to the other, ey runs down it toward the mouth, and the
// unit is the distance between the eyes. That frame follows a tilted head, keeps sizes right for a
// face near or far, and does not care which eye the tracker calls "left".
float g_aspect;
vec2 F_eyeL, F_eyeR, F_eyeMid, F_nose, F_mouth, F_mouthL, F_mouthR, F_chin;
vec2 F_ex, F_ey;
float F_s;

vec2 toW(vec2 uv) { return vec2(uv.x, uv.y * g_aspect); }
vec2 toUV(vec2 w) { return vec2(w.x, w.y / g_aspect); }
vec4 srcW(vec2 w) { return texture(u_currentTexture, clamp(toUV(w), 0.0, 1.0)); }

void setupFace() {
    g_aspect = u_resolution.y / max(u_resolution.x, 1.0);
    vec2 a = toW(vec2(u_faceLeftEyeX, u_faceLeftEyeY));
    vec2 b = toW(vec2(u_faceRightEyeX, u_faceRightEyeY));
    F_eyeL = a.x <= b.x ? a : b;
    F_eyeR = a.x <= b.x ? b : a;
    F_eyeMid = (F_eyeL + F_eyeR) * 0.5;
    F_nose = toW(vec2(u_faceNoseX, u_faceNoseY));
    F_mouth = toW(vec2(u_faceMouthX, u_faceMouthY));
    vec2 ml = toW(vec2(u_faceMouthLeftX, u_faceMouthLeftY));
    vec2 mr = toW(vec2(u_faceMouthRightX, u_faceMouthRightY));
    F_chin = toW(vec2(u_faceChinX, u_faceChinY));
    F_s = max(length(F_eyeR - F_eyeL), 1e-4);
    vec2 across = (F_eyeR - F_eyeL) / F_s;
    F_ey = vec2(-across.y, across.x);
    if (dot(F_mouth - F_eyeMid, F_ey) < 0.0) F_ey = -F_ey;
    F_ex = vec2(F_ey.y, -F_ey.x);
    bool swapMouth = dot(mr - ml, F_ex) < 0.0;
    F_mouthL = swapMouth ? mr : ml;
    F_mouthR = swapMouth ? ml : mr;
}

// Width-normalized point <-> face frame around an origin, in eye-distance units.
vec2 toFace(vec2 w, vec2 origin) { vec2 d = w - origin; return vec2(dot(d, F_ex), dot(d, F_ey)) / F_s; }
vec2 fromFace(vec2 f, vec2 origin) { return origin + (F_ex * f.x + F_ey * f.y) * F_s; }

// One pixel, in face units: edges drawn this wide stay crisp at any size.
float facePx() { return 1.0 / (max(u_resolution.x, 1.0) * F_s); }

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
float noise12(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x),
               mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}

// Radial magnify around c, measured in an ellipse of radii r (face units, along ex/ey). Runs
// backwards like every warp here: returns where to read for the pixel at w. Inside the core
// (0..1 of the radius) everything reads 1/(1+amount) as far out, so a feature grows evenly; between
// the core and the rim it eases back to 1. g(t) = t(k + (1-k)h(t)) with h rising from 0 to 1 keeps a
// positive slope whenever k > 0 grows (h and h' are never negative), so the warp never folds over
// itself; shrinking (amount < 0) is limited to -0.5, where that still holds.
vec2 magnify(vec2 w, vec2 c, vec2 r, float amount, float core) {
    vec2 f = toFace(w, c) / r;
    float t = length(f);
    if (t >= 1.0 || t < 1e-6) return w;
    float k = 1.0 / (1.0 + max(amount, -0.5));
    float h = amount >= 0.0 ? smoothstep(core, 1.0, t) : t * t * (3.0 - 2.0 * t);
    float g = t * (k + (1.0 - k) * h);
    return fromFace(f / t * g * r, c);
}
// ---- end face prelude ----

uniform float style; uniform vec3 hairColor; uniform float opacity; uniform float size;
uniform float raise;

// Each style is one half (the image-right side) as a chain of points (x, y, radius) in face units
// around the mouth centre, y down. The other side is its mirror. The beard styles add a second
// chain down the chin. Distance to the chain, minus its radius there, is the shape.
const vec3 PENCIL[8] = vec3[8](vec3(0.04, -0.22, 0.022), vec3(0.2, -0.22, 0.026), vec3(0.36, -0.19, 0.022),
    vec3(0.48, -0.14, 0.012), vec3(0.48, -0.14, 0.012), vec3(0.48, -0.14, 0.012), vec3(0.48, -0.14, 0.012),
    vec3(0.48, -0.14, 0.012));
const vec3 CHEVRON[8] = vec3[8](vec3(0.0, -0.27, 0.085), vec3(0.16, -0.26, 0.1), vec3(0.32, -0.21, 0.095),
    vec3(0.45, -0.13, 0.075), vec3(0.53, -0.04, 0.045), vec3(0.55, 0.0, 0.03), vec3(0.55, 0.0, 0.03),
    vec3(0.55, 0.0, 0.03));
const vec3 HANDLEBAR[8] = vec3[8](vec3(0.0, -0.25, 0.06), vec3(0.18, -0.24, 0.075), vec3(0.36, -0.21, 0.062),
    vec3(0.52, -0.21, 0.046), vec3(0.66, -0.27, 0.033), vec3(0.71, -0.37, 0.025), vec3(0.65, -0.44, 0.017),
    vec3(0.58, -0.41, 0.01));
const vec3 GOATEE[8] = vec3[8](vec3(0.0, -0.25, 0.06), vec3(0.18, -0.24, 0.07), vec3(0.34, -0.2, 0.06),
    vec3(0.46, -0.11, 0.042), vec3(0.5, 0.02, 0.028), vec3(0.5, 0.02, 0.028), vec3(0.5, 0.02, 0.028),
    vec3(0.5, 0.02, 0.028));
const vec3 HORSESHOE[8] = vec3[8](vec3(0.0, -0.26, 0.07), vec3(0.2, -0.25, 0.08), vec3(0.42, -0.17, 0.07),
    vec3(0.52, 0.0, 0.06), vec3(0.54, 0.24, 0.055), vec3(0.53, 0.47, 0.045), vec3(0.52, 0.55, 0.03),
    vec3(0.52, 0.55, 0.03));
const vec3 CHIN[4] = vec3[4](vec3(0.0, 0.21, 0.07), vec3(0.05, 0.34, 0.11), vec3(0.0, 0.52, 0.12),
    vec3(0.0, 0.64, 0.07));

vec3 chainPoint(int s, int i) {
    if (s == 0) return HANDLEBAR[i];
    if (s == 1) return CHEVRON[i];
    if (s == 2) return PENCIL[i];
    if (s == 3) return GOATEE[i];
    return HORSESHOE[i];
}

// Signed distance to a capsule whose radius runs from ra to rb, and how far along it p projects.
float taper(vec2 p, vec3 a, vec3 b) {
    vec2 ab = b.xy - a.xy;
    float t = clamp(dot(p - a.xy, ab) / max(dot(ab, ab), 1e-8), 0.0, 1.0);
    return length(p - a.xy - ab * t) - mix(a.z, b.z, t);
}

float shape(vec2 p, int s) {
    vec2 q = vec2(abs(p.x), p.y);
    float d = 1e3;
    for (int i = 0; i < 7; ++i) d = min(d, taper(q, chainPoint(s, i), chainPoint(s, i + 1)));
    if (s == 3) for (int i = 0; i < 3; ++i) d = min(d, taper(q, CHIN[i], CHIN[i + 1]));
    return d;
}

void main() {
    vec4 orig = texture(u_currentTexture, v_texCoord);
    if (u_faceValid < 0.5) { fragColor = orig; return; }
    setupFace();
    int s = int(style + 0.5);
    vec2 w = toW(v_texCoord);

    // Fitted to this face: as wide as the mouth, as tall as the gap between nose and lip.
    float mw = clamp(length(F_mouthR - F_mouthL) / F_s / 0.9, 0.7, 1.4);
    float nm = clamp(-toFace(F_nose, F_mouth).y / 0.5, 0.6, 1.5);
    vec2 k = vec2(mw, nm) * size;
    vec2 p = toFace(w, F_mouth) / k - vec2(0.0, raise);
    if (abs(p.x) > 1.0 || p.y < -0.8 || p.y > 1.0) { fragColor = orig; return; }

    float px = facePx() / min(k.x, k.y);
    float fuzz = (noise12(p * 140.0) - 0.5) * 0.018 + (noise12(p * 45.0) - 0.5) * 0.012;
    float d = shape(p, s) + fuzz;
    float a = (1.0 - smoothstep(-px, px, d)) * opacity;

    // A soft shadow on the skin just below, so it sits on the face rather than floating over it.
    float shadow = (1.0 - smoothstep(-0.02, 0.06, shape(p - vec2(0.0, 0.035), s))) * 0.35 * opacity;
    vec3 col = orig.rgb * (1.0 - shadow);

    // Hair: strands combed down and outward, lighter along the top where the light catches them.
    float side = p.x < 0.0 ? -1.0 : 1.0;
    vec2 along = normalize(vec2(0.55 * side, 1.0));
    vec2 across = vec2(along.y, -along.x);
    float strands = noise12(vec2(dot(p, across) * 160.0, dot(p, along) * 9.0));
    float depth = clamp(-d / 0.08, 0.0, 1.0);
    vec3 hair = hairColor * (0.55 + 0.6 * strands) * (0.8 + 0.35 * depth);
    hair += 0.08 * smoothstep(0.6, 1.0, strands) * (1.0 - smoothstep(-0.32, -0.15, p.y));
    col = mix(col, clamp(hair, 0.0, 1.0), a);
    fragColor = vec4(col, orig.a);
}
