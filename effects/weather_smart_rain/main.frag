#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform sampler2D u_texture1; // scene: sky, nearness, lights, facing up
uniform sampler2D u_texture2; // lights: glow, reflections, open sky
uniform float amount;
uniform float dropLength;
uniform float speed;
uniform float wind;
uniform float opacity;
uniform float backlight;
uniform float splashes;
uniform float wetness;
uniform float reflections;
uniform float mood;
uniform float mist;
uniform float lightning;
uniform float flash;
uniform float bolt;
uniform vec3 boltColor;
uniform float seed;
uniform float useDepth;
uniform float showAnalysis;

// Smart Rain: rain in four depth slices that hide behind nearer things, splashes and ripples on
// the ground and ledges, wet ground that darkens and mirrors the lamps, mist with distance and
// lightning drawn only over the sky.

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

// Joint-bilateral upsampling: weight each low-res sample by how alike its picture colour is
// to this pixel's, so occlusion and wet ground stop at the real edges.
vec4 sceneAt(vec2 uv)
{
    vec2 ts = 1.0 / vec2(textureSize(u_texture1, 0));
    vec3 centre = texture(u_currentTexture, uv).rgb;
    vec4 sum = vec4(0.0);
    float wsum = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 at = uv + vec2(float(x), float(y)) * ts;
            vec3 d = texture(u_currentTexture, at).rgb - centre;
            float w = exp(-dot(d, d) * 30.0) * (x == 0 && y == 0 ? 1.5 : 1.0);
            sum += texture(u_texture1, at) * w;
            wsum += w;
        }
    }
    return sum / max(wsum, 1e-4);
}

// Average sky colour, from a coarse grid of the scene buffer.
vec3 skyColour()
{
    vec3 acc = vec3(0.0);
    float w = 0.0;
    for (int j = 0; j < 4; ++j) {
        for (int i = 0; i < 6; ++i) {
            vec2 at = vec2((float(i) + 0.5) / 6.0, (float(j) + 0.5) / 8.0);
            float s = texture(u_texture1, at).r;
            acc += texture(u_currentTexture, at).rgb * s;
            w += s;
        }
    }
    return w > 0.5 ? acc / w : vec3(0.62, 0.66, 0.72);
}

// "Show what it sees": sky blue, near things white, lights red, surfaces facing up green.
vec3 analysisView(vec3 c, vec4 s)
{
    vec3 v = vec3(s.g) * 0.8;
    v = mix(v, vec3(0.2, 0.45, 1.0), s.r * 0.8);
    v = mix(v, vec3(0.1, 0.9, 0.3), s.a * 0.6);
    v = mix(v, vec3(1.0, 0.15, 0.1), s.b);
    return mix(c * 0.3, v, 0.85);
}

// Splashes where drops land on surfaces facing up. Each cell of a screen grid fires one splash
// per time slot at a random spot; it only shows if that spot is ground or a ledge.
// Splashes where drops land on the ground and on ledges: a tiny burst of spray that lasts a few
// frames, and on near flat ground a faint ripple that spreads and fades. Sizes shrink with
// distance. Returns (spray, ripple).
vec2 splashField(vec2 uv, float t, float density)
{
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float px = 1.0 / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);
    float spray = 0.0;
    float ripple = 0.0;
    for (int g = 0; g < 2; ++g) {
        float fg = float(g);
        float cell = 0.022 + 0.018 * fg;
        vec2 id0 = floor(p / cell);
        for (int j = -1; j <= 0; ++j) {
            for (int i = -1; i <= 1; ++i) {
                vec2 id = id0 + vec2(float(i), float(j));
                float h = hash12(id + 17.0 * fg);
                float slotLen = 0.35 + 0.25 * h;
                float tt = t + h * 5.0;
                float slot = floor(tt / slotLen);
                float age = fract(tt / slotLen) * slotLen; // seconds since landing
                vec2 r = hash22(id * 1.7 + slot * 0.37 + fg);
                if (hash12(r + slot) > density * 0.35)
                    continue;
                vec2 centre = (id + 0.15 + 0.7 * r) * cell;
                vec4 s = texture(u_texture1, vec2(centre.x / aspect, centre.y));
                if (s.a < 0.45 || s.r > 0.3)
                    continue;
                float size = mix(0.0025, 0.012, s.g * s.g) * (0.7 + 0.6 * r.x);
                vec2 d = p - centre;
                // Spray: a few droplets thrown up and out, gone in about a tenth of a second.
                float life = 0.10 + 0.05 * r.y;
                if (age < life) {
                    float k = age / life;
                    float fade = (1.0 - k) * (1.0 - k);
                    for (int m = 0; m < 4; ++m) {
                        float fm = float(m);
                        float ang = (fm - 1.5) * 0.55 + (hash11(fm + r.x * 31.0) - 0.5) * 0.4;
                        vec2 dp = vec2(sin(ang) * size * 1.8 * k, -size * 2.6 * (k - k * k * 0.9) * cos(ang));
                        float dd = length(d - dp) / max(size * 0.16, 0.6 * px);
                        spray = max(spray, exp(-dd * dd) * fade);
                    }
                    float base = length(d * vec2(1.0, 3.0)) / max(size * 0.5, px);
                    spray = max(spray, exp(-base * base) * fade * 0.8);
                }
                // Ripple: only on near ground, where it is big enough to see.
                if (s.g > 0.45) {
                    float rk = age / 0.5;
                    if (rk < 1.0) {
                        float rr = size * (0.4 + 1.8 * rk);
                        float ring = abs(length(d * vec2(1.0, 3.2)) - rr) / max(size * 0.10, px);
                        ripple = max(ripple, exp(-ring * ring) * (1.0 - rk) * (1.0 - rk) * smoothstep(0.45, 0.7, s.g));
                    }
                }
            }
        }
    }
    return vec2(spray, ripple);
}

void main()
{
    vec2 uv = v_texCoord;
    vec4 src = texture(u_currentTexture, uv);
    vec3 c = src.rgb;
    float t = wxTime();
    vec4 S = sceneAt(uv);
    if (u_hasDepth > 0.5 && useDepth > 0.5)
        S.g = driftDepthGuided(uv, u_currentTexture);
    float sky = S.r;
    float near = S.g;
    float up = S.a;
    vec4 L = texture(u_texture2, uv);
    float glow = L.r;
    float l = luma(c);
    vec3 skyC = skyColour();
    // The colour of the lamps around: the picture itself, where it is a light.
    vec3 lampC = mix(vec3(1.0, 0.85, 0.6), normalize(c + 0.05) * 1.5, 0.5);

    // Overcast: the sky goes grey and dark, everything flattens a little.
    vec3 overcast = mix(vec3(l), c, 0.6) * vec3(0.92, 0.97, 1.04) * 0.85;
    c = mix(c, overcast, mood);
    c = mix(c, vec3(luma(c)) * 0.85 + 0.05, mood * sky * 0.6);

    // Wet surfaces: darker, deeper colour, and a sheen of the sky at grazing angles (far ground).
    float wet = wetness * up;
    vec3 wetC = pow(c, vec3(1.3)) * 0.85;
    c = mix(c, wetC, wet);
    c += skyC * 0.18 * wet * (1.0 - near) * mood;
    // Lamps reflected in the wet ground, as streaks below them.
    c += lampC * L.g * reflections * up * (1.5 + 2.0 * wetness) * (0.7 + 0.3 * vnoise(vec2(uv.x * 300.0, uv.y * 20.0)));

    // Mist builds with distance, coloured like the sky.
    float m = mist * pow(1.0 - near, 1.5) * (0.75 + 0.25 * fbm(vec2(uv.x * 4.0 - t * 0.05, uv.y * 3.0)));
    c = mix(c, mix(skyC, vec3(0.7, 0.73, 0.77), 0.5), clamp(m, 0.0, 0.85) * (1.0 - sky * 0.5));

    // Lightning: the sky lights up behind things; near things catch a little of it.
    float slot = 0.0;
    float e = strikeEnvelope(t, lightning, float(seed), slot) * flash;
    float skyHard = smoothstep(0.3, 0.75, sky);
    c += boltColor * e * (skyHard * 0.9 + (1.0 - skyHard) * (0.12 + 0.2 * up)) * (0.4 + 0.6 * l + skyHard * 0.4);
    if (bolt > 0.5 && e > 0.01) {
        float bottom = 0.45 + 0.3 * hash12(vec2(slot, 4.0 + float(seed)));
        // Drawn only over the sky, so it passes behind buildings, trees and people.
        c += boltColor * boltShape(uv, slot, float(seed), bottom) * clamp(e * 1.3, 0.0, 1.0) * smoothstep(0.3, 0.7, sky);
    }

    // Rain in four depth slices. A slice only shows where the scene is farther than it, so near
    // things hide the distant rain.
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);
    float dens = clamp(amount, 0.0, 1.0);
    float dl = dropLength;
    float slant = wind * 0.32;
    float vis0 = 1.0 - smoothstep(0.20, 0.32, near);
    float vis1 = 1.0 - smoothstep(0.40, 0.55, near);
    float vis2 = 1.0 - smoothstep(0.65, 0.80, near);
    float r0 = vis0 * rainLayer(p, t, 0.0055, 0.030 * dl, 0.00045, 2.2 * speed, slant * 0.8, min(1.0, dens * 1.4), 1.0);
    float r1 = vis1 * rainLayer(p, t, 0.0095, 0.048 * dl, 0.00075, 3.0 * speed, slant * 0.9, min(1.0, dens * 1.3), 2.0);
    float r2 = vis2 * rainLayer(p, t, 0.0170, 0.080 * dl, 0.00120, 4.0 * speed, slant, min(1.0, dens * 1.1), 3.0);
    float r3 = rainLayer(p, t, 0.0420, 0.160 * dl, 0.00230, 5.5 * speed, slant * 1.1, dens * 0.75, 4.0);
    float a = 0.45 * r0 + 0.60 * r1 + 0.70 * r2 + 0.65 * r3;
    a = clamp(a * (0.35 + 0.95 * opacity), 0.0, 1.0);
    // The light around this pixel, read only where something is drawn.
    vec3 ambient = vec3(0.0);
    vec3 hot = vec3(0.0);
    if (a > 0.002 || splashes > 0.0)
        airLight(uv, aspect, 0.10, ambient, hot);
    float amb = luma(ambient);
    // A drop shows the light around it: brighter than the air, glinting strongly near lamps
    // (Backlight), and white for an instant in a lightning flash.
    vec3 dropC = vec3(0.84, 0.88, 0.94) * (0.50 + 0.65 * amb) + hot * (1.0 + 3.0 * backlight)
               + lampC * glow * backlight * 1.5 + boltColor * e;
    float contrast = clamp(luma(dropC) - l + 0.25, 0.15, 1.0);
    c = mix(c, max(c, dropC), a * contrast);

    // Splashes on the ground and on ledges, and ripples on near wet ground.
    if (splashes > 0.0) {
        vec2 sp = splashField(uv, t, clamp(amount, 0.0, 1.0) * splashes);
        c = mix(c, max(c, dropC * 1.15), clamp(sp.x * 0.85, 0.0, 1.0));
        c = mix(c, max(c, mix(skyC, dropC, 0.5) * 1.05), clamp(sp.y * 0.30 * wetness, 0.0, 1.0));
    }

    c = clamp(c, 0.0, 1.0);
    if (showAnalysis > 0.5)
        c = analysisView(src.rgb, S);
    fragColor = vec4(c, src.a);
}
