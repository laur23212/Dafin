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

uniform float jaw; uniform float chin; uniform float definition; uniform float smolder; uniform float brows;

// How much narrower the face reads at height y (face units, 0 = eye line), 0..1 of the jaw setting:
// a little at the temples, then rising to the full amount at the chin, which is what makes the V.
float narrowAt(float y, float chinY) {
    float temple = 0.06 * smoothstep(-0.9, 0.2, y);
    float vee = 0.30 * smoothstep(0.25, chinY * 0.92, y);
    return (temple + vee) * (1.0 - smoothstep(chinY + 0.25, chinY + 1.1, y));
}

void main() {
    vec4 orig = texture(u_currentTexture, v_texCoord);
    if (u_faceValid < 0.5) { fragColor = orig; return; }
    setupFace();
    vec2 out_ = toW(v_texCoord);

    vec2 f = toFace(out_, F_eyeMid);
    float chinY = clamp(toFace(F_chin, F_eyeMid).y, 1.2, 3.0);
    float mouthY = clamp(toFace(F_mouth, F_eyeMid).y, 0.6, chinY - 0.3);

    // Narrow face, sharp V jaw. Backwards warp: the output reads from further out sideways, so the
    // face edge moves in. The pull fades out with distance (1.3 -> 3.2 eye-units) so the background
    // is left alone, and its slope stays positive, so nothing folds over.
    float a = jaw * narrowAt(f.y, chinY);
    float ax = abs(f.x);
    f.x *= 1.0 + a * (1.0 - smoothstep(1.3, 3.2, ax));

    // Long, forward chin: below the mouth the picture slides down, only near the middle, so the
    // chin lengthens into a point instead of the whole lower face stretching.
    float chinMask = smoothstep(mouthY, chinY - 0.05, f.y) * (1.0 - smoothstep(chinY + 0.3, chinY + 1.2, f.y));
    float centre = 1.0 - smoothstep(0.25, 1.0, abs(f.x));
    f.y -= 0.34 * chin * chinMask * (0.35 + 0.65 * centre);

    // Hooded eyes: the upper lid comes down, the lower lid comes up.
    for (int i = 0; i < 2; ++i) {
        vec2 e = toFace(fromFace(f, F_eyeMid), i == 0 ? F_eyeL : F_eyeR);
        float up = exp(-dot((e - vec2(0.0, -0.14)) / vec2(0.42, 0.24), (e - vec2(0.0, -0.14)) / vec2(0.42, 0.24)));
        float lo = exp(-dot((e - vec2(0.0, 0.1)) / vec2(0.34, 0.16), (e - vec2(0.0, 0.1)) / vec2(0.34, 0.16)));
        f.y -= 0.26 * smolder * up * step(e.y, 0.0);   // content slides down over the eye
        f.y += 0.20 * smolder * lo * step(0.0, e.y);   // content slides up under it
    }

    vec2 w = fromFace(f, F_eyeMid);
    // A small pursed mouth, pulled in a touch with the jaw.
    w = magnify(w, F_mouth, vec2(0.62, 0.34), -0.16 * clamp(jaw, 0.0, 1.5) / 1.5 * (0.4 + 0.6 * chin), 0.0);
    vec3 col = srcW(w).rgb;

    // Definition, laid on the output so it follows the new jawline: cheek hollows, a shadow along
    // the jaw, a bright cheekbone, and a deep shadow under the brow ridge.
    vec2 o = toFace(out_, F_eyeMid);
    float sx = abs(o.x);
    float hw = 1.12 / (1.0 + jaw * narrowAt(o.y, chinY));          // half-width of the face at this height
    float inside = sx / hw;
    float hollowLine = 0.55 + 0.45 * (1.2 - sx);
    float hollow = exp(-pow((o.y - hollowLine) / 0.16, 2.0)) * smoothstep(0.35, 0.7, sx) * (1.0 - smoothstep(0.95, 1.2, sx));
    float edge = smoothstep(0.72, 0.97, inside) * (1.0 - smoothstep(0.99, 1.1, inside)) * smoothstep(0.35, 0.9, o.y) * (1.0 - smoothstep(chinY, chinY + 0.5, o.y));
    float cheekbone = exp(-pow((o.y - hollowLine + 0.22) / 0.11, 2.0)) * smoothstep(0.4, 0.75, sx) * (1.0 - smoothstep(0.95, 1.15, sx));
    float chinLight = exp(-dot((o - vec2(0.0, chinY - 0.28)) / vec2(0.3, 0.2), (o - vec2(0.0, chinY - 0.28)) / vec2(0.3, 0.2)));
    col *= 1.0 - definition * (0.32 * hollow + 0.42 * edge);
    col += definition * (0.10 * cheekbone + 0.06 * chinLight);

    // Heavy brows: thick dark strokes slanting down toward the nose, with a shadow under them.
    float browMask = 0.0, ridge = 0.0;
    for (int i = 0; i < 2; ++i) {
        vec2 e = toFace(out_, i == 0 ? F_eyeL : F_eyeR);
        float u = (i == 0 ? e.x : -e.x);                 // positive toward the nose
        float t = clamp((u + 0.46) / 0.88, 0.0, 1.0);    // 0 outer end .. 1 inner end
        float yb = mix(-0.46, -0.21, t) - 0.05 * sin(3.14159 * t);
        float half_ = mix(0.03, 0.07, smoothstep(0.0, 0.7, t)) * (1.0 - 0.45 * smoothstep(0.8, 1.0, t));
        float along = smoothstep(-0.48, -0.38, u) * (1.0 - smoothstep(0.38, 0.44, u));
        float d = abs(e.y - yb) - half_;
        browMask = max(browMask, along * (1.0 - smoothstep(0.0, 2.5 * facePx(), d)));
        ridge = max(ridge, along * exp(-pow((e.y - (yb + 0.16)) / 0.11, 2.0)));
    }
    col *= 1.0 - brows * 0.22 * ridge;
    col = mix(col, col * vec3(0.20, 0.16, 0.14), brows * browMask * 0.94);
    fragColor = vec4(clamp(col, 0.0, 1.0), orig.a);
}
