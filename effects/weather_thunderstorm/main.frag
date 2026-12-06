#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform float amount;
uniform float wind;
uniform float gusts;
uniform float speed;
uniform float opacity;
uniform float lightning;
uniform float flash;
uniform float bolt;
uniform vec3 boltColor;
uniform float seed;
uniform float darkness;
uniform float clouds;
uniform float mist;

// Heavy Rain & Thunderstorm: driving rain in four depth slices with gusts, storm light, rolling
// clouds, spray and lightning flashes with a forked bolt.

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

// One depth slice of falling rain. p is in frame heights (x scaled by aspect), y down. Drops fall
// along a slant (dx per dy, from the wind), so the grid is sheared along it and each column of
// cells falls at its own speed. A drop is drawn as its motion-blur streak: len long (frame
// heights), width wide, brightest at the head and fading towards the tail, with a soft round
// cross-section. Below a pixel wide the streak keeps one pixel and dims instead, so the light it
// carries stays the same at any resolution. Returns intensity 0..1.
float rainLayer(vec2 p, float t, float cellW, float len, float width, float fall, float slant,
                float density, float seed)
{
    float px = 1.0 / max(u_resolution.y, 1.0);
    // Shear so that the fall direction is straight down.
    vec2 q = vec2(p.x - slant * p.y, p.y);
    float cellH = len * 2.6;
    float col0 = floor(q.x / cellW);
    float w = max(width, 0.75 * px);
    float dim = width / w;
    float acc = 0.0;
    for (int i = -1; i <= 1; ++i) {
        float cx = col0 + float(i);
        float cs = 0.8 + 0.4 * hash11(cx * 3.71 + seed * 1.3);
        float off = hash11(cx * 1.37 + seed) * cellH;
        float y = q.y - mod(t * fall * cs + off, 256.0);
        float row = floor(y / cellH);
        for (int j = -1; j <= 0; ++j) {
            vec2 n = vec2(cx, row + float(j));
            float h = hash12(n * 0.731 + seed * 5.3);
            if (h > density)
                continue;
            vec2 r = hash22(n * 1.91 + seed);
            float x0 = (cx + 0.15 + 0.7 * r.x) * cellW;
            float l = len * (0.6 + 0.8 * r.y);
            // Head of the streak; the tail trails above it.
            float yHead = (n.y + 0.2 + 0.6 * hash11(h * 13.1)) * cellH + l;
            float along = (yHead - y) / l;         // 0 at the head, 1 at the tail
            if (along < -0.05 || along > 1.0)
                continue;
            float dx = (q.x - x0) / w;
            float across = exp(-dx * dx * 1.6);
            // Bright head that fades along the trail, soft ends.
            float body = smoothstep(-0.05, 0.08, along) * (1.0 - smoothstep(0.35, 1.0, along));
            float f = across * body * dim * (0.45 + 0.55 * hash11(h * 47.3));
            acc = max(acc, f);
        }
    }
    return acc;
}

// Lightning timing: the timeline is cut into slots; most slots hold one strike at a random
// moment. Returns the flash envelope (a main flash and two quick re-strikes) and the slot id.
float strikeEnvelope(float t, float rate, float seedV, out float slot)
{
    float period = mix(14.0, 2.2, clamp(rate, 0.0, 1.0));
    slot = floor(t / period);
    float h = hash12(vec2(slot, seedV));
    if (rate <= 0.001 || h < 0.18)
        return 0.0;
    float at = slot * period + 0.3 + hash12(vec2(seedV, slot + 3.7)) * max(period - 1.2, 0.2);
    float dt = t - at;
    if (dt < 0.0 || dt > 1.2)
        return 0.0;
    float e = exp(-dt * 22.0);
    e += 0.75 * step(0.09, dt) * exp(-(dt - 0.09) * 18.0);
    e += 0.55 * step(0.23, dt) * exp(-(dt - 0.23) * 9.0);
    return clamp(e, 0.0, 1.5);
}

// Horizontal offset of the bolt channel at height y: a few octaves of 1D noise.
float boltX(float y, float s)
{
    float x = 0.0;
    float a = 0.10;
    float f = 6.0;
    for (int i = 0; i < 5; ++i) {
        x += a * (vnoise(vec2(y * f, s + float(i) * 3.1)) - 0.5);
        a *= 0.55;
        f *= 2.2;
    }
    return x;
}

// Glow of a forked bolt from the top edge down to `bottom` (frame heights), in width units.
float boltShape(vec2 uv, float slot, float seedV, float bottom)
{
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float px = 1.0 / max(u_resolution.y, 1.0);
    float s = slot * 1.7 + seedV * 0.37;
    float x0 = 0.15 + 0.7 * hash12(vec2(s, 11.0));
    float x = x0 + boltX(uv.y, s);
    float fade = 1.0 - smoothstep(bottom * 0.85, bottom, uv.y);
    float d = abs(uv.x - x) * aspect;
    float core = 1.0 - smoothstep(0.0007, 0.0007 + 1.5 * px, d);
    float glow = exp(-d * 90.0) * 0.55 + exp(-d * 18.0) * 0.18;
    float main = (core + glow) * fade;
    // Two branches leave the channel and fade out.
    for (int b = 0; b < 2; ++b) {
        float by = bottom * (0.25 + 0.4 * hash12(vec2(s, float(b) + 5.0)));
        if (uv.y < by)
            continue;
        float dir = hash12(vec2(s, float(b) + 9.0)) < 0.5 ? -1.0 : 1.0;
        float len = bottom * (0.25 + 0.25 * hash12(vec2(float(b), s)));
        float k = (uv.y - by) / len;
        if (k > 1.0)
            continue;
        float bx = x0 + boltX(by, s) + dir * (uv.y - by) * 0.55 + boltX(uv.y, s + 40.0 + float(b)) * 0.6;
        float bd = abs(uv.x - bx) * aspect;
        float bcore = 1.0 - smoothstep(0.0004, 0.0004 + 1.2 * px, bd);
        main += (bcore * 0.7 + exp(-bd * 120.0) * 0.3) * (1.0 - k);
    }
    return main;
}

void main()
{
    vec2 uv = v_texCoord;
    vec4 src = texture(u_currentTexture, uv);
    vec3 c = src.rgb;
    float t = wxTime();
    float l = luma(c);
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);

    // Storm light: darker and bluer with less colour, but the contrast stays, so the picture
    // still reads instead of going to a grey wash.
    vec3 storm = mix(vec3(l), c, 0.62) * vec3(0.88, 0.94, 1.04);
    storm = pow(storm, vec3(1.12)) * 0.72;
    c = mix(c, storm, darkness);

    // Heavy clouds roll across the top of the frame, darkening it in soft masses.
    float cl = fbm(vec2(uv.x * 1.8 - t * 0.025, uv.y * 2.6 + t * 0.008));
    float top = 1.0 - smoothstep(0.0, 0.6, uv.y);
    c *= 1.0 - clouds * top * smoothstep(0.30, 0.80, cl) * 0.5;

    float slot;
    float e = strikeEnvelope(t, lightning, float(seed), slot) * flash;
    // The flash lights the sky most and the ground least; things keep their own brightness.
    float skyward = 0.30 + 0.70 * top;
    c += boltColor * e * skyward * (0.30 + 0.70 * l) * (0.6 + 0.4 * cl);

    vec3 ambient = wideAverage(uv, aspect, 0.07);
    float amb = luma(ambient);
    vec3 hot = max(ambient - vec3(0.55), vec3(0.0));

    // Spray: wind-driven rain haze, thickest low down and in sweeping gusts.
    float gust = gusts * (vnoise(vec2(t * 0.35, 2.0)) - 0.5) * 1.2;
    float sweep = fbm(vec2(uv.x * 2.5 - t * (0.15 + (wind + gust) * 0.25), uv.y * 2.0 - t * 0.08));
    float m = mist * (0.35 + 0.65 * smoothstep(0.25, 1.0, uv.y)) * (0.4 + 0.6 * sweep);
    vec3 sprayC = mix(vec3(0.55, 0.59, 0.64), ambient * 1.15 + 0.06, 0.6) + boltColor * e * 0.5;
    c = mix(c, sprayC, clamp(m * 0.45, 0.0, 0.7));

    float slant = (wind + gust) * 0.45;
    float dens = clamp(amount, 0.0, 1.0);
    float sp = speed;
    float r0 = rainLayer(p, t, 0.0050, 0.036, 0.00045, 2.6 * sp, slant * 0.8, min(1.0, dens * 1.4), 11.0);
    float r1 = rainLayer(p, t, 0.0085, 0.056, 0.00075, 3.4 * sp, slant * 0.9, min(1.0, dens * 1.3), 12.0);
    float r2 = rainLayer(p, t, 0.0150, 0.095, 0.00125, 4.6 * sp, slant, min(1.0, dens * 1.1), 13.0);
    float r3 = rainLayer(p, t, 0.0360, 0.180, 0.00250, 6.0 * sp, slant * 1.1, dens * 0.8, 14.0);
    float a = 0.45 * r0 + 0.60 * r1 + 0.72 * r2 + 0.65 * r3;
    a = clamp(a * (0.35 + 0.95 * opacity), 0.0, 1.0);
    if (a > 0.002) {
        // Drops show the light around them; in a flash every drop lights up at once.
        airLight(uv, aspect, 0.10, ambient, hot);
        vec3 drop = vec3(0.80, 0.85, 0.92) * (0.45 + 0.65 * luma(ambient)) + hot * 3.0 + boltColor * e * 1.2;
        float contrast = clamp(luma(drop) - luma(c) + 0.25, 0.15, 1.0);
        c = mix(c, max(c, drop), a * contrast);
    }

    if (bolt > 0.5 && e > 0.01) {
        // The bolt stays in the upper part of the frame, where the sky usually is, and fades over
        // textured areas (trees, buildings), so it rarely passes in front of them.
        float bottom = 0.30 + 0.20 * hash12(vec2(slot, 4.0 + float(seed)));
        float b = boltShape(uv, slot, float(seed), bottom);
        vec2 o = vec2(0.004 / aspect, 0.004);
        vec3 gx = texture(u_currentTexture, uv + vec2(o.x, 0.0)).rgb - texture(u_currentTexture, uv - vec2(o.x, 0.0)).rgb;
        vec3 gy = texture(u_currentTexture, uv + vec2(0.0, o.y)).rgb - texture(u_currentTexture, uv - vec2(0.0, o.y)).rgb;
        float openSky = 1.0 - smoothstep(0.08, 0.25, length(gx) + length(gy));
        c += boltColor * b * clamp(e * 1.3, 0.0, 1.0) * (0.25 + 0.75 * openSky) * (1.0 - smoothstep(bottom - 0.08, bottom, uv.y) * 0.6);
    }
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
