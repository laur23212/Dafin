#version 330 core
// Dafin Motion Pack transition. Pure function of (from, to, u_progress, parameters).
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_fromTexture;   // outgoing clip layer (straight alpha)
uniform sampler2D u_toTexture;     // incoming clip layer (straight alpha)
uniform vec2 u_resolution;
uniform float u_progress;          // 0..1 across the transition window

const float PI = 3.14159265;
const float TAU = 6.28318531;

float hash21(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
vec2 hash22(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}
float vnoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}
float fbm(vec2 p) {
    float v = 0.0;
    float amp = 0.5;
    for (int i = 0; i < 4; ++i) {
        v += amp * vnoise(p);
        p = mat2(1.6, 1.2, -1.2, 1.6) * p + 7.3;
        amp *= 0.5;
    }
    return v;
}
float aspectRatio() { return u_resolution.x / max(u_resolution.y, 1.0); }
// Centred, aspect-correct coordinates: y in [-0.5, 0.5], x scaled by the aspect.
vec2 toCentered(vec2 uv) { return (uv - 0.5) * vec2(aspectRatio(), 1.0); }
vec2 fromCentered(vec2 q) { return q / vec2(aspectRatio(), 1.0) + 0.5; }
vec2 mirrorUv(vec2 uv) { return 1.0 - abs(1.0 - mod(uv, 2.0)); }
vec4 sampleA(vec2 uv) { return texture(u_fromTexture, mirrorUv(uv)); }
vec4 sampleB(vec2 uv) { return texture(u_toTexture, mirrorUv(uv)); }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
mat2 rot2(float a) { float c = cos(a), s = sin(a); return mat2(c, s, -s, c); }
float easeInOut(float t) { t = clamp(t, 0.0, 1.0); return t < 0.5 ? 4.0 * t * t * t : 1.0 - pow(-2.0 * t + 2.0, 3.0) * 0.5; }
float easeOut(float t) { t = clamp(t, 0.0, 1.0); return 1.0 - pow(1.0 - t, 3.0); }
float easeIn(float t) { t = clamp(t, 0.0, 1.0); return t * t * t; }
// 0 -> 1 -> 0 bell across the transition.
float bell(float p) { return sin(clamp(p, 0.0, 1.0) * PI); }
// Antialiased step on a signed distance (inside where d < 0).
float aaFixed(float d) { float w = 1.2 / max(u_resolution.y, 1.0); return 1.0 - smoothstep(-w, w, d); }
float aaInside(float d) { float w = max(fwidth(d), 1e-5); return 1.0 - smoothstep(-w, w, d); }

// Straight-alpha mixing and source-over.
vec4 straightMix(vec4 a, vec4 b, float t) {
    float alpha = mix(a.a, b.a, t);
    vec3 rgb = mix(a.rgb * a.a, b.rgb * b.a, t);
    return vec4(alpha > 1e-6 ? rgb / alpha : vec3(0.0), alpha);
}
vec4 over(vec4 top, vec4 bot) {
    float oa = top.a + bot.a * (1.0 - top.a);
    if (oa <= 1e-6) return vec4(0.0);
    return vec4((top.rgb * top.a + bot.rgb * bot.a * (1.0 - top.a)) / oa, oa);
}

// The "Fill" choice shared by the pattern transitions:
//   0 Colours      - the layer is the flat colour picked in the inspector
//   1 Clip tinted  - the incoming clip shows through the layer, toned with that colour
//   2 Clip         - the incoming clip itself, each layer slightly brighter or darker
// `shade` (-1..1) separates stacked layers in the clip modes.
vec4 layerFill(float mode, vec3 col, vec2 uv, float shade) {
    if (mode < 0.5) return vec4(col, 1.0);
    vec4 v = sampleB(uv);
    if (mode < 1.5) {
        float l = luma(v.rgb);
        vec3 toned = col * (0.3 + 1.1 * l) + 0.08 * shade;
        return vec4(clamp(mix(v.rgb, toned, 0.72), 0.0, 1.0), max(v.a, 0.0));
        return vec4(clamp(mix(v.rgb, toned, 0.62), 0.0, 1.0), max(v.a, 0.0));
    }
    return vec4(clamp(v.rgb * (1.0 + 0.32 * shade) + 0.04 * shade, 0.0, 1.0), v.a);
}

// Cartoon-liquid droplets scattered on a jittered grid: returns a signed distance (< 0 inside)
// in units of the grid cell. `amount` 0..1 decides how many cells hold a drop; `stretch`
// elongates them along `dir` like flying spray.
float droplets(vec2 q, float cells, float seed, float amount, vec2 dir, float stretch) {
    vec2 g = q * cells;
    vec2 id = floor(g);
    float best = 1e3;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 c = id + vec2(float(x), float(y));
            float h = hash21(c + seed);
            if (h > amount) continue;
            vec2 o = hash22(c + seed * 1.7) * 0.8 + 0.1;
            vec2 d = g - (c + o);
            float along = dot(d, dir);
            vec2 dd = vec2(along / (1.0 + stretch), dot(d, vec2(-dir.y, dir.x)));
            float r = 0.12 + 0.22 * hash21(c * 1.3 + seed);
            best = min(best, length(dd) - r);
        }
    }
    return best / cells;
}

uniform vec3 color1;
uniform vec3 color2;
uniform vec3 color3;
uniform float fill;
uniform float starSharpness;

// Four-beat motion-graphics sequence: a curved swoosh in colour 1, chased by colour 2, a dot
// of colour 3 that swells into a rounded card, which then splits open from a four-point star
// onto the incoming clip.
void main() {
    float p = clamp(u_progress, 0.0, 1.0);
    vec2 uv = v_texCoord;
    vec2 q = toCentered(uv);
    float asp = aspectRatio();
    vec4 outc = texture(u_fromTexture, uv);
    // Beats 1 and 2: curved sweeps from the left; the edge bows like an exponential swoosh.
    for (int i = 0; i < 2; ++i) {
        float k = float(i);
        float t = easeInOut(clamp((p - k * 0.1) / 0.32, 0.0, 1.0));
        float edgeX = mix(-0.15, 1.35, t);
        float bow = 0.55 * (1.0 - t * 0.6) * pow(1.0 - uv.y, 2.2);
        float d = (uv.x - edgeX + bow) * asp;
        float m = aaInside(d);
        vec4 c = layerFill(fill, i == 0 ? color1 : color2, uv, i == 0 ? -0.5 : 0.4);
        outc = straightMix(outc, c, m);
    }
    // Beat 3: dot pops in (overshoot) and grows into a squircle that fills the frame.
    float t3 = clamp((p - 0.36) / 0.26, 0.0, 1.0);
    if (t3 > 0.0) {
        float pop = easeOut(t3);
        float over = 1.0 + 0.12 * sin(t3 * PI) * (1.0 - t3);
        vec2 hs = mix(vec2(0.07), vec2(asp * 0.5 + 0.05, 0.55), pow(pop, 1.6)) * over;
        float rad = mix(0.07, 0.06, pop);
        vec2 dd = abs(q) - hs + rad;
        float d = length(max(dd, 0.0)) + min(max(dd.x, dd.y), 0.0) - rad;
        // The card bulges slightly while it grows.
        d -= 0.02 * sin(t3 * PI) * (1.0 - abs(q.y) * 2.0);
        vec4 c = layerFill(fill, color3, uv, 0.9);
        outc = straightMix(outc, c, aaInside(d));
    }
    // Beat 4: a four-point star (astroid) tears open from the centre.
    float t4 = clamp((p - 0.6) / 0.38, 0.0, 1.0);
    if (t4 > 0.0) {
        float g = easeIn(t4) * 0.4 + easeInOut(t4) * 0.6;
        float R = mix(0.0, asp * 1.6, g);
        float e = mix(2.0 / 3.0, 1.0, clamp(1.0 - starSharpness, 0.0, 1.0) * 0.0 + g * (1.0 - starSharpness));
        vec2 a = abs(q) / max(R, 1e-4);
        float d = (pow(a.x, e) + pow(a.y * 1.15, e)) - 1.0;
        d *= R * 0.6;
        // Seam: a hairline split runs vertically before the star opens.
        float seam = aaInside(abs(q.x) - 0.003) * smoothstep(0.0, 0.1, t4) * (1.0 - smoothstep(0.1, 0.4, t4)) * step(abs(q.y), 0.5 * smoothstep(0.0, 0.15, t4));
        float m = max(aaInside(d), seam);
        outc = straightMix(outc, texture(u_toTexture, uv), m);
    }
    if (p >= 1.0) outc = texture(u_toTexture, uv);
    fragColor = outc;
}
