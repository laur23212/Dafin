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

uniform float eyeSize; uniform float frown; uniform float tremble; uniform float tears;
uniform vec3 tearColor;

float gauss(vec2 f, float sigma) { return exp(-dot(f, f) / (2.0 * sigma * sigma)); }

// One tear stream down the cheek below an eye, in face units around that eye. side is -1 for the
// image-left eye, +1 for the other, so both run outward. Returns coverage, and the shine in .y.
vec2 tearStream(vec2 p, float side) {
    float y = p.y - 0.16;
    if (y < -0.06 || y > 1.9) return vec2(0.0);
    float x = side * (0.14 + 0.07 * y) + 0.025 * sin(y * 7.0 - u_time * 3.0);
    float halfW = 0.06 + 0.025 * y + 0.012 * sin(y * 11.0 + u_time * 5.0);
    float d = abs(p.x - x) / halfW;
    float cover = 1.0 - smoothstep(0.75, 1.0, d);
    cover *= smoothstep(-0.06, 0.06, y) * (1.0 - smoothstep(1.55, 1.9, y));
    // Bright bands sliding down: the water is moving.
    float flow = pow(0.5 + 0.5 * sin(y * 16.0 - u_time * 9.0), 6.0);
    float shine = cover * (0.25 * flow + 0.45 * (1.0 - smoothstep(0.0, 0.3, abs(d + 0.4))));
    // A drop that gathers at the bottom of the stream and falls.
    float phase = fract(u_time * 0.7 + (side > 0.0 ? 0.45 : 0.0));
    vec2 dropC = vec2(side * (0.14 + 0.07 * 1.75), 1.75 + 0.16 + phase * 0.9);
    float dropR = 0.09 * (1.0 - 0.4 * phase);
    float drop = (1.0 - smoothstep(dropR * 0.8, dropR, length(p - dropC))) * (1.0 - phase);
    return vec2(max(cover, drop), max(shine, drop * 0.6));
}

void main() {
    vec4 orig = texture(u_currentTexture, v_texCoord);
    if (u_faceValid < 0.5) { fragColor = orig; return; }
    setupFace();
    vec2 out_ = toW(v_texCoord);
    vec2 w = out_;

    // A quivering, downturned mouth: the corners read from above (so they sag), the middle of the
    // upper lip from below (so it pushes up into a pout), and the whole mouth trembles.
    float quiver = tremble * (0.6 * sin(u_time * 38.0) + 0.4 * sin(u_time * 57.0 + 2.0));
    float wl = gauss(toFace(w, F_mouthL), 0.22);
    float wr = gauss(toFace(w, F_mouthR), 0.22);
    float wc = gauss(toFace(w, F_mouth - F_ey * F_s * 0.06), 0.2);
    float wm = gauss(toFace(w, F_mouth) * vec2(0.6, 1.0), 0.35);
    w -= F_ey * F_s * 0.16 * frown * (wl + wr);
    w += F_ey * F_s * 0.06 * frown * wc;
    w += (F_ex * 0.012 + F_ey * 0.008) * F_s * quiver * wm;

    // Big, watery eyes.
    w = magnify(w, F_eyeL, vec2(0.45), eyeSize, 0.25);
    w = magnify(w, F_eyeR, vec2(0.45), eyeSize, 0.25);
    vec3 col = srcW(w).rgb;

    if (tears > 0.001) {
        // A glassy pool along each lower lid, then a stream from its outer end.
        for (int i = 0; i < 2; ++i) {
            float side = i == 0 ? -1.0 : 1.0;
            vec2 eye = i == 0 ? F_eyeL : F_eyeR;
            vec2 p = toFace(out_, eye);
            float lidR = 0.22 * (1.0 + 0.6 * eyeSize);
            float pool = (1.0 - smoothstep(0.75, 1.0, length((p - vec2(0.0, 0.11)) / vec2(lidR, 0.07))))
                       * step(0.06, p.y);
            vec2 st = tearStream(p, side);
            float a = max(pool, st.x) * tears;
            // Cartoon water: the tear colour over the skin, a darker rim, a white shine.
            vec3 water = mix(col, tearColor, 0.7) + 0.06;
            col = mix(col, water, 0.85 * a);
            float rim = smoothstep(0.05, 0.4, a) * (1.0 - smoothstep(0.4, 0.95, a));
            col = mix(col, tearColor * 0.4, rim * 0.5 * tears);
            col = mix(col, vec3(1.0), clamp(st.y + pool * 0.3, 0.0, 1.0) * 0.7 * tears);
        }
    }
    fragColor = vec4(clamp(col, 0.0, 1.0), orig.a);
}
