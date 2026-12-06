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

// The nearest jittered point's own random value: which crystal domain p is in.
float domainId(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    float d1 = 8.0;
    float id = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 g = vec2(float(x), float(y));
            float d = length(g + hash22(i + g) - f);
            if (d < d1) { d1 = d; id = hash12(i + g + 0.37); }
        }
    }
    return id;
}

// Ice needles: fine parallel lines along a direction, broken into dashes, as frost grows.
float needles(vec2 p, float ang, float scale)
{
    vec2 dir = vec2(cos(ang), sin(ang));
    vec2 q = vec2(dot(p, dir), dot(p, vec2(-dir.y, dir.x))) * scale;
    float n = vnoise(q * vec2(2.5, 38.0)) * 0.7 + vnoise(q * vec2(5.0, 80.0)) * 0.3;
    float ridge = 1.0 - abs(2.0 * n - 1.0);
    return pow(ridge, 7.0);
}

void main()
{
    vec2 uv = v_texCoord;
    float t = wxTime();
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec2 p = vec2(uv.x * aspect, uv.y);
    vec4 src = texture(u_currentTexture, uv);

    // Frost creeps in from the edges of the glass, most from the corners, in irregular fronts
    // with fingers reaching further in. Distance to the edge is rounded at the corners and
    // warped by large-scale noise, so the frost has no straight inner border.
    vec2 e = min(uv, 1.0 - uv) * vec2(aspect, 1.0);
    float k = 0.18;
    float hm = clamp(0.5 + 0.5 * (e.y - e.x) / k, 0.0, 1.0);
    float edge = mix(e.y, e.x, hm) - k * hm * (1.0 - hm);             // smooth min of e.x, e.y
    float corner = exp(-length(e) / 0.22);
    vec2 w = vec2(fbm(p * 1.6 + 3.1), fbm(p * 1.6 + 7.7)) - 0.5;
    float front = fbm(p * 2.4 + w * 1.5) * 0.36 + fbm(p * 7.0 + w * 3.0) * 0.10;
    float reach = growth * 0.36;
    float d = edge - corner * 0.16 * (0.5 + growth) - (front - 0.23);
    // Thickness: thick and opaque at the edge, thinning to a faint bloom at the front.
    float thick = smoothstep(reach + 0.03, reach - 0.22, d) * step(0.001, growth);
    float cover = smoothstep(0.0, 0.55, thick);

    // Domain borders curve and wander, as frost fronts meet.
    vec2 bend = vec2(fbm(p * 5.0 + 1.3), fbm(p * 5.0 + 8.1)) - 0.5;
    vec2 v = voronoi(p * mix(10.0, 26.0, crystal) + w * 2.0 + bend * 1.6);

    // Frosted glass scatters what is behind it, more where the frost is thick.
    vec3 behind = vec3(0.0);
    float r = blur * 0.014 * cover;
    for (int i = 0; i < 12; ++i) {
        float a = float(i) * 2.39996 + v.x * 2.0;
        float rr = r * sqrt((float(i) + 0.5) / 12.0);
        behind += texture(u_currentTexture, uv + vec2(cos(a) / aspect, sin(a)) * rr).rgb;
    }
    behind /= 12.0;
    vec3 c = mix(src.rgb, behind, cover);
    float l = luma(c);
    c = mix(c, mix(vec3(l), c, 0.65) * vec3(0.95, 0.99, 1.06), cold);

    // Ice is lit from behind: it glows with the light coming through the glass, so frost over a
    // dark night stays dim and over a lamp it shines.
    float behindL = luma(behind);
    vec3 iceC = frostColor * (0.62 + 0.50 * behindL) + max(behind - 0.6, 0.0) * 0.8;

    // Crystal domains: each patch of ice grows its own set of parallel needles, mostly pointing
    // in from the edge, with bright spines where domains meet.
    float cellScale = mix(10.0, 26.0, crystal);
    vec2 cp = p * cellScale + w * 2.0 + bend * 1.6;
    float dom = domainId(cp);
    vec2 inward = normalize(vec2(0.5 * aspect, 0.5) - p + 1e-4);
    float ang = atan(inward.y, inward.x) + (dom - 0.5) * 2.2;
    float lines1 = needles(p, ang, 9.0);
    float lines2 = needles(p + 0.31, ang + 1.05, 13.0) * step(0.55, dom);
    float spines = (1.0 - smoothstep(0.0, 0.04, v.y - v.x)) * (0.3 + 0.7 * vnoise(p * 40.0));
    float grain = vnoise(p * 260.0) * 0.5 + vnoise(p * 90.0) * 0.5;
    float milk = 0.10 + 0.42 * thick * thick;              // the frosted bloom
    float lines = crystal * (0.60 * max(lines1, lines2 * 0.8) + 0.25 * spines) * smoothstep(0.1, 0.6, thick);
    float ice = cover * (milk * (0.85 + 0.3 * grain) + lines);
    c = mix(c, iceC, clamp(ice, 0.0, 0.92));
    float ferns = lines1;

    // Glints that come and go as the light shifts, only on the crystals.
    float g = hash12(floor(p * 260.0));
    float tw = 0.5 + 0.5 * cos(t * (1.5 + 2.5 * g) + g * 40.0);
    c += sparkle * cover * smoothstep(0.988, 1.0, g) * tw * (0.3 + 0.7 * ferns) * (0.4 + 0.8 * behindL);
    fragColor = vec4(clamp(c, 0.0, 1.0), src.a);
}
