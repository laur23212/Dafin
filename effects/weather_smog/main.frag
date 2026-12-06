#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform float amount;
uniform vec3 smogColor;
uniform float horizon;
uniform float thickness;
uniform float dimSun;
uniform float particles;
uniform float drift;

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

void main()
{
    vec2 uv = v_texCoord;
    vec4 src = texture(u_currentTexture, uv);
    vec3 c = src.rgb;
    float t = wxTime();
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);

    // Smog is densest along the horizon, where the line of sight crosses the most air, and
    // thinner over the foreground, which keeps most of its colour and contrast.
    float band = exp(-pow((uv.y - horizon) / 0.26, 2.0));
    float above = smoothstep(horizon + 0.05, horizon - 0.35, uv.y);          // the sky above it
    float dist = clamp(mix(0.30, 1.0, band) * mix(1.0, 0.75, above) + above * 0.35, 0.0, 1.0);
    dist = mix(0.55, dist, thickness);
    float veil = amount * dist;
    veil *= 0.8 + 0.4 * fbm(vec2(uv.x * aspect * 1.2 - t * drift * 0.02, uv.y * 2.0));

    // Polluted air dulls highlights and colour before it tints, most in the distance.
    float l = luma(c);
    vec3 dull = mix(vec3(l), c, 0.6);
    dull = mix(dull, dull * (1.0 - 0.35 * smoothstep(0.55, 1.0, l)), dimSun);
    c = mix(c, dull, clamp(amount * (0.35 + 0.65 * dist), 0.0, 1.0));
    c = mix(c, smogColor * (0.55 + 0.6 * l), clamp(veil * 0.8, 0.0, 0.9));
    // A light warm-brown cast across the whole frame.
    c *= mix(vec3(1.0), normalize(smogColor + 0.2) * 1.6, amount * 0.15);

    // Suspended grit, regenerated each frame like film grain but sparse and soft.
    float g = hash13(vec3(floor(uv * u_resolution / max(u_resolution.y / 540.0, 1.0)), float(u_frameIndex)));
    float speck = smoothstep(0.985, 1.0, g) * particles;
    c = mix(c, smogColor * 0.55, speck * 0.6);
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
