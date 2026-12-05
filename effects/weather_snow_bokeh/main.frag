#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform float amount;
uniform float size;
uniform float speed;
uniform float brightness;
uniform float warmth;
uniform float dreamy;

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

// One layer of out-of-focus flakes: soft discs with a brighter rim, as a lens draws them.
float bokehLayer(vec2 p, float t, float cell, float rad, float fallSpeed, float density, float seed)
{
    vec2 q = p - vec2(sin(t * 0.21 + seed) * 0.05, mod(t * fallSpeed, 256.0));
    vec2 id = floor(q / cell);
    float acc = 0.0;
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            vec2 n = id + vec2(float(i), float(j));
            if (hash12(n + seed) > density)
                continue;
            vec2 r = hash22(n * 1.31 + seed);
            vec2 centre = (n + 0.5 + (r - 0.5) * 0.8) * cell;
            centre.x += sin(t * (0.4 + r.y * 0.5) + r.x * 6.28) * cell * 0.25;
            float rr = rad * (0.6 + 0.8 * r.y);
            float d = length(q - centre) / rr;
            float disc = 1.0 - smoothstep(0.8, 1.0, d);
            float rim = smoothstep(0.6, 0.95, d) * disc;
            acc += disc * (0.45 + 0.55 * rim) * (0.5 + 0.5 * hash11(r.x * 17.0));
        }
    }
    return acc;
}

void main()
{
    vec2 uv = v_texCoord;
    float t = wxTime();
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);
    vec4 src = texture(u_currentTexture, uv);
    vec3 c = src.rgb;

    // Dreamy: lift and soften the picture a little.
    vec3 soft = vec3(0.0);
    for (int k = 0; k < 6; ++k) {
        float a = float(k) * 1.0472;
        soft += texture(u_currentTexture, uv + vec2(cos(a) / aspect, sin(a)) * 0.006).rgb;
    }
    c = mix(c, soft / 6.0 * 1.05 + 0.04, dreamy * 0.6);

    vec3 lightCol = warmth >= 0.0 ? mix(vec3(0.92, 0.96, 1.0), vec3(1.0, 0.86, 0.62), warmth)
                                  : mix(vec3(0.92, 0.96, 1.0), vec3(0.62, 0.78, 1.0), -warmth);
    float b = 0.0;
    b += 0.55 * bokehLayer(p, t, 0.10 * size, 0.020 * size, 0.04 * speed, amount * 0.7, 1.0);
    b += 0.40 * bokehLayer(p, t, 0.22 * size, 0.050 * size, 0.07 * speed, amount * 0.55, 2.0);
    b += 0.25 * bokehLayer(p, t, 0.40 * size, 0.090 * size, 0.10 * speed, amount * 0.4, 3.0);
    // Screen blend: bokeh only ever brightens.
    c = 1.0 - (1.0 - c) * (1.0 - clamp(lightCol * b * brightness * 2.2, 0.0, 1.0));
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
