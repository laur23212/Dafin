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

uniform float stretch; uniform float thickness; uniform float angle;

void main() {
    vec4 orig = texture(u_currentTexture, v_texCoord);
    if (u_faceValid < 0.5) { fragColor = orig; return; }
    setupFace();
    vec2 w = toW(v_texCoord);

    // The nose as it is: from the bridge between the eyes down to the tip.
    vec2 bridge = F_eyeMid + F_ey * F_s * 0.18;
    vec2 a0 = F_nose - bridge;
    float L0 = length(a0) / F_s;
    a0 = L0 > 0.05 ? normalize(a0) : F_ey;
    L0 = max(L0, 0.2);
    vec2 n0 = vec2(a0.y, -a0.x);

    // The long nose points along the face, tipped toward wherever the head is turned: a tip that
    // sits off the line between the eyes means a turned head, so a profile gets a sideways nose.
    float turn = clamp(toFace(F_nose, F_eyeMid).x * 4.0, -1.0, 1.0);
    float ang = radians(angle) + turn * 1.25;
    vec2 dir = a0 * cos(ang) + n0 * sin(ang);
    vec2 nrm = vec2(dir.y, -dir.x);
    float Ln = L0 + stretch;

    // Output nose: a tapered tube from the bridge to the new tip with a round end. Each point in it
    // reads from the same place along the real nose, so the real nose's skin, shading and nostrils
    // are what get stretched.
    float w0 = 0.19;
    vec2 d = (w - bridge) / F_s;
    float u = dot(d, dir), v = dot(d, nrm);
    if (u < -0.1) { fragColor = orig; return; }
    float tipW = w0 * 0.9 * thickness;
    float widthAt = mix(w0, tipW, smoothstep(0.0, Ln, u));
    float u0, v0, rr;
    if (u <= Ln) {
        u0 = max(u, 0.0) * L0 / Ln;
        v0 = v * w0 / widthAt;
        rr = abs(v) / widthAt;
    } else {
        vec2 rel = vec2(u - Ln, v) / tipW;
        u0 = L0 + rel.x * w0;
        v0 = rel.y * w0;
        rr = length(rel);
    }
    float m = (1.0 - smoothstep(0.82, 1.0, rr)) * smoothstep(-0.1, 0.15, u);
    if (m <= 0.0) { fragColor = orig; return; }
    vec3 nose = srcW(bridge + (a0 * u0 + n0 * v0) * F_s).rgb;

    // A rounder look than the flat stretch gives: darker toward the sides of the tube, and a soft
    // highlight down its ridge.
    float along = smoothstep(L0 * 0.6, Ln, u);
    nose *= 1.0 - 0.22 * along * pow(rr, 2.5);
    nose += 0.07 * along * exp(-pow((v / widthAt) + 0.3, 2.0) * 18.0);
    fragColor = vec4(mix(orig.rgb, clamp(nose, 0.0, 1.0), m), orig.a);
}
