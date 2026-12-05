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

uniform float featureSize; uniform float coverage; uniform float feather; uniform float customColor;
uniform vec3 fillColor;

// How far w sits inside an ellipse (radii r, face units) around c: 0 at the centre, 1 on the rim.
float ellipseT(vec2 w, vec2 c, vec2 r) { return length(toFace(w, c) / r); }

void main() {
    vec4 orig = texture(u_currentTexture, v_texCoord);
    if (u_faceValid < 0.5) { fragColor = orig; return; }
    setupFace();
    vec2 w = toW(v_texCoord);
    float soft = mix(0.04, 0.45, feather);

    // The face as an ellipse from forehead to chin, measured from the eyes so it follows the head.
    float chinY = clamp(toFace(F_chin, F_eyeMid).y, 1.0, 2.6);
    vec2 faceC = fromFace(vec2(0.0, chinY * 0.2), F_eyeMid);
    vec2 faceR = vec2(1.2, chinY * 0.8) * coverage;
    float tFace = ellipseT(w, faceC, faceR);
    float faceMask = 1.0 - smoothstep(1.0 - soft * 0.5, 1.0, tFace);

    // A smooth, featureless face: the skin's own average colour, read from the cheeks and forehead,
    // or a chosen colour. A little shading toward the rim keeps it from looking like a sticker.
    vec3 skin = vec3(0.0);
    skin += srcW(fromFace(vec2(-0.62, 0.75), F_eyeMid)).rgb;
    skin += srcW(fromFace(vec2(0.62, 0.75), F_eyeMid)).rgb;
    skin += srcW(fromFace(vec2(-0.5, 0.95), F_eyeMid)).rgb;
    skin += srcW(fromFace(vec2(0.5, 0.95), F_eyeMid)).rgb;
    skin += srcW(fromFace(vec2(0.0, -0.55), F_eyeMid)).rgb;
    skin += srcW(fromFace(vec2(-0.3, -0.5), F_eyeMid)).rgb;
    skin += srcW(fromFace(vec2(0.3, -0.5), F_eyeMid)).rgb;
    skin += srcW(fromFace(vec2(0.0, 0.3), F_eyeMid)).rgb;
    skin /= 8.0;
    vec3 base = customColor > 0.5 ? fillColor : skin;
    vec2 fl = toFace(w, faceC) / faceR;
    base *= 1.0 - 0.16 * smoothstep(0.35, 1.0, length(fl)) + 0.05 * (1.0 - smoothstep(0.0, 0.7, length(fl + vec2(0.25, 0.35))));
    vec3 col = mix(orig.rgb, base, faceMask);

    // Eyes and mouth pasted back, bigger, with soft edges. The eyes move apart as they grow so they
    // don't run into each other.
    float grow = max(featureSize, 1.0);
    vec2 eyeR = vec2(0.33, 0.21);
    for (int i = 0; i < 2; ++i) {
        vec2 eye = i == 0 ? F_eyeL : F_eyeR;
        vec2 at = F_eyeMid + (eye - F_eyeMid) * (1.0 + 0.32 * (grow - 1.0));
        float t = ellipseT(w, at, eyeR * grow);
        float m = (1.0 - smoothstep(1.0 - soft, 1.0, t)) * faceMask;
        vec2 from = eye + (w - at) / grow;
        col = mix(col, srcW(from).rgb, m);
    }
    vec2 mouthAt = F_mouth + F_ey * F_s * 0.12 * (grow - 1.0);
    float mw = clamp(length(F_mouthR - F_mouthL) / F_s, 0.4, 1.6);
    float tm = ellipseT(w, mouthAt, vec2(0.66 * mw, 0.27) * grow);
    float mm = (1.0 - smoothstep(1.0 - soft, 1.0, tm)) * faceMask;
    col = mix(col, srcW(F_mouth + (w - mouthAt) / grow).rgb, mm);

    fragColor = vec4(col, orig.a);
}
