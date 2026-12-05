#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform float amount;
uniform vec3 colorA;
uniform vec3 colorB;
uniform float glow;
uniform float speed;
uniform float wind;
uniform float night;
uniform float reflections;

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

// One layer of neon streaks: x = core, y = glow, z = which colour.
vec3 neonLayer(vec2 uv, float t, float cols, float spd, float len, float width, float density, float slant, float seed)
{
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float px = 1.0 / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);
    p.x -= p.y * slant;
    float colW = 1.0 / cols;
    float col = floor(p.x / colW);
    float cr = hash12(vec2(col, seed));
    float y = p.y - mod(t * spd * (0.85 + 0.3 * cr), 256.0) + cr * 13.0;
    float cellH = len * 2.6;
    vec2 id = vec2(col, floor(y / cellH));
    float fy = fract(y / cellH);
    if (hash12(id + seed * 7.31) > density)
        return vec3(0.0);
    vec2 r = hash22(id * 1.37 + seed);
    float dx = abs((fract(p.x / colW) - (0.2 + 0.6 * r.x)) * colW);
    float s = (fy - r.y * 0.6) * 2.6;
    float along = smoothstep(-0.1, 0.6, s) * (1.0 - smoothstep(0.9, 1.15, s));
    float core = (1.0 - smoothstep(width * 0.5, width * 0.5 + px, dx)) * step(0.0, s) * step(s, 1.0);
    float halo = exp(-dx / (width * 3.0 + px)) * step(-0.1, s) * step(s, 1.15);
    return vec3(core * along, halo * along, step(0.5, hash11(r.x * 77.0)));
}

void main()
{
    vec2 uv = v_texCoord;
    float t = wxTime();
    vec4 src = texture(u_currentTexture, uv);
    vec3 c = src.rgb;
    float l = luma(c);
    // Night grade: crush and cool the picture so the neon carries.
    c = mix(c, pow(c, vec3(1.5)) * vec3(0.55, 0.6, 0.85), night);

    vec3 light = vec3(0.0);
    float slant = wind * 0.6;
    for (int i = 0; i < 3; ++i) {
        float fi = float(i);
        vec3 n = neonLayer(uv, t, 140.0 / (1.0 + fi * 1.4), (1.6 + fi * 0.9) * speed, 0.05 + 0.03 * fi,
                           0.0008 + 0.0006 * fi, amount * (0.55 - fi * 0.15), slant, 21.0 + fi);
        vec3 tint = mix(colorA, colorB, n.z);
        light += tint * (n.x * 0.9 + n.y * glow * 0.3) * (0.55 + 0.2 * fi);
    }
    // Neon on a wet street: the colours bleed into the lower half.
    float lower = smoothstep(0.55, 1.0, uv.y);
    float shimmer = 0.6 + 0.4 * vnoise(vec2(uv.x * 40.0, uv.y * 6.0 - t * 2.0));
    vec3 wash = mix(colorA, colorB, smoothstep(0.2, 0.8, vnoise(vec2(uv.x * 3.0 + t * 0.1, 1.0))));
    c += wash * lower * reflections * shimmer * 0.25 * (0.4 + l);
    c = 1.0 - (1.0 - c) * (1.0 - clamp(light, 0.0, 1.0));
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
