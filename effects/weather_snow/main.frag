#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform float amount;
uniform float flakeSize;
uniform float speed;
uniform float wind;
uniform float sway;
uniform float blizzard;
uniform vec3 flakeColor;
uniform float cold;
uniform float haze;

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

// Coverage of one layer of flakes. size and cell are in frame heights.
float snowLayer(vec2 uv, float t, float cell, float size, float fallSpeed, float soft,
                float density, float windX, float swayAmt, float streak, float seed)
{
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float px = 1.0 / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);
    p.x -= mod(t * windX, 256.0);
    p.y -= mod(t * fallSpeed, 256.0);
    vec2 g = p / cell;
    vec2 id = floor(g);
    vec2 f = fract(g);
    float acc = 0.0;
    // Neighbouring cells too, so a swaying flake is never cut at its cell edge.
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            vec2 n = id + vec2(float(i), float(j));
            float h = hash12(n + seed * 3.17);
            if (h > density)
                continue;
            vec2 r = hash22(n * 1.13 + seed);
            float ph = r.x * 6.2831;
            vec2 centre = vec2(float(i), float(j)) + 0.5 + (r - 0.5) * 0.6;
            centre.x += swayAmt * 0.35 * sin(t * (0.8 + r.y) + ph);
            vec2 d = (f - centre) * cell;
            // Blizzard: smear flakes along their motion.
            vec2 dir = normalize(vec2(windX, fallSpeed) + 1e-4);
            float along = dot(d, dir);
            float across = dot(d, vec2(-dir.y, dir.x));
            along /= 1.0 + streak * 6.0;
            float rad = size * (0.6 + 0.8 * hash11(h * 57.0));
            float dist = length(vec2(along, across));
            float edge = max(rad * soft, px);
            acc = max(acc, (1.0 - smoothstep(rad - edge, rad + edge, dist)) * (0.6 + 0.4 * r.y));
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

    // Cold: lifted shadows, less colour, blue.
    vec3 coldC = mix(vec3(l), c, 0.6) * vec3(0.93, 0.98, 1.07);
    coldC = mix(coldC, vec3(1.0), 0.08);
    c = mix(c, coldC, cold);

    float wx = wind * (0.35 + blizzard * 1.2);
    float hz = haze + blizzard * 0.5;
    float drift = fbm(vec2(uv.x * 2.5 - t * wx * 0.6, uv.y * 1.5 - t * 0.05));
    c = mix(c, vec3(0.88, 0.91, 0.96), clamp(hz * (0.3 + 0.7 * drift) * 0.55, 0.0, 1.0));

    float density = clamp(amount, 0.0, 1.0);
    float sz = flakeSize;
    float a = 0.0;
    a = max(a, 0.55 * snowLayer(uv, t, 0.022, 0.0018 * sz, 0.05 * speed, 0.6, density, wx * 0.5, sway, blizzard, 1.0));
    a = max(a, 0.70 * snowLayer(uv, t, 0.040, 0.0030 * sz, 0.08 * speed, 0.5, density * 0.9, wx * 0.7, sway, blizzard, 2.0));
    a = max(a, 0.85 * snowLayer(uv, t, 0.075, 0.0055 * sz, 0.13 * speed, 0.45, density * 0.7, wx, sway, blizzard, 3.0));
    a = max(a, 0.55 * snowLayer(uv, t, 0.160, 0.0130 * sz, 0.22 * speed, 0.9, density * 0.45, wx * 1.4, sway, blizzard, 4.0));
    c = mix(c, flakeColor, clamp(a, 0.0, 1.0));
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
