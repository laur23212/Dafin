#version 330 core
// Dafin Title FX: Hand-drawn Boil. The lines tremble a few times a second, as if every frame of the
// title were drawn again by hand (the "boiling line" of hand-made animation).
in vec2 v_texCoord; out vec4 fragColor;
uniform sampler2D u_currentTexture; uniform vec2 u_resolution; uniform float u_time;
uniform float amount; uniform float rate; uniform float detail;

float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
float vnoise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1.0, 0.0)), u.x),
               mix(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0, 1.0)), u.x), u.y);
}

void main()
{
    if (amount <= 1e-4) { fragColor = texture(u_currentTexture, v_texCoord); return; }
    float U = min(u_resolution.x, u_resolution.y);
    // A new drawing every 1/rate s.
    float step_ = floor(u_time * max(rate, 0.5));
    vec2 seed = vec2(step_ * 17.13, step_ * 7.71);
    vec2 p = v_texCoord * u_resolution / (U * mix(0.25, 0.05, clamp(detail, 0.0, 1.0)));
    vec2 n = vec2(vnoise(p + seed), vnoise(p + seed + 41.3)) * 2.0 - 1.0;
    n += 0.5 * (vec2(vnoise(p * 2.3 + seed + 9.1), vnoise(p * 2.3 + seed + 77.7)) * 2.0 - 1.0);
    vec2 off = n * amount * U * 0.008 / u_resolution;
    fragColor = texture(u_currentTexture, v_texCoord + off);
}
