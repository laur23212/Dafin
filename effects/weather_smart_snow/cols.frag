#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;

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

vec3 srcAt(vec2 uv) { return texture(u_currentTexture, clamp(uv, vec2(0.001), vec2(0.999))).rgb; }

// Average of a small block of source pixels around uv (four bilinear taps a pixel apart), so film
// grain and compression noise do not count as texture.
vec3 blockAt(vec2 uv)
{
    vec2 tx = 1.0 / vec2(textureSize(u_currentTexture, 0));
    return 0.25 * (srcAt(uv + tx * vec2(-1.0, -1.0)) + srcAt(uv + tx * vec2(1.0, -1.0))
                 + srcAt(uv + tx * vec2(-1.0, 1.0)) + srcAt(uv + tx * vec2(1.0, 1.0)));
}

// How free of fine texture and edges the picture is at uv: soft cloud edges, gradients and
// grain still count as smooth.
float smoothAt(vec2 uv)
{
    float o = 0.004;
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec3 a = blockAt(uv + vec2(o / aspect, 0.0));
    vec3 b = blockAt(uv - vec2(o / aspect, 0.0));
    vec3 d = blockAt(uv + vec2(0.0, o));
    vec3 e = blockAt(uv - vec2(0.0, o));
    float busy = length(a - b) + length(d - e);
    return 1.0 - smoothstep(0.035, 0.13, busy);
}

// How much the picture at uv looks like open sky: smooth, and either bluish, bright and pale,
// or dark and empty (a night sky). Sky is rarely at the very bottom.
float skyLike(vec2 uv)
{
    vec3 c = srcAt(uv);
    float l = luma(c);
    float mx = max(c.r, max(c.g, c.b));
    float sat = (mx - min(c.r, min(c.g, c.b))) / (mx + 1e-3);
    float blueish = smoothstep(-0.02, 0.12, c.b - max(c.r, c.g) * 0.9);
    float pale = smoothstep(0.35, 0.7, l) * (1.0 - smoothstep(0.3, 0.6, sat));
    // Dark and empty reads as night sky only in the upper part: low down it is a dark road.
    float night = (1.0 - smoothstep(0.03, 0.12, l)) * (1.0 - smoothstep(0.5, 0.75, uv.y));
    float bright = smoothstep(0.42, 0.62, l);
    float cue = max(max(blueish, bright), max(pale, night));
    return smoothAt(uv) * (0.15 + 0.85 * cue) * (1.0 - smoothstep(0.75, 0.95, uv.y));
}

void main()
{
    float x = v_texCoord.x;
    float bottom = 0.0;
    float misses = 0.0;
    bool started = false;
    vec3 last = vec3(0.0);
    // Walk down from the top. The sky may start a little below the edge (a window frame, a
    // gutter). Once found, it goes on while the picture looks like sky, or stays smooth and
    // changes colour only gradually (a dusk gradient). Three misses in a row end it, so a wire
    // or a thin branch crossing it does not.
    for (int i = 0; i < 64; ++i) {
        float y = (float(i) + 0.5) / 64.0;
        vec2 at = vec2(x, y);
        vec3 c = srcAt(at);
        bool hit = skyLike(at) > 0.55;
        if (!hit && started && misses < 0.5)
            hit = smoothAt(at) > 0.7 && distance(c, last) < 0.06 && y < 0.75;
        if (hit) {
            bottom = y + 0.5 / 64.0;
            misses = 0.0;
            started = true;
            last = c;
        } else if (started) {
            misses += 1.0;
            if (misses >= 3.0)
                break;
        } else if (y > 0.15) {
            break;
        }
    }
    fragColor = vec4(bottom, 0.0, 0.0, 1.0);
}
