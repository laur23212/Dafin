#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform float density;
uniform float height;
uniform vec3 fogColor;
uniform float scale;
uniform float speed;
uniform float direction;
uniform float softness;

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
    vec2 p = vec2(uv.x * aspect, uv.y) / scale;

    // Two banks moving at different speeds read as depth.
    float drift = t * speed * 0.06 * direction;
    float far = fbm(p * 1.6 + vec2(drift * 0.6, 0.0));
    float nearB = fbm(p * 0.8 + vec2(drift * 1.4, 3.3) + far * 0.6);
    float banks = clamp(0.55 * far + 0.65 * nearB, 0.0, 1.2);

    // Low-lying fog hugs the bottom of the frame.
    float vertical = mix(1.0, smoothstep(0.15, 0.95, uv.y), height);
    float fog = clamp(density * vertical * (0.45 + 0.9 * banks), 0.0, 1.0);

    // Fog scatters light: the picture loses contrast before it disappears.
    float l = luma(c);
    vec3 soft = mix(c, vec3(l) * 0.4 + c * 0.6 + 0.08, softness * fog);
    c = mix(soft, fogColor * (0.85 + 0.3 * banks), fog * 0.85);
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
