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
uniform vec3 fillColor;
uniform vec3 outlineColor;
uniform float outline;
uniform float ground;
uniform float splashes;
uniform float tint;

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

// Approximate distance to a teardrop: a round bottom of radius r and a point 2.2 r above it.
// Distance from p to the segment a-b.
float segDist(vec2 p, vec2 a, vec2 b)
{
    vec2 ab = b - a;
    float h = clamp(dot(p - a, ab) / max(dot(ab, ab), 1e-9), 0.0, 1.0);
    return length(p - a - ab * h);
}

float dropDist(vec2 d, float r)
{
    float dc = length(d) - r;
    float h = 2.2 * r;
    float k = clamp(-d.y / h, 0.0, 1.0);
    float dCone = abs(d.x) - r * pow(1.0 - k, 1.4);
    dCone = max(dCone * 0.8, max(-d.y - h, d.y));
    return min(dc, dCone);
}

void main()
{
    vec2 uv = v_texCoord;
    float t = wxTime();
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float px = 1.0 / max(u_resolution.y, 1.0);
    vec4 src = texture(u_currentTexture, uv);
    vec3 c = mix(src.rgb, src.rgb * vec3(0.88, 0.95, 1.08), tint);

    vec2 p = vec2(uv.x * aspect, uv.y);
    float ow = (0.0015 + 0.004 * outline) * size;
    // Two depths: small faint drops behind, bigger bold ones in front with comic speed lines
    // above them, so the rain has depth and reads as falling, not as stickers on the glass.
    for (int L = 0; L < 2; ++L) {
        float fl = float(L);
        float cell = (0.065 + 0.05 * fl) * size;
        float col = floor(p.x / cell);
        float cr = hash12(vec2(col, 5.0 + fl * 11.0));
        float fall = mod(t * (0.6 + 0.35 * fl) * speed * (0.8 + 0.4 * cr), 256.0);
        vec2 q = vec2(p.x, p.y - fall + cr * 5.0);
        vec2 id = floor(q / vec2(cell, cell * 1.7));
        vec2 f = q - id * vec2(cell, cell * 1.7);
        if (hash12(id + 0.5 + fl * 7.0) >= amount * (1.0 - 0.2 * fl))
            continue;
        vec2 r2 = hash22(id + fl * 13.0);
        float r = cell * (0.10 + 0.07 * r2.y);
        vec2 centre = vec2(cell * (0.3 + 0.4 * r2.x), cell * 1.7 * 0.62);
        vec2 d = f - centre;
        float alpha = 0.6 + 0.4 * fl;
        float lw = ow * (0.6 + 0.4 * fl);
        // Speed lines: two short strokes trailing above the drop (front layer only).
        if (fl > 0.5) {
            for (int k = 0; k < 2; ++k) {
                float sx = (float(k) - 0.5) * r * 0.9;
                float y0 = -r * 2.0;
                float y1 = -r * (3.2 + 0.8 * float(k));
                float ld = segDist(d, vec2(sx, y0), vec2(sx, y1));
                c = mix(c, outlineColor, 0.55 * (1.0 - smoothstep(lw * 0.5 - px, lw * 0.5 + px, ld)));
            }
        }
        float dist = dropDist(d, r);
        float fillA = 1.0 - smoothstep(-px, px, dist);
        float lineA = 1.0 - smoothstep(lw - px, lw + px, dist);
        c = mix(c, outlineColor, lineA * alpha);
        c = mix(c, fillColor, fillA * alpha);
        // A white shine on the upper left of the drop.
        float shine = 1.0 - smoothstep(r * 0.22 - px, r * 0.22 + px, length(d - vec2(-0.35 * r, -0.25 * r)));
        c = mix(c, vec3(1.0), shine * fillA * alpha);
    }

    // Splashes on the ground line: two little arcs that open up and fade.
    if (splashes > 0.0) {
        float slotLen = 0.5;
        for (int k = 0; k < 2; ++k) {
            float tt = t + float(k) * 0.25;
            float slot = floor(tt / slotLen);
            float age = fract(tt / slotLen);
            float sw = 0.12 * size;
            float sx = floor(p.x / sw);
            vec2 h = hash22(vec2(sx, slot + float(k) * 9.0));
            if (h.x < splashes * amount * 0.8) {
                vec2 sp = vec2((sx + 0.25 + 0.5 * h.y) * sw, ground);
                vec2 d = p - sp;
                float rad = (0.01 + 0.03 * age) * size;
                float ring = abs(length(d * vec2(1.0, 1.8)) - rad);
                // Only the upper half: a crown, not a circle.
                float crown = (1.0 - smoothstep(ow * 0.6, ow * 0.6 + px, ring)) * step(d.y, 0.0) * step(0.25, abs(d.x) / max(rad, 1e-4));
                float fade = 1.0 - age;
                c = mix(c, outlineColor, crown * fade);
            }
        }
    }
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
