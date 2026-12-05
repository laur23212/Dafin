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

uniform float size; uniform float pulse; uniform vec3 heartColor; uniform float floating;

// Signed distance to a heart of height about 1 centred at the origin, point down (y down).
float heart(vec2 p) {
    p.y = -p.y + 0.5;
    p.x = abs(p.x);
    if (p.y + p.x > 1.0) return sqrt(dot(p - vec2(0.25, 0.75), p - vec2(0.25, 0.75))) - sqrt(2.0) / 4.0;
    vec2 a = p - vec2(0.0, 1.0);
    vec2 b = p - 0.5 * max(p.x + p.y, 0.0);
    return sqrt(min(dot(a, a), dot(b, b))) * sign(p.x - p.y);
}

vec3 drawHeart(vec3 col, vec2 p, float h, float px) {
    float d = heart(p / h) * h;
    float fill = 1.0 - smoothstep(-px, px, d);
    float outline = 1.0 - smoothstep(-px, px, d - h * 0.05);
    vec3 c = heartColor * (0.85 + 0.3 * smoothstep(0.4, -0.3, p.y / h));
    float shine = 1.0 - smoothstep(0.0, px * 2.0, length((p - vec2(-0.2, -0.2) * h) / vec2(1.0, 0.6)) - h * 0.1);
    col = mix(col, heartColor * 0.45, outline);
    col = mix(col, c, fill);
    return mix(col, vec3(1.0), shine * fill * 0.85);
}

void main() {
    vec4 orig = texture(u_currentTexture, v_texCoord);
    if (u_faceValid < 0.5) { fragColor = orig; return; }
    setupFace();
    vec2 w = toW(v_texCoord);
    vec3 col = orig.rgb;
    float px = facePx();

    float beat = 1.0 + pulse * 0.16 * pow(0.5 + 0.5 * sin(u_time * 7.5), 4.0);
    for (int i = 0; i < 2; ++i) {
        vec2 p = toFace(w, i == 0 ? F_eyeL : F_eyeR);
        col = drawHeart(col, p, 0.48 * size * beat, px);
    }

    // Little hearts drifting up around the head.
    if (floating > 0.5) {
        for (int i = 0; i < 6; ++i) {
            float fi = float(i);
            float phase = fract(u_time * 0.35 + fi * 0.37);
            float x = (fi < 3.0 ? -1.0 : 1.0) * (1.25 + 0.25 * hash12(vec2(fi, 3.1)))
                    + 0.12 * sin(u_time * 2.0 + fi * 2.0);
            vec2 p = toFace(w, F_eyeMid) - vec2(x, 1.2 - phase * 2.6);
            float h = (0.16 + 0.08 * hash12(vec2(fi, 7.7))) * size;
            vec3 withHeart = drawHeart(col, p, h, px);
            col = mix(col, withHeart, smoothstep(0.0, 0.15, phase) * (1.0 - smoothstep(0.75, 1.0, phase)));
        }
    }
    fragColor = vec4(clamp(col, 0.0, 1.0), orig.a);
}
