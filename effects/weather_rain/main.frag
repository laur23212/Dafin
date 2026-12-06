#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform float amount;
uniform float dropLength;
uniform float speed;
uniform float wind;
uniform float opacity;
uniform vec3 dropColor;
uniform float mood;
uniform float mist;

// Rain: four depth slices of motion-blurred streaks, fine and faint far away, longer and brighter
// close up. A falling drop is a tiny lens that shows the light around it, so streaks glow in front
// of lamps and dark areas and nearly vanish against a bright sky, as in footage of real rain. The
// farthest rain blends into a mist that softens the distance.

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

void main()
{
    vec2 uv = v_texCoord;
    vec4 src = texture(u_currentTexture, uv);
    vec3 c = src.rgb;
    float t = wxTime();
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);

    // The general light level, for the mist; the full light around a drop is read below, only
    // where there is a drop.
    vec3 ambient = wideAverage(uv, aspect, 0.07);
    float amb = luma(ambient);
    vec3 hot = max(ambient - vec3(0.55), vec3(0.0));

    // Overcast: a little flatter and cooler. Not grey: colour and contrast mostly stay.
    float l = luma(c);
    vec3 overcast = mix(vec3(l), c, 0.78) * vec3(0.95, 0.98, 1.03);
    overcast = mix(overcast, vec3(amb), 0.12) * 0.94;
    c = mix(c, overcast, mood);

    // Mist: the haze of far rain, thicker towards the horizon band and drifting with the wind.
    float m = mist * (0.55 + 0.45 * fbm(vec2(uv.x * 2.5 - t * (0.04 + wind * 0.08), uv.y * 1.5 - t * 0.02)));
    m *= 0.55 + 0.45 * (1.0 - abs(uv.y - 0.45) * 1.6);
    vec3 mistC = mix(vec3(0.72, 0.76, 0.82), ambient * 1.1 + 0.08, 0.7) + hot * 0.6;
    c = mix(c, mistC, clamp(m * 0.35, 0.0, 0.6));

    float dens = clamp(amount, 0.0, 1.0);
    float sp = speed;
    float L = dropLength;
    float slant = wind * 0.32;
    float r0 = rainLayer(p, t, 0.0055, 0.030 * L, 0.00045, 2.2 * sp, slant * 0.8, min(1.0, dens * 1.4), 1.0);
    float r1 = rainLayer(p, t, 0.0095, 0.048 * L, 0.00075, 3.0 * sp, slant * 0.9, min(1.0, dens * 1.3), 2.0);
    float r2 = rainLayer(p, t, 0.0170, 0.080 * L, 0.00120, 4.0 * sp, slant, min(1.0, dens * 1.1), 3.0);
    float r3 = rainLayer(p, t, 0.0420, 0.160 * L, 0.00230, 5.5 * sp, slant * 1.1, dens * 0.75, 4.0);
    float a = 0.45 * r0 + 0.60 * r1 + 0.70 * r2 + 0.65 * r3;
    a = clamp(a * (0.35 + 0.95 * opacity), 0.0, 1.0);
    if (a > 0.002) {
        // What a drop shows: the light around it, brighter than the air, much brighter near lamps.
        airLight(uv, aspect, 0.10, ambient, hot);
        vec3 lit = dropColor * (0.50 + 0.65 * luma(ambient)) + hot * 3.0;
        // Streaks stand out where the picture behind is darker than they are.
        float contrast = clamp(luma(lit) - l + 0.25, 0.15, 1.0);
        c = mix(c, max(c, lit), a * contrast);
    }
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
