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

// Streak coverage (0..1) of one rain layer at uv.
//   cols   streak columns per frame height     speed  frame heights per second
//   len    streak length (frame heights)       width  streak width (frame heights)
//   slant  horizontal drift per unit of fall   seed   decorrelates layers
float rainLayer(vec2 uv, float t, float cols, float speed, float len, float width,
                float density, float slant, float seed)
{
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float px = 1.0 / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);
    // Shear space so streaks lean with the wind and fall along the lean.
    p.x -= p.y * slant;
    float colW = 1.0 / cols;
    float col = floor(p.x / colW);
    float cr = hash12(vec2(col, seed));
    // Each column falls at its own pace and phase, which hides the grid.
    float fall = mod(t * speed * (0.85 + 0.3 * cr), 256.0);
    float cellH = len * 2.6;
    float y = p.y - fall + cr * 13.0;
    float row = floor(y / cellH);
    float fy = fract(y / cellH);
    vec2 id = vec2(col, row);
    float h = hash12(id + seed * 7.31);
    if (h > density)
        return 0.0;
    vec2 r = hash22(id * 1.37 + seed);
    float xoff = 0.2 + 0.6 * r.x;
    float dx = (fract(p.x / colW) - xoff) * colW / sqrt(1.0 + slant * slant);
    float start = r.y * (1.0 - 1.0 / 2.6);
    float s = (fy - start) * 2.6;
    if (s < 0.0 || s > 1.0)
        return 0.0;
    // Faint tail at the top, brighter head at the bottom.
    float along = smoothstep(0.0, 0.55, s) * (1.0 - smoothstep(0.88, 1.0, s));
    float w = max(width, px);
    float across = 1.0 - smoothstep(w * 0.5, w * 0.5 + px, abs(dx));
    // Streaks thinner than a pixel fade instead of flickering.
    return along * across * min(1.0, width / px) * (0.55 + 0.45 * hash11(h * 91.0));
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

    // Storm light: dark, flat, blue-grey.
    c = mix(c, mix(vec3(l), c, 0.5) * vec3(0.86, 0.92, 1.02) * 0.62, darkness);

    // Heavy clouds roll across the top of the frame.
    float cl = fbm(vec2(uv.x * 2.2 - t * 0.03, uv.y * 3.0 + t * 0.01));
    float top = 1.0 - smoothstep(0.0, 0.65, uv.y);
    c *= 1.0 - clouds * top * smoothstep(0.35, 0.8, cl) * 0.55;

    float slot;
    float e = strikeEnvelope(t, lightning, float(seed), slot) * flash;
    // The flash lights the sky most and the ground least.
    vec3 flashLight = boltColor * e * (0.35 + 0.65 * top);
    c += flashLight * (0.35 + 0.65 * l);

    float m = mist * (0.3 + 0.7 * smoothstep(0.3, 1.0, uv.y));
    m *= 0.7 + 0.3 * fbm(vec2(uv.x * 4.0 - t * 0.25, uv.y * 3.0 - t * 0.1));
    c = mix(c, vec3(0.55, 0.58, 0.62) * (0.7 + 0.6 * e), clamp(m * 0.55, 0.0, 1.0));

    float gust = gusts * (vnoise(vec2(t * 0.35, 2.0)) - 0.5) * 1.2;
    float slant = (wind + gust) * 0.7;
    float density = clamp(amount, 0.0, 1.0);
    float a = 0.0;
    a = max(a, 0.40 * rainLayer(uv, t, 260.0, 1.5 * speed, 0.040, 0.0007, density, slant, 11.0));
    a = max(a, 0.55 * rainLayer(uv, t, 150.0, 2.2 * speed, 0.060, 0.0011, density, slant, 12.0));
    a = max(a, 0.70 * rainLayer(uv, t, 80.0, 3.0 * speed, 0.095, 0.0017, density * 0.9, slant, 13.0));
    a = max(a, 0.50 * rainLayer(uv, t, 32.0, 4.0 * speed, 0.150, 0.0032, density * 0.6, slant, 14.0));
    vec3 drop = mix(vec3(0.78, 0.82, 0.88), boltColor, clamp(e, 0.0, 1.0));
    c = mix(c, drop * (0.8 + 0.6 * e), clamp(a * opacity * (0.7 + 0.5 * (1.0 - l)), 0.0, 1.0));

    if (bolt > 0.5 && e > 0.01) {
        float bottom = 0.45 + 0.25 * hash12(vec2(slot, 4.0 + float(seed)));
        float b = boltShape(uv, slot, float(seed), bottom);
        c += boltColor * b * clamp(e * 1.3, 0.0, 1.0);
    }
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
