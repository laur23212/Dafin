#version 330 core
// Dafin Motion Pack transition. Pure function of (from, to, u_progress, parameters).
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_fromTexture;   // outgoing clip layer (straight alpha)
uniform sampler2D u_toTexture;     // incoming clip layer (straight alpha)
uniform vec2 u_resolution;
uniform float u_progress;          // 0..1 across the transition window
// The animation below moves only while u_progress is between 0.18 and 0.96; stretch that span
// over the whole transition so it neither holds still at the start nor finishes early.
float dfnProgress() { return mix(0.18, 0.96, clamp(u_progress, 0.0, 1.0)); }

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

uniform vec3 inkColor;
uniform float fill;
uniform float turns;
uniform float roughness;
uniform float spin;   // 0 clockwise, 1 counter-clockwise

// A brush stroke enters from below, wraps around the frame and spirals shut on the centre.
// The uncovered hole is bounded by an Archimedean spiral that shrinks as progress runs.
void main() {
    float p = clamp(dfnProgress(), 0.0, 1.0);
    vec2 uv = v_texCoord;
    vec2 q = toCentered(uv);
    float dir = spin > 0.5 ? -1.0 : 1.0;
    float r = length(q);
    float ang = atan(q.y, q.x * dir);
    float reach = length(vec2(aspectRatio(), 1.0)) * 0.5 + 0.08;
    float t = mix(p, easeInOut(p), 0.5);
    float phase = fract((ang + PI * 0.5) / TAU + t * turns);
    // The spiral boundary: inner radius steps down by `pitch` every turn.
    float pitch = reach * 0.55;
    float base = mix(reach + 0.02, -pitch * 1.05, t);
    float boundary = base + phase * pitch;
    // Brush texture: streaky noise stretched along the stroke direction.
    vec2 polar = vec2(ang * 3.0 + t * 5.0, r * 18.0);
    float streak = fbm(vec2(polar.x * 0.6, polar.y)) - 0.5;
    float rough = roughness * (0.06 * streak + 0.02 * (vnoise(q * 60.0) - 0.5));
    float d = boundary - r + rough;   // > 0: still the outgoing clip
    float inked = aaInside(d);
    // A thin leading wisp curls ahead of the main stroke.
    float wispR = boundary - pitch * 0.18;
    float wisp = aaInside(abs(r - wispR) - 0.012 * (0.4 + streak + 0.5)) * smoothstep(0.05, 0.5, phase) * (1.0 - inked);
    // Droplets sprayed just ahead of the stroke edge.
    vec2 cell = floor(q * 26.0);
    vec2 jit = hash22(cell) - 0.5;
    float drop = aaInside(length(fract(q * 26.0) - 0.5 - jit * 0.5) - 0.18 * step(0.9, hash21(cell + 3.1)));
    drop *= smoothstep(0.1, 0.0, -d) * smoothstep(-0.1, 0.02, -d) * step(d, 0.0) * 0.0 + drop * smoothstep(0.06, 0.0, d) * step(0.0, d);
    float cover = clamp(inked + wisp + drop, 0.0, 1.0);
    vec4 a = texture(u_fromTexture, uv);
    vec4 b = texture(u_toTexture, uv);
    vec4 ink;
    if (fill < 0.5) {
        // Flat ink with a wet sheen, which melts into the incoming clip over the last quarter.
        float sheen = 0.08 * smoothstep(0.2, 0.9, fbm(vec2(polar.x * 0.4, polar.y * 0.3)));
        ink = vec4(inkColor + sheen, 1.0);
        ink = straightMix(ink, b, smoothstep(0.7, 1.0, p));
    } else {
        ink = layerFill(fill, inkColor, uv, 0.0);
        ink = straightMix(ink, b, smoothstep(0.75, 1.0, p));
    }
    // A wet rim of ink colour rides the stroke edge, even when the stroke carries the clip.
    float rimBand = aaInside(-d - 0.022 * (0.6 + roughness * streak)) ;
    float rimAmt = rimBand * inked * (1.0 - smoothstep(0.8, 1.0, p));
    ink = straightMix(ink, vec4(inkColor, 1.0), rimAmt * 0.9);
    vec4 outc = straightMix(a, ink, cover);
    if (p >= 1.0) outc = b;
    fragColor = outc;
}
