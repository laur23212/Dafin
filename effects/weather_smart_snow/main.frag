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
uniform float flakeSize;
uniform float speed;
uniform float wind;
uniform float sway;
uniform float coverage;
uniform float capHeight;
uniform float sparkle;
uniform float cold;
uniform float haze;
uniform float useDepth;
uniform float showAnalysis;

// Smart Snow: falling snow in five depth slices that hide behind nearer things, snow settling on
// the ground, roofs and ledges, and haze growing with distance. Flakes and settled snow are lit by
// the light around them, so a night street stays a night street.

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
    float l = luma(c);
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);

    // The general light level, for settled snow and haze; the full light around a flake is read
    // below, only where there is a flake.
    vec3 ambient = wideAverage(uv, aspect, 0.08);
    float amb = luma(ambient);
    vec3 hot = max(ambient - vec3(0.55), vec3(0.0)) + texture(u_texture2, uv).r * vec3(1.0, 0.85, 0.6) * 0.5;

    // Winter light: a little less colour, cooler, shadows lifted by the light snow reflects.
    vec3 coldC = mix(vec3(l), c, 0.70) * vec3(0.95, 0.99, 1.05);
    coldC = coldC * 0.94 + 0.04;
    c = mix(c, coldC, cold);

    // Settled snow. Thickness grows with how much the surface faces up; where it is thin the
    // surface shows through in fine grains, and the edge of a patch is ragged, not blotchy. The
    // snow takes the light of the place it lies in (lamp pools, shade) and keeps the shading of
    // the surface beneath, so shapes still read.
    float settle = 0.0;
    if (coverage > 0.0) {
        float lumpy = fbm(p * vec2(9.0, 22.0)) * 0.65 + vnoise(p * 140.0) * 0.35;
        float thick = up * (0.55 + 0.9 * lumpy) * (0.35 + 1.1 * coverage) - (1.0 - coverage) * 0.55;
        settle = smoothstep(0.05, 0.42, thick);
        float shade = clamp(l / max(amb, 0.04), 0.55, 1.35);
        vec3 snowC = vec3(0.90, 0.94, 1.0) * (0.48 + 0.62 * amb) * mix(1.0, shade, 0.55) + hot * 1.6;
        c = mix(c, snowC, settle * 0.94);

        // Snow caps: a soft lip sitting on top of each ledge, drawn into the space just above it.
        if (capHeight > 0.0) {
            float cap = 0.0;
            float h = 0.003 + 0.010 * capHeight;
            // Snow stays on tops flatter than about 60 degrees: the edge between the open sky and
            // the thing below runs more across than down. Not on the steep sides of a tree crown.
            vec2 ts = 1.0 / vec2(textureSize(u_texture1, 0));
            float gxs = abs(texture(u_texture1, uv + vec2(ts.x * 1.5, h)).r - texture(u_texture1, uv + vec2(-ts.x * 1.5, h)).r);
            float gys = abs(texture(u_texture1, uv + vec2(0.0, h + ts.y * 1.5)).r - texture(u_texture1, uv + vec2(0.0, h - ts.y * 1.5)).r);
            float across = smoothstep(0.22, 0.45, gys / (gxs + gys + 1e-3));
            for (int k = 1; k <= 4; ++k) {
                float off = h * float(k) / 4.0;
                vec4 below = texture(u_texture1, uv + vec2(0.0, off));
                // Far ledges get thinner lips, as they are smaller in the frame.
                float reach = step(float(k), 1.0 + 3.0 * (0.25 + 0.75 * below.g));
                cap = max(cap, below.a * reach * (1.0 - up) * (1.0 - float(k - 1) / 4.0));
            }
            cap *= across;
            float wav = 0.65 + 0.35 * vnoise(p * 70.0);
            c = mix(c, snowC * 1.04, clamp(cap * wav * coverage * 1.3, 0.0, 0.85) * (1.0 - sky));
        }

        // Glints: a few tiny points on the settled snow catching the light, twinkling slowly.
        float g = hash12(floor(p * 420.0));
        float tw = 0.5 + 0.5 * cos(t * (0.8 + 1.5 * g) + g * 50.0);
        c += sparkle * settle * smoothstep(0.994, 1.0, g) * tw * (0.35 + 0.8 * amb);
    }

    // Falling snow thickens the air with distance: the colour of lit snow, drifting.
    vec3 airC = vec3(0.90, 0.93, 0.98) * (0.45 + 0.6 * amb) + hot * 0.8;
    float hz = haze * (0.35 + 0.65 * amount) * pow(1.0 - near, 1.3)
               * (0.65 + 0.35 * fbm(p * 2.0 - vec2(t * wind * 0.08, t * 0.03)));
    c = mix(c, airC, clamp(hz * 0.75, 0.0, 0.75));

    // Flakes in five depth slices; a slice shows only where the scene is farther away than it.
    float dens = clamp(amount, 0.0, 1.0);
    float s = flakeSize;
    float sp = speed;
    float wx = wind * 0.10;
    float vis0 = 1.0 - smoothstep(0.18, 0.30, near);
    float vis1 = 1.0 - smoothstep(0.35, 0.50, near);
    float vis2 = 1.0 - smoothstep(0.55, 0.70, near);
    float vis3 = 1.0 - smoothstep(0.75, 0.90, near);
    float a = 0.0;
    float f;
    f = vis0 * flakeLayer(p, t, 0.016, 0.0013 * s, 0.0, 0.045 * sp, wx * 0.35, sway, dens * 0.95, 1.0); a = a + 0.60 * f - a * 0.60 * f;
    f = vis1 * flakeLayer(p, t, 0.026, 0.0020 * s, 0.0, 0.070 * sp, wx * 0.50, sway, dens * 0.90, 2.0); a = a + 0.80 * f - a * 0.80 * f;
    f = vis2 * flakeLayer(p, t, 0.045, 0.0032 * s, 0.10, 0.110 * sp, wx * 0.70, sway, dens * 0.85, 3.0); a = a + 0.95 * f - a * 0.95 * f;
    f = vis3 * flakeLayer(p, t, 0.085, 0.0060 * s, 0.35, 0.190 * sp, wx * 1.00, sway, dens * 0.75, 4.0); a = a + 0.95 * f - a * 0.95 * f;
    f = flakeLayer(p, t, 0.180, 0.0150 * s, 0.85, 0.330 * sp, wx * 1.50, sway, dens * 0.55, 5.0); a = a + 0.55 * f - a * 0.55 * f;
    if (a > 0.002) {
        vec3 near3, hot3;
        airLight(uv, aspect, 0.12, near3, hot3);
        vec3 lit = vec3(0.96, 0.98, 1.0) * (0.74 + 0.40 * luma(near3)) + hot3 * 2.2;
        c = mix(c, lit, clamp(a, 0.0, 1.0));
    }

    c = clamp(c, 0.0, 1.0);
    if (showAnalysis > 0.5)
        c = analysisView(src.rgb, S);
    fragColor = vec4(c, src.a);
}
