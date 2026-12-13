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

uniform float twist;
uniform float blur;
uniform float zoom;
uniform float chroma;
uniform float spin;      // 0 clockwise, 1 counter-clockwise

// Spiral zoom blur: every tap steps further toward the centre and turns a little more, so
// straight edges smear into the curved streaks of a vortex.
vec3 vortexSample(bool incoming, vec2 q, float e, float dir) {
    const int N = 40;
    // Taps scale with the blur's current strength: full quality at the peak, few near the ends.
    float nF = clamp(ceil(float(N) * (e)), 8.0, float(N));
    int nI = int(nF);
    vec3 acc = vec3(0.0);
    float wsum = 0.0;
    float j = hash21(q * u_resolution.y + floor(u_progress * 60.0)) - 0.5;
    for (int i = 0; i < N; ++i) {
        if (i >= nI) break;
        float t = (float(i) + 0.5 + j * 0.9) / nF;
        float s = 1.0 - blur * 0.85 * e * t;
        float a = dir * twist * e * t * (0.35 + 0.65 * smoothstep(0.0, 0.7, length(q)));
        vec3 c;
        float k = chroma * 0.06 * e * t;
        vec2 qr = rot2(a * (1.0 + k)) * q * (s - k);
        vec2 qg = rot2(a) * q * s;
        vec2 qb = rot2(a * (1.0 - k)) * q * (s + k);
        if (incoming) {
            c = vec3(sampleB(fromCentered(qr)).r, sampleB(fromCentered(qg)).g, sampleB(fromCentered(qb)).b);
        } else {
            c = vec3(sampleA(fromCentered(qr)).r, sampleA(fromCentered(qg)).g, sampleA(fromCentered(qb)).b);
        }
        float w = 1.0 - 0.5 * t;
        acc += c * w;
        wsum += w;
    }
    return acc / wsum;
}

void main() {
    float p = clamp(u_progress, 0.0, 1.0);
    vec2 uv = v_texCoord;
    if (p <= 0.0) { fragColor = texture(u_fromTexture, uv); return; }
    if (p >= 1.0) { fragColor = texture(u_toTexture, uv); return; }
    float dir = spin > 0.5 ? -1.0 : 1.0;
    vec2 q0 = toCentered(uv);
    bool incoming = p >= 0.5;
    // e: 0 at the ends, 1 at the cut. Outgoing dives in, incoming unwinds out of the vortex.
    float e = incoming ? 1.0 - smoothstep(0.5, 1.0, p) : smoothstep(0.0, 0.5, p);
    e = e * e * (3.0 - 2.0 * e);
    float z = incoming ? 1.0 + zoom * e : 1.0 - zoom * 0.6 * e;
    float preTwist = dir * twist * 0.35 * e * (incoming ? -1.0 : 1.0);
    vec2 q = rot2(preTwist) * q0 / z;
    vec3 c = vortexSample(incoming, q, e, incoming ? -dir : dir);
    // A short exposure bloom hides the swap at the centre of the vortex.
    float flash = smoothstep(0.38, 0.5, p) * (1.0 - smoothstep(0.5, 0.62, p));
    c += flash * 0.18 * (1.0 - length(q0));
    float a = incoming ? texture(u_toTexture, uv).a : texture(u_fromTexture, uv).a;
    fragColor = vec4(clamp(c, 0.0, 1.0), max(a, e));
}
