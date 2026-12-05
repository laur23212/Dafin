#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture; // scene buffer
uniform vec2 u_resolution;

void main()
{
    vec2 uv = v_texCoord;
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float glow = 0.0;
    float wsum = 0.0;
    for (int y = -3; y <= 3; ++y) {
        for (int x = -3; x <= 3; ++x) {
            vec2 o = vec2(float(x), float(y));
            float w = exp(-dot(o, o) / 6.0);
            glow += texture(u_currentTexture, uv + vec2(o.x / aspect, o.y) * 0.012).b * w;
            wsum += w;
        }
    }
    glow /= wsum;
    // Reflections on a wet road are long streaks under each light.
    float refl = 0.0;
    for (int k = 1; k <= 20; ++k) {
        float fk = float(k);
        vec2 at = uv - vec2(0.0, fk * 0.016);
        if (at.y < 0.0)
            break;
        float wobble = (fract(fk * 0.618034) - 0.5) * 0.004;
        refl += texture(u_currentTexture, at + vec2(wobble, 0.0)).b * exp(-fk * 0.12);
    }
    vec4 s = texture(u_currentTexture, uv);
    fragColor = vec4(clamp(glow * 2.5, 0.0, 1.0), clamp(refl * 0.6, 0.0, 1.0), s.r, 1.0);
}
