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

uniform float lipstick; uniform vec3 lipColor;
uniform float eyeshadow; uniform vec3 shadowColor;
uniform float eyeliner; uniform float wing;
uniform float blush; uniform vec3 blushColor;
uniform float u_faceHasContours;
uniform vec2 u_faceLipOuter[20]; uniform vec2 u_faceLipInner[20];

float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

// Colour that keeps the skin's own light and shade: the tint takes the pixel's brightness.
vec3 tint(vec3 src, vec3 color, float strength) {
    vec3 t = color * (luma(src) / max(luma(color), 0.05));
    t = mix(t, src * color * 1.8, 0.35);
    return mix(src, clamp(t, 0.0, 1.0), strength);
}

// Signed distance (face units, negative inside) to a closed contour from the tracker.
float polyDist(vec2 w, bool outer) {
    float d = 1e3; bool inside = false;
    for (int i = 0; i < 20; ++i) {
        int j = i == 0 ? 19 : i - 1;
        vec2 a = toFace(toW(outer ? u_faceLipOuter[i] : u_faceLipInner[i]), F_mouth);
        vec2 b = toFace(toW(outer ? u_faceLipOuter[j] : u_faceLipInner[j]), F_mouth);
        vec2 p = toFace(w, F_mouth);
        vec2 ab = b - a;
        float t = clamp(dot(p - a, ab) / max(dot(ab, ab), 1e-8), 0.0, 1.0);
        d = min(d, length(p - a - ab * t));
        if (((a.y > p.y) != (b.y > p.y)) && (p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x)) inside = !inside;
    }
    return inside ? -d : d;
}

// The upper lid as a curve across the eye, in face units around the eye centre: y = -0.11 at the
// middle, meeting the corners at x = +-0.3. Returns distance to it (x clamped to the eye).
float lidDist(vec2 p, out float along) {
    along = clamp(p.x / 0.3, -1.0, 1.0);
    float y = -0.11 * (1.0 - along * along) - 0.005;
    return length(p - vec2(along * 0.3, y));
}

void main() {
    vec4 orig = texture(u_currentTexture, v_texCoord);
    if (u_faceValid < 0.5) { fragColor = orig; return; }
    setupFace();
    vec2 w = toW(v_texCoord);
    vec3 col = orig.rgb;
    float px = facePx();

    // Blush: low on the cheekbones, toward the ears.
    for (int i = 0; i < 2; ++i) {
        vec2 eye = i == 0 ? F_eyeL : F_eyeR;
        vec2 c = toFace(w, eye) - vec2(i == 0 ? -0.12 : 0.12, 0.6);
        float m = exp(-dot(c / vec2(0.32, 0.18), c / vec2(0.32, 0.18)));
        col = tint(col, blushColor, 0.45 * m * blush);
    }

    // Eyes: shadow on the lid up toward the brow, then a liner along the lash line with a wing.
    for (int i = 0; i < 2; ++i) {
        vec2 eye = i == 0 ? F_eyeL : F_eyeR;
        vec2 p = toFace(w, eye);
        p.x *= i == 0 ? -1.0 : 1.0;  // +x points away from the nose for both eyes
        float lidY = -0.11 * (1.0 - clamp(p.x / 0.3, -1.0, 1.0) * clamp(p.x / 0.3, -1.0, 1.0));
        vec2 sh = (p - vec2(0.03, -0.14)) / vec2(0.4, 0.17);
        float shadowM = exp(-dot(sh, sh) * 1.6) * smoothstep(0.0, 0.05, lidY - p.y + 0.02);
        col = tint(col, shadowColor, 0.7 * shadowM * eyeshadow);

        float along;
        float d = lidDist(p, along);
        float thick = 0.018 + 0.02 * smoothstep(-0.2, 1.0, along);
        float liner = 1.0 - smoothstep(thick - px, thick + px, d);
        // The wing: a tapering flick from the outer corner, out and up.
        vec2 q = p - vec2(0.29, -0.01);
        vec2 dir = normalize(vec2(1.0, -0.55));
        float t = clamp(dot(q, dir) / (0.2 * wing + 1e-4), 0.0, 1.0);
        float wd = length(q - dir * t * 0.2 * wing) - 0.028 * (1.0 - t);
        liner = max(liner, (1.0 - smoothstep(-px, px, wd)) * step(0.001, wing));
        col = mix(col, vec3(0.03, 0.025, 0.03), liner * eyeliner);
    }

    // Lips: the tracked lip outline when there is one (minus the opening), otherwise an ellipse
    // between the mouth corners.
    float lipM;
    if (u_faceHasContours > 0.5) {
        float dOut = polyDist(w, true);
        float dIn = polyDist(w, false);
        lipM = (1.0 - smoothstep(-0.015, 0.02, dOut)) * smoothstep(-0.01, 0.02, dIn);
    } else {
        float mw = length(F_mouthR - F_mouthL) / F_s;
        vec2 m = toFace(w, F_mouth) / vec2(0.55 * mw, 0.16);
        lipM = 1.0 - smoothstep(0.75, 1.0, length(m));
        lipM *= smoothstep(0.08, 0.3, abs(m.y));
    }
    vec3 lip = tint(col, lipColor, 0.85);
    col = mix(col, lip, lipM * lipstick);

    fragColor = vec4(clamp(col, 0.0, 1.0), orig.a);
}
