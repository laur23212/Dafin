#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform float density;
uniform float block;
uniform vec3 fogColor;
uniform float height;
uniform float speed;
uniform float levels;
uniform float pixelate;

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

// Ordered dithering thresholds (Bayer), for the retro styles.
float bayer2(vec2 a) { a = floor(a); return fract(a.x / 2.0 + a.y * a.y * 0.75); }
float bayer4(vec2 a) { return bayer2(0.5 * a) * 0.25 + bayer2(a); }
float bayer8(vec2 a) { return bayer4(0.5 * a) * 0.25 + bayer2(a); }

// Block grid in frame heights: `block` is one big pixel. Returns the block's centre uv.
vec2 blockUv(vec2 uv, float block)
{
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec2 g = vec2(uv.x * aspect, uv.y) / block;
    vec2 c = (floor(g) + 0.5) * block;
    return vec2(c.x / aspect, c.y);
}

vec3 posterize(vec3 c, float levels) { return floor(c * levels + 0.5) / levels; }

// The picture behind a retro effect: optionally pixelated and reduced to a few levels.
vec3 retroPicture(vec2 uv, float block, float pixelate, float poster)
{
    vec3 c = texture(u_currentTexture, uv).rgb;
    vec3 b = texture(u_currentTexture, blockUv(uv, block)).rgb;
    c = mix(c, b, step(0.5, pixelate));
    return mix(c, posterize(c, 6.0), poster);
}

void main()
{
    vec2 uv = v_texCoord;
    float t = wxTime();
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec3 c = retroPicture(uv, block, pixelate, 0.0);
    vec2 g = floor(vec2(uv.x * aspect, uv.y) / block);
    vec2 buv = blockUv(uv, block);
    // Fog is worked out per big pixel and moves a whole pixel at a time.
    float stepT = floor(t * 8.0) / 8.0;
    vec2 p = vec2(buv.x * aspect, buv.y);
    float banks = fbm(p * 2.2 + vec2(stepT * speed * 0.12, 0.0)) * 0.6 + fbm(p * 1.1 - vec2(stepT * speed * 0.05, 1.7)) * 0.6;
    float vertical = mix(1.0, smoothstep(0.15, 0.95, buv.y), height);
    float fog = clamp(density * vertical * (0.35 + banks), 0.0, 1.0);
    // Quantise to a few flat bands with blocky edges, as retro games drew fog layers. Only the
    // single row of blocks along a band's edge is dithered (checkered), never whole areas, so the
    // fog reads as soft layers rather than a screen door.
    float lv = max(levels, 2.0) - 1.0;
    float f = fog * lv;
    float base = floor(f);
    float fr = f - base;
    float nearEdge = step(0.47, fr) * step(fr, 0.53);
    float q = (base + step(0.5, fr) * (1.0 - nearEdge) + nearEdge * step(0.5, bayer2(g))) / lv;
    c = mix(c, fogColor, clamp(q, 0.0, 1.0) * 0.82);
    fragColor = vec4(clamp(c, 0.0, 1.0), texture(u_currentTexture, uv).a);
}
