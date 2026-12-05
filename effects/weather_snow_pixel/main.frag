#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform float amount;
uniform float block;
uniform float speed;
uniform float wind;
uniform vec3 flakeColor;
uniform vec3 shadeColor;
uniform float pixelate;
uniform float poster;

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
    vec3 c = retroPicture(uv, block, pixelate, poster);
    vec2 g = floor(vec2(uv.x * aspect, uv.y) / block);
    float rows = 1.0 / block;
    // Three sizes of flake: 1, 2 and 3 big pixels across, falling at different speeds.
    for (int L = 0; L < 3; ++L) {
        float fl = float(L);
        float sz = fl + 1.0;
        float cell = 7.0 + fl * 5.0;
        float fall = floor(mod(t * speed * rows * (0.10 + 0.07 * fl), 4096.0));
        float drift = floor(mod(t * wind * rows * (0.05 + 0.03 * fl), 4096.0));
        vec2 q = g - vec2(drift, fall);
        vec2 id = floor(q / cell);
        vec2 lp = q - id * cell;
        if (hash12(id + fl * 13.0) > amount * (0.9 - 0.2 * fl))
            continue;
        vec2 r = hash22(id + fl);
        // Sway: a column step left or right every second or so.
        float sway = floor(sin(t * (1.0 + r.x) + r.y * 6.28) * 1.5 + 0.5);
        vec2 o = floor(r * (cell - sz - 2.0)) + vec2(1.0 + sway, 1.0);
        vec2 k = lp - o;
        if (k.x >= 0.0 && k.y >= 0.0 && k.x < sz && k.y < sz) {
            // Big flakes are little plus shapes with a shaded corner.
            bool cornerCut = (sz == 3.0) && (k.x != 1.0 && k.y != 1.0);
            if (!cornerCut)
                c = (sz > 1.0 && k.x + k.y >= 2.0 * sz - 2.0) ? shadeColor : flakeColor;
        }
    }
    fragColor = vec4(clamp(c, 0.0, 1.0), texture(u_currentTexture, uv).a);
}
