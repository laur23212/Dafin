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

uniform float jaw; uniform float chin; uniform float definition; uniform float smolder;

void main() {
    vec4 orig = texture(u_currentTexture, v_texCoord);
    if (u_faceValid < 0.5) { fragColor = orig; return; }
    setupFace();
    vec2 out_ = toW(v_texCoord);

    // A sharper jaw: below the nose the sides of the face read from further out, more so toward
    // the chin, which turns a round jaw into a V. The chin reads from a little above, so it comes
    // down and forward.
    vec2 f = toFace(out_, F_eyeMid);
    float chinY = clamp(toFace(F_chin, F_eyeMid).y, 1.0, 2.6);
    float low = smoothstep(0.45, chinY * 0.95, f.y) * (1.0 - smoothstep(chinY + 0.1, chinY + 0.6, f.y));
    float band = smoothstep(0.25, 0.9, abs(f.x)) * (1.0 - smoothstep(1.35, 1.9, abs(f.x)));
    f.x *= 1.0 + 0.16 * jaw * low * band;
    float chinZone = exp(-pow((f.y - chinY) / 0.45, 2.0)) * (1.0 - smoothstep(0.2, 0.7, abs(f.x)));
    f.y -= 0.1 * chin * chinZone;

    // The smoulder: eyes narrowed a little, the lower lid coming up.
    for (int i = 0; i < 2; ++i) {
        vec2 e = toFace(fromFace(f, F_eyeMid), i == 0 ? F_eyeL : F_eyeR);
        float m = exp(-dot(e / vec2(0.32, 0.2), e / vec2(0.32, 0.2)));
        f += vec2(0.0, e.y * 0.35 * smolder * m * step(0.0, e.y));
    }
    vec3 col = srcW(fromFace(f, F_eyeMid)).rgb;

    // Definition: shadow under the cheekbones and along the underside of the jaw, a soft highlight
    // on the cheekbone above it. Laid on the output, so it follows the new jawline.
    vec2 o = toFace(out_, F_eyeMid);
    float sx = abs(o.x);
    float hollowLine = 0.55 + 0.45 * (1.2 - sx);   // runs from below the ear toward the mouth corner
    float hollow = exp(-pow((o.y - hollowLine) / 0.12, 2.0)) * smoothstep(0.45, 0.8, sx) * (1.0 - smoothstep(1.05, 1.3, sx));
    float jawEdge = (sx / 1.15) * (sx / 1.15) + pow((o.y - 0.35) / (chinY - 0.25), 2.0);
    float under = smoothstep(0.78, 0.98, jawEdge) * (1.0 - smoothstep(1.0, 1.15, jawEdge)) * step(0.6, o.y);
    float cheekbone = exp(-pow((o.y - hollowLine + 0.2) / 0.1, 2.0)) * smoothstep(0.5, 0.8, sx) * (1.0 - smoothstep(1.0, 1.2, sx));
    col *= 1.0 - definition * (0.14 * hollow + 0.22 * under);
    col += definition * 0.06 * cheekbone;
    fragColor = vec4(clamp(col, 0.0, 1.0), orig.a);
}
