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

// Hail: ice pellets in four depth slices, falling fast enough to blur into short bright streaks,
// lit by the light around them. Stones that reach the ground line bounce up on short arcs.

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

// Distance from p to the segment a-b.
float segDist(vec2 p, vec2 a, vec2 b)
{
    vec2 ab = b - a;
    float h = clamp(dot(p - a, ab) / max(dot(ab, ab), 1e-9), 0.0, 1.0);
    return length(p - a - ab * h);
}

// A cheap wide average of the picture around uv (four taps), for haze and mist, which only need
// the general light level.
vec3 wideAverage(vec2 uv, float aspect, float r)
{
    return 0.25 * (texture(u_currentTexture, uv + vec2(r / aspect, r * 0.6)).rgb
                 + texture(u_currentTexture, uv + vec2(-r / aspect, r * 0.6)).rgb
                 + texture(u_currentTexture, uv + vec2(r * 0.6 / aspect, -r)).rgb
                 + texture(u_currentTexture, uv + vec2(-r * 0.6 / aspect, -r)).rgb);
}

// Light in the air around uv: a wide average of the picture (ambient) and what stands well above
// it (lamps, windows, a low sun). Falling snow and rain scatter both, lamps most strongly.
void airLight(vec2 uv, float aspect, float radius, out vec3 ambient, out vec3 hot)
{
    ambient = vec3(0.0);
    hot = vec3(0.0);
    float wsum = 0.0;
    for (int k = 0; k < 16; ++k) {
        float fk = float(k);
        float a = fk * 2.39996;
        float rr = radius * (0.12 + 0.88 * sqrt((fk + 0.5) / 16.0));
        vec3 s = texture(u_currentTexture, uv + vec2(cos(a) / aspect, sin(a)) * rr).rgb;
        float w = 1.0 / (1.0 + rr * 12.0);
        ambient += s * w;
        hot += max(s - vec3(0.55), vec3(0.0)) * w;
        wsum += w;
    }
    ambient /= wsum;
    hot /= wsum;
}

// Shutter as a fraction of the frame time (0.5: a 180-degree shutter). An effect may lower it in
// main() for the short streaks of a fast daylight shutter.
float wxShutter = 0.5;

// One depth slice of falling flakes. p is in frame heights (x scaled by aspect), y down. Columns
// fall at slightly different speeds so the field never reads as a grid. rad is the flake radius in
// frame heights, blur the defocus (0 a sharp soft dot, 1 a filled feathered disc), fall and windX
// in frame heights per second. Flakes are motion blurred over a 180-degree shutter. Coverage 0..1.
float flakeLayer(vec2 p, float t, float cell, float rad, float blur, float fall, float windX,
                 float swayAmt, float density, float seed)
{
    float px = 1.0 / max(u_resolution.y, 1.0);
    float shutter = wxShutter / max(u_frameRate, 1.0);
    p.x -= mod(t * windX, 256.0);
    float col0 = floor(p.x / cell);
    float acc = 0.0;
    for (int i = -1; i <= 1; ++i) {
        float cx = col0 + float(i);
        float cs = 0.7 + 0.6 * hash11(cx * 7.13 + seed * 1.7);
        float y = p.y - mod(t * fall * cs, 256.0);
        float row0 = floor(y / cell);
        for (int j = -1; j <= 1; ++j) {
            vec2 n = vec2(cx, row0 + float(j));
            float h = hash12(n * 0.937 + seed * 3.17);
            if (h > density)
                continue;
            vec2 r = hash22(n * 1.13 + seed);
            vec2 centre = (n + 0.5 + (r - 0.5) * 0.55) * cell;
            float ph = r.x * 6.2831;
            float sw = swayAmt * cell * 0.22;
            float om = 0.5 + 0.7 * r.y;
            centre.x += sw * sin(t * om + ph);
            vec2 vel = vec2(windX + sw * om * cos(t * om + ph), fall * cs);
            float sz = rad * (0.45 + 1.1 * r.y * r.y);
            float rPix = max(sz, 0.7 * px);
            float d = segDist(vec2(p.x, y), centre, centre - vel * shutter) / rPix;
            float sharp = exp(-d * d * 2.2);
            float soft = 1.0 - smoothstep(1.0 - 0.55 * blur - 0.08, 1.0, d);
            soft *= 0.88 + 0.12 * smoothstep(0.45, 0.92, d);
            float f = mix(sharp, soft, blur);
            float streak = length(vel) * shutter;
            f *= rPix / (rPix + streak * 0.6);
            f *= min(1.0, sz / (0.7 * px));
            f *= 0.45 + 0.55 * hash11(h * 91.7 + seed);
            acc = acc + f - acc * f;
        }
    }
    return acc;
}

// Stones that hit the ground line jump back up on short arcs: a band of bounces whose stones
// are smaller further up the band (further away). Each is a soft bright dot, blurred along its
// motion.
float bounces(vec2 uv, float t, float rad)
{
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float px = 1.0 / max(u_resolution.y, 1.0);
    float shutter = wxShutter / max(u_frameRate, 1.0);
    float acc = 0.0;
    float slotLen = 0.45;
    for (int k = 0; k < 3; ++k) {
        float tt = t + float(k) * slotLen / 3.0;
        float slot = floor(tt / slotLen);
        float age = fract(tt / slotLen) * slotLen;
        float cells = 46.0;
        float cx = floor(uv.x * cells);
        for (int i = -1; i <= 1; ++i) {
            float c = cx + float(i);
            vec2 h = hash22(vec2(c, slot * 1.3 + float(k) * 17.0));
            if (h.x > 0.6)
                continue;
            float depth = h.y; // 0 far (up the band), 1 near
            float baseY = ground - 0.06 * (1.0 - depth) * (1.0 - ground + 0.3);
            float sc = 0.45 + 0.75 * depth;
            float vx = (hash12(vec2(c, slot + 5.0)) - 0.5) * 0.25 * sc;
            float vy = (0.30 + 0.30 * hash12(vec2(c, slot + 9.0))) * sc;
            float g = 1.6 * sc;
            vec2 pos = vec2((c + 0.5) / cells + vx * age, baseY - (vy * age - g * age * age));
            if (pos.y > baseY + 0.001)
                continue;
            vec2 vel = vec2(vx, -(vy - 2.0 * g * age));
            vec2 a = pos * vec2(aspect, 1.0);
            vec2 b = (pos - vel * shutter) * vec2(aspect, 1.0);
            float rr = max(rad * sc, 0.7 * px);
            float d = segDist(uv * vec2(aspect, 1.0), a, b) / rr;
            acc = max(acc, exp(-d * d * 2.0) * (1.0 - age / slotLen * 0.5));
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
    // Hail is mostly filmed in daylight with a fast shutter: short bright dashes, not long streaks.
    wxShutter = 0.14;
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);

    // Storm light: darker and cooler, contrast kept.
    vec3 storm = mix(vec3(l), c, 0.7) * vec3(0.92, 0.96, 1.03);
    c = mix(c, pow(storm, vec3(1.08)) * 0.82, darken);


    float dens = clamp(amount, 0.0, 1.0);
    float wx = wind * 0.6;
    float s = size;
    float sp = speed;
    float a = 0.0;
    float f;
    f = flakeLayer(p, t, 0.030, 0.0018 * s, 0.0, 1.3 * sp, wx * 0.6, 0.0, dens * 0.9, 1.0); a = a + 0.55 * f - a * 0.55 * f;
    f = flakeLayer(p, t, 0.048, 0.0028 * s, 0.0, 1.8 * sp, wx * 0.8, 0.0, dens * 0.8, 2.0); a = a + 0.75 * f - a * 0.75 * f;
    f = flakeLayer(p, t, 0.080, 0.0045 * s, 0.0, 2.4 * sp, wx, 0.0, dens * 0.7, 3.0); a = a + 0.90 * f - a * 0.90 * f;
    f = flakeLayer(p, t, 0.150, 0.0075 * s, 0.25, 3.2 * sp, wx * 1.3, 0.0, dens * 0.5, 4.0); a = a + 0.90 * f - a * 0.90 * f;
    // Streaks are spread thin by the motion blur; give them back some presence.
    a = clamp(a * 1.25, 0.0, 1.0);
    if (bounce > 0.0 && uv.y > ground - 0.25)
        a = max(a, bounce * (0.4 + 0.6 * dens) * bounces(uv, t, 0.0040 * s));
    if (a > 0.002) {
        // Ice is clear with a frosted skin: it shows the light around it, brighter than snow does.
        vec3 ambient, hot;
        airLight(uv, aspect, 0.10, ambient, hot);
        vec3 lit = vec3(0.92, 0.96, 1.0) * (0.70 + 0.45 * luma(ambient)) + hot * 2.4;
        c = mix(c, max(c, lit), a);
    }
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
