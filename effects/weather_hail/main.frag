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
uniform float wind;
uniform float bounce;
uniform float ground;
uniform float darken;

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

// Falling stones: short bright pellets with a little motion blur.
float hailLayer(vec2 uv, float t, float cell, float rad, float fallSpeed, float density, float slant, float seed)
{
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float px = 1.0 / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);
    p.x -= p.y * slant;
    float col = floor(p.x / cell);
    float cr = hash12(vec2(col, seed));
    p.y -= mod(t * fallSpeed * (0.85 + 0.3 * cr), 256.0) - cr * 9.0;
    vec2 g = p / vec2(cell, cell * 3.0);
    vec2 id = floor(g);
    vec2 f = fract(g) * vec2(cell, cell * 3.0);
    if (hash12(id + seed) > density)
        return 0.0;
    vec2 r = hash22(id + seed * 1.7);
    vec2 centre = vec2(cell * (0.25 + 0.5 * r.x), cell * 3.0 * (0.2 + 0.6 * r.y));
    vec2 d = f - centre;
    d.y /= 3.5; // motion blur: stretched along the fall
    float rr = rad * (0.6 + 0.7 * hash11(r.x * 31.0));
    return 1.0 - smoothstep(rr - px, rr + px, length(d));
}

// Stones that hit the ground line jump back up on short arcs.
float bounces(vec2 uv, float t, float rad)
{
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float px = 1.0 / max(u_resolution.y, 1.0);
    float acc = 0.0;
    float slotLen = 0.45;
    for (int k = 0; k < 2; ++k) {
        float tt = t + float(k) * slotLen * 0.5;
        float slot = floor(tt / slotLen);
        float age = fract(tt / slotLen) * slotLen;
        float cells = 34.0;
        float cx = floor(uv.x * cells);
        for (int i = -1; i <= 1; ++i) {
            float c = cx + float(i);
            vec2 h = hash22(vec2(c, slot * 1.3 + float(k) * 17.0));
            if (h.x > 0.55)
                continue;
            float baseY = ground + (h.y - 0.5) * 0.08 * (1.0 - ground + 0.1);
            float vx = (hash12(vec2(c, slot + 5.0)) - 0.5) * 0.25;
            float vy = 0.35 + 0.35 * h.y;
            vec2 pos = vec2((c + 0.5) / cells + vx * age, baseY - (vy * age - 1.6 * age * age));
            if (pos.y > baseY + 0.001)
                continue;
            vec2 d = (uv - pos) * vec2(aspect, 1.0);
            acc = max(acc, 1.0 - smoothstep(rad * 0.8 - px, rad * 0.8 + px, length(d)));
        }
    }
    return acc;
}

void main()
{
    vec2 uv = v_texCoord;
    vec4 src = texture(u_currentTexture, uv);
    vec3 c = src.rgb;
    float t = wxTime();
    float l = luma(c);
    c = mix(c, mix(vec3(l), c, 0.6) * vec3(0.9, 0.95, 1.02) * 0.8, darken);

    float density = clamp(amount, 0.0, 1.0);
    float slant = wind * 0.4;
    float a = 0.0;
    a = max(a, 0.6 * hailLayer(uv, t, 0.035, 0.0018 * size, 1.4 * speed, density, slant, 1.0));
    a = max(a, 0.8 * hailLayer(uv, t, 0.060, 0.0030 * size, 2.0 * speed, density * 0.8, slant, 2.0));
    a = max(a, 0.9 * hailLayer(uv, t, 0.110, 0.0050 * size, 2.8 * speed, density * 0.6, slant, 3.0));
    if (bounce > 0.0 && uv.y > ground - 0.25)
        a = max(a, bounce * density * bounces(uv, t, 0.0035 * size));
    c = mix(c, vec3(0.93, 0.96, 1.0), clamp(a, 0.0, 1.0));
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
