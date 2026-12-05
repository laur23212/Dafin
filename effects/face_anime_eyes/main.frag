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

uniform float eyeSize; uniform float sparkle; uniform float blush; uniform float smallChin;
uniform float smallMouth; uniform vec3 blushColor;

float disc(vec2 p, vec2 c, float r, float px) { return 1.0 - smoothstep(r - px, r + px, length(p - c)); }

// A four-point twinkle, the star anime draws in an eye.
float star(vec2 p, float r) {
    p = abs(p) / r;
    return clamp(1.0 - (pow(p.x, 0.5) + pow(p.y, 0.5)), 0.0, 1.0);
}

void main() {
    vec4 orig = texture(u_currentTexture, v_texCoord);
    if (u_faceValid < 0.5) { fragColor = orig; return; }
    setupFace();
    vec2 out_ = toW(v_texCoord);
    vec2 w = out_;

    // A smaller, pointed chin and a small mouth: the lower face reads from further out (narrower)
    // and from below (shorter) the closer it is to the chin.
    vec2 f = toFace(w, F_eyeMid);
    float chinY = clamp(toFace(F_chin, F_eyeMid).y, 1.0, 2.6);
    float low = smoothstep(0.55, chinY, f.y) * (1.0 - smoothstep(chinY, chinY + 0.5, f.y));
    float side = 1.0 - smoothstep(0.8, 1.5, abs(f.x));
    f.x *= 1.0 + 0.28 * smallChin * low * side;
    f.y += 0.18 * smallChin * low * side * smoothstep(0.0, 1.0, f.y / chinY);
    w = fromFace(f, F_eyeMid);
    vec2 mr = vec2(0.45 * clamp(length(F_mouthR - F_mouthL) / F_s, 0.4, 1.6) + 0.15, 0.3);
    w = magnify(w, F_mouth, mr, -0.45 * smallMouth, 0.0);

    // Big eyes, taller than they are wide.
    vec2 er = vec2(0.42, 0.52);
    w = magnify(w, F_eyeL, er, eyeSize, 0.3);
    w = magnify(w, F_eyeR, er, eyeSize, 0.3);
    vec3 col = srcW(w).rgb;

    float px = facePx();
    for (int i = 0; i < 2; ++i) {
        vec2 eye = i == 0 ? F_eyeL : F_eyeR;
        vec2 p = toFace(out_, eye);
        float sc = 1.0 + 0.9 * eyeSize;
        // The catchlights: a big one up and to the side, a small one low on the other side, and a
        // star that twinkles.
        float tw = 0.75 + 0.25 * sin(u_time * 5.0 + float(i) * 1.7);
        float hl = disc(p, vec2(-0.045, -0.05) * sc, 0.042 * sc, px);
        hl = max(hl, disc(p, vec2(0.04, 0.035) * sc, 0.018 * sc, px));
        hl = max(hl, star(p - vec2(0.07, -0.07) * sc, 0.07 * sc * tw) * 0.9);
        col = mix(col, vec3(1.0), hl * sparkle);

        // Blush: a soft pink patch on each cheek with the three short strokes anime puts on it.
        vec2 cheek = toFace(out_, eye) - vec2((i == 0 ? -0.08 : 0.08), 0.62);
        float cheekPatch = exp(-dot(cheek / vec2(0.3, 0.13), cheek / vec2(0.3, 0.13)));
        vec2 sp = cheek * mat2(0.9, 0.44, -0.44, 0.9);
        float strokes = (1.0 - smoothstep(0.012, 0.012 + px * 2.0, abs(fract(sp.x / 0.09 + 0.5) - 0.5) * 0.09))
                      * (1.0 - smoothstep(0.06, 0.08, abs(sp.y))) * (1.0 - smoothstep(0.1, 0.14, abs(sp.x)));
        col = mix(col, col * blushColor * 1.15, 0.5 * cheekPatch * blush);
        col = mix(col, blushColor * 0.6, 0.55 * strokes * blush);
    }
    fragColor = vec4(clamp(col, 0.0, 1.0), orig.a);
}
