#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform sampler2D u_texture1; // scene: sky, nearness, lights, facing up
uniform sampler2D u_texture2; // lights: glow, reflections, open sky
uniform sampler2D u_texture3; // fog: r = scattered light, g = transmittance
uniform float kind;
uniform float density;
uniform float lowLying;
uniform float startAt;
uniform vec3 tint;
uniform float scale;
uniform float speed;
uniform float direction;
uniform float glow;
uniform float shafts;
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

vec4 palette(float k)
{
    if (k < 0.5) return vec4(0.80, 0.83, 0.86, 0.0);
    if (k < 1.5) return vec4(0.86, 0.90, 0.96, 0.0);
    if (k < 2.5) return vec4(0.62, 0.55, 0.42, 0.45);
    return vec4(0.80, 0.62, 0.42, 0.3);
}

// Fog upsampled along the picture's edges, so it does not bleed over a near silhouette.
vec2 fogAt(vec2 uv)
{
    // A wide joint-bilateral upsample: 5x5 taps of the half-size fog, weighted by how alike the
    // picture is, so the fog stops at real edges but small ragged spots in it melt away.
    vec2 ts = 1.5 / vec2(textureSize(u_texture3, 0));
    vec3 centre = texture(u_currentTexture, uv).rgb;
    vec2 sum = vec2(0.0);
    float wsum = 0.0;
    for (int y = -2; y <= 2; ++y) {
        for (int x = -2; x <= 2; ++x) {
            vec2 at = uv + vec2(float(x), float(y)) * ts;
            vec3 d = texture(u_currentTexture, at).rgb - centre;
            float w = exp(-dot(d, d) * 14.0 - float(x * x + y * y) * 0.12);
            sum += texture(u_texture3, at).rg * w;
            wsum += w;
        }
    }
    return sum / max(wsum, 1e-4);
}

void main()
{
    vec2 uv = v_texCoord;
    vec4 src = texture(u_currentTexture, uv);
    vec3 c = src.rgb;
    vec4 S = sceneAt(uv);
    vec2 F = fogAt(uv);
    float scatter = F.r;
    float T = F.g;
    vec4 pal = palette(kind);
    vec3 skyC = skyColour();
    // Fog takes on the light of the scene: mostly its own colour, partly the sky's.
    vec3 fogC = mix(pal.rgb, skyC * 1.05, 0.3) * tint;
    // Fog only scatters the light there is: at night it is dark and the lamps carry it.
    float ambient = 0.0;
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 4; ++i)
            ambient += luma(texture(u_currentTexture, vec2((float(i) + 0.5) / 4.0, (float(j) + 0.5) / 3.0)).rgb);
    ambient = max(ambient / 12.0, luma(skyC) * 0.8);
    fogC *= clamp(ambient * 2.2, 0.06, 1.0);
    vec4 L = texture(u_texture2, uv);

    // What is behind the fog is dimmed (absorbed) and replaced by scattered light.
    vec3 behind = c * mix(vec3(1.0), pal.rgb * 1.2, pal.a * (1.0 - T));
    c = behind * T + fogC * scatter;

    // Lamps bloom in the fog: the more fog, the wider the halo.
    vec3 lampC = vec3(1.0, 0.88, 0.7);
    // A wide halo as well: in thick fog a lamp lights a whole ball of air around it.
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float wide = 0.0;
    for (int k = 0; k < 12; ++k) {
        float a = float(k) * 0.5236;
        float r = (k % 2 == 0) ? 0.05 : 0.1;
        wide += texture(u_texture2, uv + vec2(cos(a) / aspect, sin(a)) * r).r;
    }
    wide /= 12.0;
    float halo = L.r * (0.5 + 2.4 * (1.0 - T)) + wide * 7.0 * (1.0 - T);
    c += lampC * halo * glow * mix(vec3(1.0), pal.rgb * 1.3, pal.a);

    // Light shafts: march towards the brightest open sky and gather light that is not blocked.
    if (shafts > 0.0) {
        vec2 sun = vec2(0.5, 0.2);
        float best = 0.0;
        vec2 acc = vec2(0.0);
        float wsum = 0.0;
        for (int j = 0; j < 4; ++j) {
            for (int i = 0; i < 6; ++i) {
                vec2 at = vec2((float(i) + 0.5) / 6.0, (float(j) + 0.5) / 7.0);
                vec4 s = texture(u_texture1, at);
                float b = s.r * pow(luma(texture(u_currentTexture, at).rgb), 4.0) + s.b;
                acc += at * b;
                wsum += b;
                best = max(best, b);
            }
        }
        if (wsum > 0.01) {
            sun = acc / wsum;
            // Only bright open sky and lamps send shafts; the start is jittered per pixel so the
            // rays come out as soft beams, not copies of the sky's edge.
            vec2 stepV = (sun - uv) / 24.0;
            float ray = 0.0;
            float decay = 1.0;
            vec2 at = uv + stepV * hash12(uv * u_resolution);
            for (int k = 0; k < 24; ++k) {
                at += stepV;
                vec4 s = texture(u_texture1, at);
                float b = max(luma(texture(u_currentTexture, at).rgb) - 0.45, 0.0) * 1.8;
                ray += (s.r * b + s.b) * decay;
                decay *= 0.93;
            }
            ray /= 12.0;
            c += fogC * 0.8 * ray * shafts * clamp(best * 2.0, 0.0, 1.0) * (0.25 + 0.75 * (1.0 - T));
        }
    }

    c = clamp(c, 0.0, 1.0);
    if (showAnalysis > 0.5)
        c = analysisView(src.rgb, S);
    fragColor = vec4(c, src.a);
}
