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

// Coverage of one layer of flakes. size and cell are in frame heights.
float snowLayer(vec2 uv, float t, float cell, float size, float fallSpeed, float soft,
                float density, float windX, float swayAmt, float streak, float seed)
{
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float px = 1.0 / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);
    p.x -= mod(t * windX, 256.0);
    p.y -= mod(t * fallSpeed, 256.0);
    vec2 g = p / cell;
    vec2 id = floor(g);
    vec2 f = fract(g);
    float acc = 0.0;
    // Neighbouring cells too, so a swaying flake is never cut at its cell edge.
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            vec2 n = id + vec2(float(i), float(j));
            float h = hash12(n + seed * 3.17);
            if (h > density)
                continue;
            vec2 r = hash22(n * 1.13 + seed);
            float ph = r.x * 6.2831;
            vec2 centre = vec2(float(i), float(j)) + 0.5 + (r - 0.5) * 0.6;
            centre.x += swayAmt * 0.35 * sin(t * (0.8 + r.y) + ph);
            vec2 d = (f - centre) * cell;
            // Blizzard: smear flakes along their motion.
            vec2 dir = normalize(vec2(windX, fallSpeed) + 1e-4);
            float along = dot(d, dir);
            float across = dot(d, vec2(-dir.y, dir.x));
            along /= 1.0 + streak * 6.0;
            float rad = size * (0.6 + 0.8 * hash11(h * 57.0));
            float dist = length(vec2(along, across));
            float edge = max(rad * soft, px);
            acc = max(acc, (1.0 - smoothstep(rad - edge, rad + edge, dist)) * (0.6 + 0.4 * r.y));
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

    // Winter light: pale, cool, low colour.
    vec3 coldC = mix(vec3(l), c, 0.55) * vec3(0.94, 0.98, 1.06);
    coldC = mix(coldC, vec3(0.85, 0.88, 0.93), 0.12 * sky);
    c = mix(c, coldC, cold);

    // Settled snow: on everything that faces up, patchy where it is thin. Keeps the light and
    // shade of the surface underneath so shapes still read.
    float patches = fbm(p * 14.0) * 0.6 + fbm(p * 55.0) * 0.4;
    float settle = smoothstep(1.0 - coverage * 1.1, 1.0 - coverage * 1.1 + 0.2, up * (0.35 + 0.8 * patches));
    settle *= 0.9;
    vec3 snowC = mix(vec3(0.74, 0.79, 0.88), vec3(0.98, 0.99, 1.0), smoothstep(0.05, 0.75, l * 0.7 + 0.3));
    c = mix(c, snowC, coverage > 0.0 ? clamp(settle, 0.0, 0.95) : 0.0);

    // Snow caps: a rounded lip of snow sitting on top of each ledge, drawn into the space above.
    if (capHeight > 0.0 && coverage > 0.0) {
        float cap = 0.0;
        float h = 0.004 + 0.012 * capHeight;
        for (int k = 1; k <= 4; ++k) {
            float off = h * float(k) / 4.0;
            vec4 below = texture(u_texture1, uv + vec2(0.0, off));
            float lip = below.a * (1.0 - below.r * 0.0) * step(below.a, 1.0);
            // Only where this pixel itself is not a surface (it is the air above the ledge).
            cap = max(cap, lip * (1.0 - up) * (1.0 - float(k - 1) / 4.0));
        }
        float wav = 0.7 + 0.3 * vnoise(p * 90.0);
        c = mix(c, snowC, clamp(cap * wav * coverage * 1.4, 0.0, 0.9));
    }

    // Glints on the snow.
    float g = hash12(floor(p * 300.0));
    float tw = 0.5 + 0.5 * cos(t * (1.5 + 2.0 * g) + g * 50.0);
    c += sparkle * settle * smoothstep(0.992, 1.0, g) * tw * 0.8;

    // Falling snow thickens the air with distance.
    float hz = haze * (0.4 + 0.6 * amount) * pow(1.0 - near, 1.3) * (0.7 + 0.3 * fbm(p * 2.0 - vec2(t * wind * 0.1, t * 0.03)));
    c = mix(c, vec3(0.86, 0.89, 0.94), clamp(hz, 0.0, 0.8));

    // Flakes in four layers; a layer shows only where the scene is farther away.
    float density = clamp(amount, 0.0, 1.0);
    float sz = flakeSize;
    float wx = wind * 0.35;
    float vis0 = 1.0 - smoothstep(0.2, 0.32, near);
    float vis1 = 1.0 - smoothstep(0.4, 0.55, near);
    float vis2 = 1.0 - smoothstep(0.65, 0.8, near);
    float a = 0.0;
    a = max(a, 0.55 * vis0 * snowLayer(uv, t, 0.022, 0.0018 * sz, 0.05 * speed, 0.6, density, wx * 0.5, sway, 0.0, 1.0));
    a = max(a, 0.70 * vis1 * snowLayer(uv, t, 0.040, 0.0030 * sz, 0.08 * speed, 0.5, density * 0.9, wx * 0.7, sway, 0.0, 2.0));
    a = max(a, 0.85 * vis2 * snowLayer(uv, t, 0.075, 0.0055 * sz, 0.13 * speed, 0.45, density * 0.7, wx, sway, 0.0, 3.0));
    a = max(a, 0.55 * snowLayer(uv, t, 0.160, 0.0130 * sz, 0.22 * speed, 0.9, density * 0.45, wx * 1.4, sway, 0.0, 4.0));
    c = mix(c, vec3(0.97, 0.98, 1.0), clamp(a, 0.0, 1.0));

    c = clamp(c, 0.0, 1.0);
    if (showAnalysis > 0.5)
        c = analysisView(src.rgb, S);
    fragColor = vec4(c, src.a);
}
