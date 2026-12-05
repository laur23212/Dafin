#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform float amount;
uniform float dropLength;
uniform float speed;
uniform float wind;
uniform float opacity;
uniform vec3 dropColor;
uniform float mood;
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

// Four layers from far (fine, slow, faint) to near (thick, fast, soft).
float rainField(vec2 uv, float t, float density, float slant, float lenScale)
{
    float a = 0.0;
    a = max(a, 0.40 * rainLayer(uv, t, 230.0, 1.30 * speed, 0.030 * lenScale, 0.0007, density, slant, 1.0));
    a = max(a, 0.55 * rainLayer(uv, t, 130.0, 1.90 * speed, 0.048 * lenScale, 0.0010, density, slant, 2.0));
    a = max(a, 0.70 * rainLayer(uv, t, 70.0, 2.70 * speed, 0.075 * lenScale, 0.0016, density * 0.8, slant, 3.0));
    a = max(a, 0.45 * rainLayer(uv, t, 28.0, 3.60 * speed, 0.120 * lenScale, 0.0030, density * 0.5, slant, 4.0));
    return a;
}

void main()
{
    vec2 uv = v_texCoord;
    vec4 src = texture(u_currentTexture, uv);
    vec3 c = src.rgb;
    float t = wxTime();

    // Overcast: flatter, cooler, a little darker.
    float l = luma(c);
    vec3 grey = vec3(l);
    c = mix(c, mix(grey, c, 0.65) * vec3(0.92, 0.97, 1.05) * 0.86, mood);

    // Mist hangs low and thickens towards the bottom, where the spray is.
    float m = mist * (0.25 + 0.75 * smoothstep(0.35, 1.0, uv.y));
    m *= 0.75 + 0.25 * fbm(vec2(uv.x * 3.0 - t * 0.05, uv.y * 2.0));
    c = mix(c, vec3(0.70, 0.74, 0.79) * (0.6 + 0.5 * l), clamp(m * 0.6, 0.0, 1.0));

    float density = clamp(amount, 0.0, 1.0) * 0.85;
    float a = rainField(uv, t, density, wind * 0.6, dropLength);
    // Drops catch light: lift towards the drop colour, more where the picture behind is dark.
    vec3 lit = mix(dropColor, dropColor * 1.15, 1.0 - l);
    c = mix(c, lit, clamp(a * opacity * (0.6 + 0.6 * (1.0 - l)), 0.0, 1.0));
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
