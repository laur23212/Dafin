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
uniform float brightness;
uniform float warmth;
uniform float dreamy;

// Bokeh Snow: snow falling close to a lens focused further away. A few large flakes right in front
// of the lens are drawn as soft out-of-focus discs, smaller flakes further back are nearly sharp.
// Every flake is lit by the light around it (it scatters what is behind and beside it), so the
// discs glow in front of lamps and nearly vanish against dark areas, as in a photograph. No
// outlines: a defocused flake is a filled, feathered disc, not a ring.

// Time from the frame index, so preview, scrubbing and export land on the same pattern.
float wxTime() { return float(u_frameIndex) / max(u_frameRate, 1.0); }

// Hashes without sin(): sin() of large arguments differs between GPU vendors.
float hash11(float p) { p = fract(p * 0.1031); p *= p + 33.33; p *= p + p; return fract(p); }
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
vec2 hash22(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.xx + p3.yz) * p3.zy); }

float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

// Distance from p to the segment a-b.
float segDist(vec2 p, vec2 a, vec2 b)
{
    vec2 ab = b - a;
    float h = clamp(dot(p - a, ab) / max(dot(ab, ab), 1e-9), 0.0, 1.0);
    return length(p - a - ab * h);
}

// One depth slice of flakes. p is in frame heights (x scaled by aspect), y down. Columns fall at
// slightly different speeds so the field never reads as a grid. rad is the flake radius, blur the
// defocus as a fraction of it (0 sharp, 1 a fully feathered disc). Returns coverage 0..1.
float flakeLayer(vec2 p, float t, float cell, float rad, float blur, float fall, float windX,
                 float swayAmt, float density, float seed)
{
    float px = 1.0 / max(u_resolution.y, 1.0);
    float shutter = 0.5 / max(u_frameRate, 1.0); // 180-degree shutter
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
            centre.x += sw * sin(t * (0.5 + 0.7 * r.y) + ph);
            // Velocity in frame heights per second, for the motion streak.
            vec2 vel = vec2(windX + sw * (0.5 + 0.7 * r.y) * cos(t * (0.5 + 0.7 * r.y) + ph), fall * cs);
            float sz = rad * (0.45 + 1.1 * r.y * r.y);
            float rPix = max(sz, 0.7 * px);
            vec2 q = vec2(p.x, y);
            float d = segDist(q, centre, centre - vel * shutter) / rPix;
            // Sharp flakes: a soft dot. Defocused: a filled disc with a feathered edge. The edge
            // brightens only very slightly, as real bokeh does, so it never reads as a ring.
            float sharp = exp(-d * d * 2.2);
            float soft = 1.0 - smoothstep(1.0 - 0.55 * blur - 0.08, 1.0, d);
            soft *= 0.88 + 0.12 * smoothstep(0.45, 0.92, d);
            float f = mix(sharp, soft, blur);
            // Energy: a streak spreads the same light over a longer shape; sub-pixel flakes dim.
            float streak = length(vel) * shutter;
            f *= rPix / (rPix + streak * 0.6);
            f *= min(1.0, sz / (0.7 * px));
            f *= 0.45 + 0.55 * hash11(h * 91.7 + seed);
            acc = acc + f - acc * f;
        }
    }
    return acc;
}

void main()
{
    vec2 uv = v_texCoord;
    float t = wxTime();
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);
    vec4 src = texture(u_currentTexture, uv);
    vec3 c = src.rgb;

    // Dreamy: a soft glow of the picture's highlights, and a little lift of the shadows.
    if (dreamy > 0.0) {
        vec3 glow = vec3(0.0);
        for (int k = 0; k < 8; ++k) {
            float a = float(k) * 0.7854 + 0.39;
            glow += max(texture(u_currentTexture, uv + vec2(cos(a) / aspect, sin(a)) * 0.012).rgb - 0.5, 0.0);
        }
        c += glow / 8.0 * dreamy * 0.9;
        c = mix(c, c * 0.94 + 0.04, dreamy * 0.5);
    }

    float dens = clamp(amount, 0.0, 1.0);
    float sp = speed;
    float wind = 0.012;
    float s = size;
    // Far, nearly in focus: small, many, slow.
    float a0 = flakeLayer(p, t, 0.030, 0.0016, 0.0, 0.045 * sp, wind * 0.5, 0.6, dens * 0.85, 1.0);
    float a1 = flakeLayer(p, t, 0.055, 0.0028, 0.15, 0.075 * sp, wind * 0.7, 0.7, dens * 0.70, 2.0);
    // Mid: starting to blur.
    float a2 = flakeLayer(p, t, 0.085, 0.0090 * s, 0.70, 0.11 * sp, wind, 0.8, dens * 0.75, 3.0);
    float a2b = flakeLayer(p, t, 0.150, 0.0200 * s, 0.95, 0.15 * sp, wind * 1.2, 0.9, dens * 0.70, 6.0);
    // Near the lens: large, few, fully defocused, faint.
    float a3 = flakeLayer(p, t, 0.260, 0.0380 * s, 1.0, 0.18 * sp, wind * 1.4, 1.0, min(1.0, dens * 1.0), 4.0);
    float a4 = flakeLayer(p, t, 0.480, 0.0800 * s, 1.0, 0.26 * sp, wind * 1.8, 1.0, min(1.0, dens * 0.85), 5.0);

    float anyFlake = a0 + a1 + a2 + a2b + a3 + a4;
    if (anyFlake < 0.002) {
        fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
        return;
    }

    // Light in the air around this pixel: a wide average (ambient) and what is much brighter than
    // it (lamps, windows, a low sun). Flakes scatter both, lamps most strongly.
    vec3 ambient = vec3(0.0);
    vec3 hot = vec3(0.0);
    float wsum = 0.0;
    for (int k = 0; k < 16; ++k) {
        float fk = float(k);
        float a = fk * 2.39996;
        float rr = 0.015 + 0.11 * sqrt((fk + 0.5) / 16.0);
        vec3 smp = texture(u_currentTexture, uv + vec2(cos(a) / aspect, sin(a)) * rr).rgb;
        float w = 1.0 / (1.0 + rr * 12.0);
        ambient += smp * w;
        hot += max(smp - vec3(0.55), vec3(0.0)) * w;
        wsum += w;
    }
    ambient /= wsum;
    hot /= wsum;

    vec3 tint = warmth >= 0.0 ? mix(vec3(0.94, 0.97, 1.0), vec3(1.0, 0.88, 0.70), warmth)
                              : mix(vec3(0.94, 0.97, 1.0), vec3(0.72, 0.84, 1.0), -warmth);
    float amb = luma(ambient);
    // A flake's colour: lit by the ambient light (a little brighter than the air, never grey on a
    // dark night), plus a lot of whatever lamps are near.
    vec3 lit = tint * (0.55 + 0.65 * amb) + hot * 2.6 * mix(vec3(1.0), tint, 0.4);
    lit *= 0.55 + 0.9 * brightness;

    // Far flakes are bright points; near discs are thin veils of light, so their opacity is low and
    // depends on how much light there is to scatter.
    float lamp = clamp(luma(hot) * 4.0, 0.0, 1.0);
    float o0 = 0.85 * a0;
    float o1 = 0.95 * a1;
    float o2 = 0.60 * a2;
    float o2b = (0.32 + 0.45 * lamp) * a2b;
    float o3 = (0.36 + 0.50 * lamp) * a3;
    float o4 = (0.28 + 0.45 * lamp) * a4;
    // Discs add light rather than cover: a defocused flake in front of a lamp is brighter than the
    // lamp's surroundings, never darker than what is behind it.
    vec3 add = lit * (o2 * 0.35 + o2b + o3 + o4) * 0.85;
    c = 1.0 - (1.0 - c) * (1.0 - clamp(add, 0.0, 1.0));
    float cover = 1.0 - (1.0 - o0) * (1.0 - o1) * (1.0 - o2 * 0.65);
    c = mix(c, max(c, lit * 1.1 + 0.08), clamp(cover, 0.0, 1.0));
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
