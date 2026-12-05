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
float splashField(vec2 uv, float t, float density)
{
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float px = 1.0 / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);
    float acc = 0.0;
    for (int g = 0; g < 2; ++g) {
        float fg = float(g);
        float cell = 0.028 + 0.02 * fg;
        vec2 id0 = floor(p / cell);
        for (int j = -1; j <= 0; ++j) {
            for (int i = -1; i <= 1; ++i) {
                vec2 id = id0 + vec2(float(i), float(j));
                float h = hash12(id + 17.0 * fg);
                float slotLen = 0.22 + 0.12 * h;
                float tt = t + h * 5.0;
                float slot = floor(tt / slotLen);
                float age = fract(tt / slotLen);
                vec2 r = hash22(id * 1.7 + slot * 0.37 + fg);
                if (hash12(r + slot) > density * 0.2)
                    continue;
                vec2 centre = (id + 0.15 + 0.7 * r) * cell;
                vec2 cuv = vec2(centre.x / aspect, centre.y);
                vec4 s = texture(u_texture1, cuv);
                if (s.a < 0.45 || s.r > 0.3)
                    continue;
                // Nearer splashes are bigger; the ring is squashed by the ground's perspective.
                float size = mix(0.006, 0.03, s.g) * (0.7 + 0.6 * r.x);
                vec2 d = p - centre;
                float ringR = size * (0.25 + 0.9 * age);
                float ring = abs(length(d * vec2(1.0, 2.8)) - ringR);
                float ringA = (1.0 - smoothstep(0.0, max(size * 0.12, px), ring)) * (1.0 - age);
                // A crown of droplets thrown up on a short arc.
                float drops = 0.0;
                for (int k = 0; k < 3; ++k) {
                    float fk = float(k) - 1.0;
                    vec2 dp = vec2(fk * size * 0.9 * age, -size * 3.0 * (age - age * age) * (1.2 - abs(fk) * 0.4));
                    float dd = length(d - dp);
                    drops = max(drops, 1.0 - smoothstep(size * 0.08, size * 0.08 + px, dd));
                }
                acc = max(acc, max(ringA * 0.7, drops * 0.45 * (1.0 - age)));
            }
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
    vec3 wetC = pow(c, vec3(1.35)) * 0.8;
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

    // Rain in four depth layers. A layer only shows where the scene is farther than it,
    // so near things hide the distant rain.
    float density = clamp(amount, 0.0, 1.0) * 0.85;
    float slant = wind * 0.6;
    float vis0 = 1.0 - smoothstep(0.2, 0.32, near);
    float vis1 = 1.0 - smoothstep(0.4, 0.55, near);
    float vis2 = 1.0 - smoothstep(0.65, 0.8, near);
    float a = 0.0;
    a = max(a, 0.45 * vis0 * rainLayer(uv, t, 230.0, 1.3 * speed, 0.030 * dropLength, 0.0007, density, slant, 1.0));
    a = max(a, 0.55 * vis1 * rainLayer(uv, t, 130.0, 1.9 * speed, 0.048 * dropLength, 0.0010, density, slant, 2.0));
    a = max(a, 0.70 * vis2 * rainLayer(uv, t, 70.0, 2.7 * speed, 0.075 * dropLength, 0.0016, density * 0.8, slant, 3.0));
    a = max(a, 0.45 * rainLayer(uv, t, 28.0, 3.6 * speed, 0.120 * dropLength, 0.0030, density * 0.5, slant, 4.0));
    // Drops are lit by what is around them: brighter against dark, glinting near lamps.
    vec3 dropC = mix(skyC * 0.6 + 0.4, vec3(0.85, 0.9, 0.97), 0.5);
    dropC += lampC * glow * backlight * 2.0 + boltColor * e;
    c = mix(c, dropC, clamp(a * opacity * (0.55 + 0.6 * (1.0 - l) + glow * backlight * 2.0), 0.0, 1.0));

    // Splashes on the ground and on ledges.
    if (splashes > 0.0) {
        float sp = splashField(uv, t, clamp(amount, 0.0, 1.0) * splashes);
        c = mix(c, dropC * 1.1 + glow * lampC, clamp(sp * 0.75, 0.0, 1.0));
    }

    c = clamp(c, 0.0, 1.0);
    if (showAnalysis > 0.5)
        c = analysisView(src.rgb, S);
    fragColor = vec4(c, src.a);
}
