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
uniform vec3 dropColor;
uniform vec3 tailColor;
uniform float pixelate;
uniform float poster;
uniform float splashes;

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

    // Wind moves a drop one column sideways every few rows: stairs, not a smooth slant.
    float stepRows = wind == 0.0 ? 1e6 : 6.0 / abs(wind);
    float colShift = wind == 0.0 ? 0.0 : sign(wind) * floor(g.y / stepRows);
    float col = g.x - colShift;
    float cr = hash12(vec2(col, 3.0));
    // Only some columns carry rain, so the drops read as separate streaks in the rain.
    bool activeCol = hash12(vec2(col, 11.0)) < 0.10 + 0.30 * amount;
    // Whole blocks per frame step: drops jump, as on old consoles.
    float fallRows = floor(mod(t * speed * rows * (1.6 + 0.8 * cr), 4096.0));
    float y = g.y - fallRows + floor(cr * 400.0);
    float cellRows = 14.0;
    float cell = floor(y / cellRows);
    float inCell = y - cell * cellRows;
    float a = 0.0;
    vec3 col3 = dropColor;
    if (activeCol && hash12(vec2(col, cell)) < 0.30 + 0.45 * amount) {
        // A drop is a thin dash: a bright head block with a tail that fades out in steps, as
        // pixel art draws rain. Semi-transparent, so the picture stays readable behind it.
        float len = 3.0 + floor(hash12(vec2(cell, col) + 7.0) * 3.0);
        float start = floor(hash12(vec2(col, cell) + 2.0) * (cellRows - len));
        float k = inCell - start;
        if (k >= 0.0 && k < len) {
            float fromHead = len - 1.0 - k;
            col3 = fromHead < 0.5 ? dropColor : tailColor;
            a = fromHead < 0.5 ? 0.85 : (fromHead < 1.5 ? 0.6 : (fromHead < 2.5 ? 0.4 : 0.22));
        }
    }
    c = mix(c, col3, a);

    // Splashes: a little block "v" on the bottom rows now and then.
    if (splashes > 0.0 && uv.y > 0.82) {
        float slot = floor(t * 6.0);
        vec2 sc = vec2(floor(g.x / 4.0), floor(g.y / 3.0));
        float h = hash12(sc + slot * 1.7);
        if (h < 0.06 * splashes * (0.4 + amount)) {
            vec2 lp = g - vec2(sc.x * 4.0, sc.y * 3.0);
            float age = fract(t * 6.0);
            bool hit = (lp.y == 2.0 && lp.x == 1.0) || (age > 0.4 && lp.y == 1.0 && (lp.x == 0.0 || lp.x == 2.0));
            if (hit)
                c = mix(c, dropColor, 0.75);
        }
    }
    fragColor = vec4(clamp(c, 0.0, 1.0), texture(u_currentTexture, uv).a);
}
