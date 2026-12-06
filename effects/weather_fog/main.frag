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

// The light in the air: a smooth, low-frequency field. The frame is averaged in a coarse 4x3 grid
// of cells and the cells are blended bilinearly, so the fog's colour follows the scene's light
// (bright sky, dark street) without echoing any edge.
vec3 cellLight(vec2 cell)
{
    vec2 c = (clamp(cell, vec2(0.0), vec2(3.0, 2.0)) + 0.5) / vec2(4.0, 3.0);
    vec3 s = vec3(0.0);
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i)
            s += texture(u_currentTexture, c + (vec2(float(i), float(j)) - 0.5) * vec2(0.12, 0.16)).rgb;
    return s * 0.25;
}

vec3 smoothLight(vec2 uv)
{
    vec2 g = uv * vec2(4.0, 3.0) - 0.5;
    vec2 i = floor(g);
    vec2 f = smoothstep(0.0, 1.0, g - i);
    return mix(mix(cellLight(i), cellLight(i + vec2(1.0, 0.0)), f.x),
               mix(cellLight(i + vec2(0.0, 1.0)), cellLight(i + vec2(1.0, 1.0)), f.x), f.y);
}

// Halo of the lamps and bright windows in the fog: a wide blur of only the brightest parts,
// with the taps turned per pixel so it stays smooth (grain, never ghost copies).
vec3 lampHalo(vec2 uv, float aspect, float radius)
{
    float rot = hash12(uv * u_resolution) * 6.2831;
    vec3 acc = vec3(0.0);
    float wsum = 0.0;
    for (int k = 0; k < 16; ++k) {
        float fk = float(k);
        float a = fk * 2.39996 + rot;
        float rr = radius * sqrt((fk + 0.5) / 16.0);
        vec3 s = texture(u_currentTexture, uv + vec2(cos(a) / aspect, sin(a)) * rr).rgb;
        float w = exp(-rr / radius * 2.5);
        acc += max(s - vec3(0.6), vec3(0.0)) * w;
        wsum += w;
    }
    return acc / wsum;
}

void main()
{
    vec2 uv = v_texCoord;
    vec4 src = texture(u_currentTexture, uv);
    vec3 c = src.rgb;
    float t = wxTime();
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y) / scale;

    // Two banks moving at different speeds read as depth; the near one is warped by the far one
    // so the banks curl instead of sliding as flat noise.
    float drift = t * speed * 0.06 * direction;
    float far = fbm(p * 1.6 + vec2(drift * 0.6, 0.0));
    float nearB = fbm(p * 0.8 + vec2(drift * 1.4, 3.3) + far * 0.8);
    float banks = clamp(0.5 * far + 0.7 * nearB, 0.0, 1.2);

    // Fog thickens with distance. Without depth, the frame's own layout stands in for it: the
    // band around the horizon is farthest, the bottom of the frame nearest. Low-lying fog sits on
    // the ground below the horizon and thins upwards.
    float farness = 1.0 - smoothstep(0.0, 0.6, abs(uv.y - 0.45));
    float lying = smoothstep(0.30, 0.62, uv.y) * (1.0 - 0.35 * smoothstep(0.75, 1.0, uv.y));
    float vertical = mix(0.55 + 0.45 * farness, lying * (0.7 + 0.3 * farness), height);
    float optical = density * 2.2 * vertical * (0.35 + 0.9 * banks);
    float fog = 1.0 - exp(-optical);

    // Fog takes the light of the scene: pale by day, dim and blue-grey at night, glowing around
    // lamps and windows. The picture's own highlights bloom through it.
    vec3 ambient = smoothLight(uv);
    vec3 hot = lampHalo(uv, aspect, 0.06 + 0.06 * fog);
    float amb = luma(ambient);
    vec3 fogC = fogColor * (0.30 + 0.80 * amb) + hot * (1.5 + 2.5 * fog);

    // Fog scatters light: the picture loses contrast and fine detail before it disappears.
    float rot = hash12(uv * u_resolution + 7.0) * 6.2831;
    vec3 blurC = vec3(0.0);
    float br = 0.006 * fog * softness;
    for (int k = 0; k < 8; ++k) {
        float fk = float(k);
        float a = fk * 2.39996 + rot;
        blurC += texture(u_currentTexture, uv + vec2(cos(a) / aspect, sin(a)) * br * sqrt((fk + 0.5) / 8.0)).rgb;
    }
    blurC /= 8.0;
    c = mix(c, blurC, clamp(softness * fog * 1.4, 0.0, 1.0));
    c = mix(c, mix(c, vec3(luma(c)), 0.3) * 0.85 + ambient * 0.15, softness * fog);
    c = mix(c, fogC, clamp(fog * 0.92, 0.0, 0.92));
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
