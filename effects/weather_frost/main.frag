#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform float growth;
uniform vec3 frostColor;
uniform float crystal;
uniform float blur;
uniform float sparkle;
uniform float cold;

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

// Distance to the nearest of a jittered set of points: the facets of ice crystals.
vec2 voronoi(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    float d1 = 8.0;
    float d2 = 8.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 g = vec2(float(x), float(y));
            vec2 o = hash22(i + g);
            float d = length(g + o - f);
            if (d < d1) { d2 = d1; d1 = d; }
            else if (d < d2) { d2 = d; }
        }
    }
    return vec2(d1, d2);
}

void main()
{
    vec2 uv = v_texCoord;
    float t = wxTime();
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);

    // Frost creeps in from the edges and corners of the glass.
    vec2 e = min(uv, 1.0 - uv) * vec2(aspect, 1.0);
    float edge = min(e.x, e.y);
    float corner = length(max(vec2(0.25) - e, 0.0));
    float field = fbm(p * 4.0) * 0.22 + fbm(p * 13.0) * 0.08;
    float reach = growth * 0.22;
    float cover = smoothstep(reach + 0.02, reach - 0.12, edge - field - corner * 0.6);

    vec2 v = voronoi(p * mix(18.0, 40.0, crystal));
    float facet = smoothstep(0.0, 0.08, v.y - v.x);
    float veins = 1.0 - facet;
    float fern = fbm(p * 30.0 + v.x * 2.0);

    // Frosted glass scatters what is behind it.
    vec3 behind = vec3(0.0);
    float r = blur * 0.012 * cover;
    for (int k = 0; k < 8; ++k) {
        float a = float(k) * 0.785398 + v.x * 3.0;
        behind += texture(u_currentTexture, uv + vec2(cos(a) / aspect, sin(a)) * r * (0.5 + 0.5 * float(k % 2))).rgb;
    }
    behind /= 8.0;
    vec4 src = texture(u_currentTexture, uv);
    vec3 c = mix(src.rgb, behind, cover);
    float l = luma(c);
    c = mix(c, mix(vec3(l), c, 0.6) * vec3(0.94, 0.99, 1.08), cold);

    // Ridged noise draws thin branching lines, like the ferns frost leaves on a window.
    float r1 = 1.0 - abs(2.0 * fbm(p * 9.0 + v.x) - 1.0);
    float r2 = 1.0 - abs(2.0 * fbm(p * 23.0 + 5.0) - 1.0);
    float ferns = pow(r1, 10.0) * 0.8 + pow(r2, 14.0) * 0.6;
    float ice = cover * (0.26 + crystal * (0.55 * ferns + 0.12 * veins) + 0.14 * fern);
    c = mix(c, frostColor, clamp(ice, 0.0, 0.92));
    // Glints that come and go as the light shifts.
    float g = hash12(floor(p * 220.0));
    float tw = 0.5 + 0.5 * cos(t * (2.0 + 3.0 * g) + g * 40.0);
    c += sparkle * cover * smoothstep(0.985, 1.0, g) * tw * 0.9;
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
