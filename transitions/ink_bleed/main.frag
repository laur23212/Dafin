#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;

uniform sampler2D u_currentTexture; // pass input 0
uniform sampler2D u_fromTexture;    // outgoing clip layer
uniform sampler2D u_toTexture;      // incoming clip layer
uniform vec2 u_resolution;
uniform float u_progress;           // 0..1 across the transition window

// Integer grid hash — the float fract() form of this can differ by an LSB
// across scrubs on Apple's GL, which made ink_bleed fail the determinism test.
float hash21(vec2 p) {
    uvec2 ip = uvec2(ivec2(floor(p)));
    uint n = ip.x * 1597334677u ^ ip.y * 3812015801u;
    n ^= n << 13u;
    n *= 1274126177u;
    return float(n) * (1.0 / 4294967296.0);
}

float valueNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p) {
    float v = 0.0;
    float amp = 0.5;
    for (int i = 0; i < 5; ++i) {
        v += amp * valueNoise(p);
        p *= 2.02;
        amp *= 0.5;
    }
    return v;
}

float aspectRatio() { return u_resolution.x / max(u_resolution.y, 1.0); }

uniform float scale;
uniform float distort;
uniform float darkness;
uniform float softness;
uniform vec3 inkColor;

// Three drops; distance to the nearest.
float dropDistance(vec2 p, float aspect) {
    vec2 c1 = vec2(0.30 * aspect, 0.35);
    vec2 c2 = vec2(0.78 * aspect, 0.62);
    vec2 c3 = vec2(0.52 * aspect, 0.18);
    return min(min(distance(p, c1), distance(p, c2)), distance(p, c3));
}

void main() {
    vec2 uv = v_texCoord;
    float aspect = aspectRatio();
    vec2 p = vec2(uv.x * aspect, uv.y);

    // The drops spread into each other, their fronts chewed up by fbm.
    float d = dropDistance(p, aspect);
    float n = fbm(uv * scale) - 0.5;

    // The front travels from just before the drops to just past the farthest corner, with room for
    // the rim on both sides, so it moves from the first frame to the last at any softness and shape.
    float farthest = max(max(dropDistance(vec2(0.0), aspect), dropDistance(vec2(aspect, 0.0), aspect)),
                         max(dropDistance(vec2(0.0, 1.0), aspect), dropDistance(vec2(aspect, 1.0), aspect)));
    float reach = softness * 3.0;
    float prog = clamp(u_progress, 0.0, 1.0);
    float th = d * 1.5 + n * distort - mix(-reach, farthest * 1.5 + reach, prog);
    // What the noise pushes past those ends fades in and out, so both ends are exactly one clip.
    float begin = smoothstep(0.0, 0.05, prog);
    float finish = smoothstep(0.9, 1.0, prog);

    float m = max((1.0 - smoothstep(-softness, softness, th)) * begin, finish);
    vec4 c = mix(texture(u_fromTexture, uv), texture(u_toTexture, uv), m);

    // Dark rim where the paper is still soaking.
    float rim = smoothstep(reach, 0.0, abs(th));
    c.rgb = mix(c.rgb, inkColor, rim * darkness * begin * (1.0 - finish));

    fragColor = c;
}
