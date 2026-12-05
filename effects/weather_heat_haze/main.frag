#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform float strength;
uniform float region;
uniform float scale;
uniform float speed;
uniform float shimmer;
uniform float warmth;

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
    float t = wxTime();
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    // Strongest at the bottom, gone above the chosen height.
    float zone = smoothstep(1.0 - region, 1.0 - region * 0.35, uv.y);
    vec2 p = vec2(uv.x * aspect, uv.y) * 18.0 / scale;
    // Hot air rises: the pattern moves up and wobbles sideways.
    float n1 = vnoise(p * vec2(1.0, 2.5) + vec2(t * 0.7 * speed, t * 3.0 * speed));
    float n2 = vnoise(p * vec2(1.7, 3.5) - vec2(t * 0.4 * speed, t * 4.1 * speed));
    vec2 offs = vec2(n1 - 0.5, n2 - 0.5) * vec2(0.004, 0.0025) * strength * zone;
    vec4 src = texture(u_currentTexture, uv + offs);
    // A touch of smear, as in real haze.
    vec3 c = src.rgb * 0.6 + texture(u_currentTexture, uv + offs * 1.8).rgb * 0.4;
    float l = luma(c);
    c += shimmer * zone * strength * (n1 * n2 - 0.25) * 0.25 * (0.5 + l);
    c = mix(c, c * vec3(1.08, 1.0, 0.88), warmth);
    fragColor = vec4(clamp(c, 0.0, 1.0), texture(u_currentTexture, uv).a);
}
