#version 330 core
// Dafin Motion Pack transition. Pure function of (from, to, u_progress, parameters).
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_fromTexture;   // outgoing clip layer (straight alpha)
uniform sampler2D u_toTexture;     // incoming clip layer (straight alpha)
uniform vec2 u_resolution;
uniform float u_progress;          // 0..1 across the transition window
// The animation below moves only while u_progress is between 0.00 and 0.73; stretch that span
// over the whole transition so it neither holds still at the start nor finishes early.
float dfnProgress() { return mix(0.00, 0.73, clamp(u_progress, 0.0, 1.0)); }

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

uniform vec3 coreColor;
uniform vec3 rimColor;
uniform float fill;
uniform float spikes;
uniform float roughness;

// Cel-animated explosion: a spark flickers, a spiky fireball (light core, hot rim) blooms to
// fill the frame, then a jagged hole punches open from the centre and flings the fire outward
// as shards, revealing the incoming shot.
float starRadius(float ang, float n, float seed, float t) {
    float k = ang / TAU * n;
    float i = floor(k);
    float f = fract(k);
    float h0 = hash21(vec2(i, seed));
    float h1 = hash21(vec2(mod(i + 1.0, n), seed));
    float tip = pow(1.0 - abs(f - 0.5) * 2.0, 2.0);
    float len = mix(h0, h1, smoothstep(0.0, 1.0, f));
    float wob = (vnoise(vec2(ang * 3.0, t * 4.0 + seed)) - 0.5) * roughness;
    return 1.0 + (0.25 + 0.45 * len) * tip + wob * 0.3;
}

void main() {
    float p = clamp(dfnProgress(), 0.0, 1.0);
    vec2 uv = v_texCoord;
    vec2 q = toCentered(uv);
    float r = length(q);
    float ang = atan(q.y, q.x) + PI;
    float n = floor(clamp(spikes, 4.0, 32.0));
    float reach = length(vec2(aspectRatio(), 1.0)) * 0.5;
    vec4 a = texture(u_fromTexture, uv);
    vec4 b = texture(u_toTexture, uv);
    vec4 outc = a;
    // 1. Spark: a small glowing star at the centre.
    float spark = smoothstep(0.0, 0.04, p) * (1.0 - smoothstep(0.06, 0.12, p));
    float sr = 0.05 * starRadius(ang * 1.0, 5.0, 3.0, p) * spark;
    outc.rgb = mix(outc.rgb, coreColor, aaInside(r - sr));
    outc.rgb += coreColor * spark * 0.5 * exp(-r * 12.0);
    // 2. Fireball growth.
    float g = easeOut(clamp((p - 0.05) / 0.3, 0.0, 1.0));
    float R = g * reach * 1.25;
    float rim = R * starRadius(ang, n, 1.0, p);
    float core = R * 0.78 * starRadius(ang + 0.3, n + 3.0, 7.0, p);
    // 3. Hole: a jagged opening that chases the fire outward.
    float hp = clamp((p - 0.4) / 0.55, 0.0, 1.0);
    float h = easeIn(hp) * 0.5 + easeInOut(hp) * 0.5;
    float H = h * reach * 2.2;
    float hole = H * starRadius(ang + 1.1, n * 0.5 + 2.0, 5.0, p) - 0.02;
    float inRim = aaInside(r - rim);
    float inCore = aaInside(r - core);
    float inHole = aaInside(r - hole);
    // Fire shards left behind as the hole passes: radial slivers that thin out.
    float sliv = step(0.55, hash21(vec2(floor(ang / TAU * n * 3.0), 9.0)));
    float shard = sliv * aaInside(abs(fract(ang / TAU * n * 3.0) - 0.5) - 0.18 * (1.0 - h)) * step(hole, r) * aaInside(r - hole * 1.25);
    vec4 cRim = layerFill(fill, rimColor, uv, -0.4);
    vec4 cCore = layerFill(fill, coreColor, uv, 0.8);
    // Inner glow band between core and rim, cel-shaded in two steps.
    outc = straightMix(outc, cRim, inRim);
    outc = straightMix(outc, cCore, inCore * (1.0 - smoothstep(0.0, 0.01, r - core)));
    // Shock ring: a spiky band of rim colour rolls outward through the fireball while it holds.
    float sp = clamp((p - 0.16) / 0.3, 0.0, 1.0);
    float ringR = easeOut(sp) * reach * 1.35 * starRadius(ang + 2.0, n + 1.0, 11.0, p);
    float ringW = 0.11 * (1.0 - sp) + 0.02;
    float ring = aaInside(abs(r - ringR) - ringW) * step(0.001, sp) * (1.0 - step(1.0, sp));
    // Its inside darkens to a smouldering heart before the hole opens.
    float heart = aaInside(r - ringR + ringW) * step(0.001, sp) * smoothstep(0.2, 0.45, p);
    outc = straightMix(outc, cRim, ring);
    outc = straightMix(outc, vec4(mix(cRim.rgb, cCore.rgb, 0.35), cRim.a), heart * 0.95 * (1.0 - smoothstep(0.0, max(ringR, 0.01) * 0.8, r) * 0.85) * (1.0 - inHole));
    float darkHeart = aaInside(r - hole * 1.18) * (1.0 - inHole) * step(0.4, p);
    outc = straightMix(outc, cRim, darkHeart);
    outc = straightMix(outc, b, inHole);
    outc = straightMix(outc, cRim, shard * inHole);
    if (p >= 1.0) outc = b;
    fragColor = outc;
}
