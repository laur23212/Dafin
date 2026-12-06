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
uniform float spin;
uniform float wind;
uniform vec3 flakeColor;
uniform vec3 outlineColor;
uniform float outline;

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

float segDist(vec2 p, vec2 a, vec2 b)
{
    vec2 pa = p - a;
    vec2 ba = b - a;
    float h = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0);
    return length(pa - ba * h);
}

// Distance to a six-armed snowflake of radius R, arms of half-width w.
float flakeDist(vec2 d, float R, float w)
{
    float a = atan(d.y, d.x);
    float sector = mod(a + 0.5236, 1.0472) - 0.5236;
    vec2 q = length(d) * vec2(cos(sector), abs(sin(sector)));
    float arm = segDist(q, vec2(0.0), vec2(R, 0.0));
    float br1 = segDist(q, vec2(0.5 * R, 0.0), vec2(0.5 * R, 0.0) + vec2(0.5, 0.866) * 0.3 * R);
    float br2 = segDist(q, vec2(0.75 * R, 0.0), vec2(0.75 * R, 0.0) + vec2(0.5, 0.866) * 0.18 * R);
    float hub = length(d) - 0.16 * R;
    return min(min(arm, min(br1, br2)) - w, hub);
}

void main()
{
    vec2 uv = v_texCoord;
    float t = wxTime();
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float px = 1.0 / max(u_resolution.y, 1.0);
    vec4 src = texture(u_currentTexture, uv);
    vec3 c = src.rgb;
    vec2 p = vec2(uv.x * aspect, uv.y);

    // Three depths: small faint flakes far back, larger bolder ones in front, so the snowfall has
    // depth instead of a flat layer of identical stickers. Far flakes fall and spin slower.
    for (int L = 0; L < 3; ++L) {
        float fl = float(L);
        float cell = (0.055 + 0.055 * fl) * size;
        float fall = 0.035 + 0.035 * fl;
        vec2 q = p - vec2(mod(t * wind * (0.03 + 0.03 * fl), 256.0), mod(t * speed * fall, 256.0));
        vec2 id = floor(q / cell);
        vec2 f = q - id * cell;
        if (hash12(id + fl * 31.0) > amount * (1.0 - 0.18 * fl))
            continue;
        vec2 r = hash22(id + fl * 3.0);
        vec2 centre = cell * (0.3 + 0.4 * r);
        centre.x += sin(t * (0.5 + 0.6 * r.y) + r.x * 6.28) * cell * 0.12;
        float R = cell * (0.13 + 0.14 * r.y * r.y);
        float ang = t * spin * (r.x - 0.5) * (1.2 + fl * 0.5) + r.y * 6.28;
        vec2 d = f - centre;
        d = mat2(cos(ang), -sin(ang), sin(ang), cos(ang)) * d;
        float w = R * 0.07;
        float dist = flakeDist(d, R, w);
        float ow = (0.0008 + 0.0022 * outline) * size * (0.6 + 0.4 * fl);
        float alpha = 0.55 + 0.225 * fl;
        c = mix(c, outlineColor, alpha * (1.0 - smoothstep(ow - px, ow + px, dist)));
        c = mix(c, flakeColor, alpha * (1.0 - smoothstep(-px, px, dist)));
    }
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
