#version 330 core
// Dafin Motion Pack transition. Pure function of (from, to, u_progress, parameters).
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_fromTexture;   // outgoing clip layer (straight alpha)
uniform sampler2D u_toTexture;     // incoming clip layer (straight alpha)
uniform vec2 u_resolution;
uniform float u_progress;          // 0..1 across the transition window
// Where the animation starts and ends is worked out from the settings (dfnAnimate), so it moves for
// the whole transition and neither holds still nor jumps at either end.
float dfnTime() { return clamp(u_progress, 0.0, 1.0); }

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

uniform float direction;   // 0 from right, 1 from left, 2 from bottom, 3 from top
uniform vec3 edgeColor;
uniform vec3 accentColor;
uniform float edgeWidth;
uniform float skew;
uniform float parallax;

void dfnAnimate() {
    float p = dfnTime();
    vec2 uv = v_texCoord;
    // Work in a frame where the incoming panel always travels toward -x.
    vec2 s = uv;
    if (direction > 2.5) s = vec2(1.0 - uv.y, uv.x);
    else if (direction > 1.5) s = vec2(uv.y, 1.0 - uv.x);
    else if (direction > 0.5) s = vec2(1.0 - uv.x, uv.y);
    float t = easeInOut(0.68 * p) / easeInOut(0.68);
    float w = edgeWidth;
    // Leading edge of the whole stack (accent bar, then gloss bar, then the clip).
    // The clip covers everything up to 2w past it, and throws its shadow 0.08 ahead.
    float room = 0.5 * abs(skew);
    float lead = mix(1.0 + room + max(2.0 * w, 0.08), 2.0 * w - room - 0.005, t);
    float edge = (lead + skew * (s.y - 0.5)) - s.x;
    vec2 back = s;
    back.x += t * parallax * 0.3;
    vec2 bs = back;
    vec2 auv;
    if (direction > 2.5) auv = vec2(bs.y, 1.0 - bs.x);
    else if (direction > 1.5) auv = vec2(1.0 - bs.y, bs.x);
    else if (direction > 0.5) auv = vec2(1.0 - bs.x, bs.y);
    else auv = bs;
    vec4 a = sampleA(auv);
    a.rgb *= 1.0 - 0.25 * t;
    // Incoming clip trails 2w behind the lead edge; its own picture slides with it.
    float clipEdge = edge - 2.0 * w;
    vec2 buv = uv;
    vec4 b = texture(u_toTexture, buv);
    float px = 1.5 / max(u_resolution.x, 1.0);
    float inAccent = smoothstep(px, -px, edge);
    float inGloss = smoothstep(px, -px, edge - w);
    float inClip = smoothstep(px, -px, clipEdge);
    vec4 outc = a;
    // Soft shadow the stack throws ahead of itself onto the outgoing clip.
    float shadow = smoothstep(0.08, 0.0, edge) * (1.0 - inAccent);
    outc.rgb *= 1.0 - 0.35 * shadow;
    vec3 acc = accentColor * (0.85 + 0.3 * smoothstep(0.0, w, -edge));
    outc = mix(outc, vec4(acc, 1.0), inAccent);
    // Gloss bar: bright with a specular sheen running along it.
    float sheen = 0.75 + 0.25 * sin((s.y * 6.0 + t * 4.0));
    outc = mix(outc, vec4(edgeColor * sheen, 1.0), inGloss);
    outc = mix(outc, b, inClip);
    fragColor = outc;
}

vec4 dfnMix(vec4 a, vec4 b, float t) {
    float alpha = mix(a.a, b.a, t);
    vec3 premul = mix(a.rgb * a.a, b.rgb * b.a, t);
    return vec4(alpha > 1e-6 ? premul / alpha : vec3(0.0), alpha);
}

// The little that is left at either end fades in and out: the first and last frames are one clip.
void main() {
    dfnAnimate();
    float t = dfnTime();
    vec4 c = dfnMix(texture(u_fromTexture, v_texCoord), fragColor, smoothstep(0.0, 0.05, t));
    fragColor = dfnMix(c, texture(u_toTexture, v_texCoord), smoothstep(0.9, 1.0, t));
}
