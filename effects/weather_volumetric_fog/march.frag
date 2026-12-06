#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform sampler2D u_texture1; // scene buffer
uniform sampler2D u_texture2; // column sky bottoms
uniform float kind;
uniform float density;
uniform float lowLying;
uniform float startAt;
uniform vec3 tint;
uniform float scale;
uniform float speed;
uniform float direction;
uniform float glow;
uniform float shafts;
uniform float useDepth;
uniform float showAnalysis;

// Time from the frame index, so preview, scrubbing and export land on the same pattern.
float wxTime() { return float(u_frameIndex) / max(u_frameRate, 1.0); }

// Hashes without sin(): sin() of large arguments differs between GPU vendors.
float hash11(float p) { p = fract(p * 0.1031); p *= p + 33.33; p *= p + p; return fract(p); }
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
vec2 hash22(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.xx + p3.yz) * p3.zy); }
float hash13(vec3 p3) { p3 = fract(p3 * 0.1031); p3 += dot(p3, p3.zyx + 31.32); return fract((p3.x + p3.y) * p3.z); }

float vnoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 w = f * f * (3.0 - 2.0 * f);
    float a = hash12(i);
    float b = hash12(i + vec2(1.0, 0.0));
    float c = hash12(i + vec2(0.0, 1.0));
    float d = hash12(i + vec2(1.0, 1.0));
    return mix(mix(a, b, w.x), mix(c, d, w.x), w.y);
}

float fbm(vec2 p)
{
    float s = 0.0;
    float a = 0.5;
    for (int i = 0; i < 5; ++i) {
        s += a * vnoise(p);
        p = p * 2.03 + vec2(17.1, 9.2);
        a *= 0.5;
    }
    return s / 0.96875;
}

float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

float vnoise3(vec3 p)
{
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 w = f * f * (3.0 - 2.0 * f);
    float n000 = hash13(i);
    float n100 = hash13(i + vec3(1.0, 0.0, 0.0));
    float n010 = hash13(i + vec3(0.0, 1.0, 0.0));
    float n110 = hash13(i + vec3(1.0, 1.0, 0.0));
    float n001 = hash13(i + vec3(0.0, 0.0, 1.0));
    float n101 = hash13(i + vec3(1.0, 0.0, 1.0));
    float n011 = hash13(i + vec3(0.0, 1.0, 1.0));
    float n111 = hash13(i + vec3(1.0, 1.0, 1.0));
    return mix(mix(mix(n000, n100, w.x), mix(n010, n110, w.x), w.y),
               mix(mix(n001, n101, w.x), mix(n011, n111, w.x), w.y), w.z);
}

float fbm3(vec3 p)
{
    return 0.55 * vnoise3(p) + 0.3 * vnoise3(p * 2.1 + 7.3) + 0.15 * vnoise3(p * 4.3 + 1.9);
}

// Fog palette per type: rgb colour, a = how much it absorbs (smog and dust darken).
vec4 palette(float k)
{
    if (k < 0.5) return vec4(0.80, 0.83, 0.86, 0.0);
    if (k < 1.5) return vec4(0.86, 0.90, 0.96, 0.0);
    if (k < 2.5) return vec4(0.62, 0.55, 0.42, 0.45);
    return vec4(0.80, 0.62, 0.42, 0.3);
}

void main()
{
    // Input 0 is the source picture (for the analysis upsample), input 1 the scene buffer.
    vec2 uv = v_texCoord;
    vec4 S = texture(u_texture1, uv);
    float near = S.g;
    if (u_hasDepth > 0.5 && useDepth > 0.5)
        near = driftDepth(uv);
    float sky = S.r;
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float t = wxTime();

    // The horizon, as the scene analysis finds it: the lowest point open sky reaches.
    float hmax = 0.0;
    for (int i = 0; i < 16; ++i)
        hmax = max(hmax, texture(u_texture2, vec2((float(i) + 0.5) / 16.0, 0.5)).r);
    float horizon = hmax < 0.05 ? 0.45 : clamp(hmax, 0.25, 0.8);

    // A camera one unit above flat ground, level, with the horizon where the picture has it.
    float tanF = 0.6;
    vec3 dir = normalize(vec3((uv.x - 0.5) * aspect * 2.0 * tanF, (horizon - uv.y) * 2.0 * tanF, 1.0));
    float farD = 60.0;
    float dist = 1.2 / mix(1.2 / farD, 1.0, near);
    // Open sky is as far as the march goes; blended, so a ragged sky line does not become a
    // ragged edge in the fog.
    dist = mix(dist, farD, smoothstep(0.35, 0.8, sky));
    // A ray looking down meets the ground; never march below it.
    if (dir.y < 0.0)
        dist = min(dist, 1.0 / max(-dir.y, 1e-3));
    float startD = startAt * farD * 0.04;

    vec4 pal = palette(kind);
    float k = density * (kind > 0.5 && kind < 1.5 ? 0.6 : 1.0);
    float falloff = mix(0.04, 1.2, lowLying);
    vec3 wind = vec3(direction, 0.0, 0.3) * t * speed * 0.6;

    float T = 1.0;
    float scatter = 0.0;
    float jitter = hash12(uv * 731.0);
    for (int i = 0; i < 18; ++i) {
        float f0 = (float(i) + jitter) / 18.0;
        float s = mix(startD, dist, f0 * f0);
        float ds = (dist - startD) * (2.0 * f0 / 18.0);
        if (s > dist || ds <= 0.0)
            continue;
        vec3 pos = dir * s;
        float height = 1.0 + pos.y;
        float layer = exp(-max(height, 0.0) * falloff);
        float n = fbm3((pos + wind) * 0.18 / scale);
        float rho = k * 1.6 * layer * (0.2 + 1.6 * n * n);
        float stepT = exp(-rho * ds);
        scatter += T * (1.0 - stepT);
        T *= stepT;
    }
    fragColor = vec4(clamp(scatter, 0.0, 1.0), clamp(T, 0.0, 1.0), 0.0, 1.0);
}
