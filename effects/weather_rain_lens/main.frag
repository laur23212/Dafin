#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform float amount;
uniform float sliding;
uniform float size;
uniform float refraction;
uniform float fogged;
uniform float speed;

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

// Small drops sitting on the glass. xy: offset from the drop's centre in radii, z: coverage.
vec3 staticDrops(vec2 p, float t, float cell, float density, float seed)
{
    vec2 id = floor(p / cell);
    vec2 f = p / cell - id;
    vec2 r = hash22(id + seed);
    if (hash12(id * 1.7 + seed) > density)
        return vec3(0.0);
    // Drops slowly appear and evaporate, each on its own clock.
    float life = fract(t * 0.07 + r.x * 7.0);
    float grow = smoothstep(0.0, 0.15, life) * (1.0 - smoothstep(0.8, 1.0, life));
    vec2 centre = 0.25 + 0.5 * r;
    float rad = (0.12 + 0.18 * hash11(r.y * 13.0)) * grow;
    vec2 d = (f - centre) / max(rad, 1e-4);
    // Drops on glass are not circles: gravity pulls them a little fuller at the bottom, and
    // their outline wanders where the glass is uneven.
    d.y *= d.y > 0.0 ? 0.86 : 1.06;
    float ang = atan(d.y, d.x);
    float wobble = 1.0 + 0.16 * (vnoise(vec2(cos(ang), sin(ang)) * 1.7 + r * 40.0) - 0.5);
    float len = length(d) * wobble;
    float m = 1.0 - smoothstep(0.82, 1.0, len);
    return vec3(d * wobble, m * step(0.001, rad));
}

// Big drops that run down the glass in stops and starts, leaving a trail.
// xy: offset in radii, z: coverage, w: trail (glass wiped clean).
vec4 runningDrops(vec2 p, float t, float cellW, float spd, float seed)
{
    float col = floor(p.x / cellW);
    float fx = p.x / cellW - col;
    vec2 r = hash22(vec2(col, seed));
    // Stick-slip: the drop waits, then slides.
    float phase = t * spd * (0.15 + 0.15 * r.x) + r.y * 10.0;
    float k = floor(phase);
    float fr = fract(phase);
    float y = k + smoothstep(0.35, 1.0, fr);
    float headY = fract(y * 0.35 + r.x) * 1.4 - 0.2;
    float wob = (vnoise(vec2(p.y * 8.0, col)) - 0.5) * 0.35;
    float cx = 0.5 + 0.25 * (r.x - 0.5) + wob;
    float rad = cellW * (0.16 + 0.08 * r.y);
    vec2 d = vec2((fx - cx) * cellW, (p.y - headY) * 0.8) / rad;
    float m = 1.0 - smoothstep(0.85, 1.0, length(d));
    float trail = (1.0 - smoothstep(0.25, 0.45, abs(fx - cx))) * step(p.y, headY) * smoothstep(headY - 0.6, headY, p.y);
    return vec4(d, m, trail);
}

void main()
{
    vec2 uv = v_texCoord;
    float t = wxTime();
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);

    // The glass is misted: blur what is behind it.
    vec3 sharp = texture(u_currentTexture, uv).rgb;
    vec3 blurred = vec3(0.0);
    float br = 0.006;
    for (int k = 0; k < 8; ++k) {
        float a = float(k) * 0.785398;
        blurred += texture(u_currentTexture, uv + vec2(cos(a) / aspect, sin(a)) * br).rgb;
        blurred += texture(u_currentTexture, uv + vec2(cos(a + 0.39) / aspect, sin(a + 0.39)) * br * 2.2).rgb;
    }
    blurred = blurred / 16.0;

    vec3 s1 = staticDrops(p, t, 0.042 * size, amount * 0.70, 1.0);
    vec3 s2 = staticDrops(p + 0.37, t, 0.020 * size, amount * 0.55, 2.0);
    vec3 s3 = staticDrops(p + 0.71, t, 0.009 * size, amount * 0.75, 4.0);
    vec4 run = runningDrops(p, t, 0.11 * size, speed, 3.0) * step(0.001, sliding);
    run.z *= step(hash12(vec2(floor(p.x / (0.11 * size)), 9.0)), sliding);
    run.w *= step(hash12(vec2(floor(p.x / (0.11 * size)), 9.0)), sliding);

    // The trail wipes the mist off the glass.
    float mist = fogged * (1.0 - run.w * 0.85);
    vec3 c = mix(sharp, blurred * 1.04 + 0.03, mist);

    // Each drop is a tiny lens: it shows the scene flipped and pulled in from around it.
    vec2 dOff = vec2(0.0);
    float cover = 0.0;
    dOff += s1.xy * s1.z * 0.035 * size; cover = max(cover, s1.z);
    dOff += s2.xy * s2.z * 0.018 * size; cover = max(cover, s2.z);
    dOff += s3.xy * s3.z * 0.008 * size; cover = max(cover, s3.z * 0.85);
    dOff += run.xy * run.z * 0.03 * size; cover = max(cover, run.z);
    vec2 ruv = uv - vec2(dOff.x / aspect, dOff.y) * refraction * 1.6;
    vec3 inDrop = texture(u_currentTexture, clamp(ruv, 0.001, 0.999)).rgb;
    // Rim darkening and a highlight on the top-left of each drop.
    vec2 n = (s1.xy * s1.z + s2.xy * s2.z + s3.xy * s3.z + run.xy * run.z);
    float rim = smoothstep(0.55, 1.0, length(n));
    inDrop *= 1.0 - rim * 0.45;
    inDrop += smoothstep(0.75, 0.95, dot(normalize(n + 1e-4), vec2(-0.6, -0.8))) * (1.0 - rim) * 0.22 * step(0.2, length(n));
    c = mix(c, inDrop, cover);
    fragColor = vec4(clamp(c, 0.0, 1.0), texture(u_currentTexture, uv).a);
}
