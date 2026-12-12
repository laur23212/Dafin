#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform float strength;
// The painted area: gray is coverage, stretched over the clip's frame. Written by the brush, not
// by hand (MaskingController's effect paint), so it has no inspector control.
uniform sampler2D matte;

vec4 src(vec2 uv) { return texture(u_currentTexture, clamp(uv, vec2(0.0), vec2(1.0))); }

void main()
{
    vec4 c = src(v_texCoord);
    float m = clamp(texture(matte, v_texCoord).r, 0.0, 1.0);
    if (m <= 0.002 || strength <= 0.0) {
        fragColor = c;
        return;
    }
    // The radius follows the coverage as well as the mix, so a soft brush edge blurs less there
    // instead of fading a hard blur in: that is what makes a painted edge invisible.
    vec2 px = 1.0 / max(u_resolution, vec2(1.0));
    float r = strength * m;
    vec3 sum = c.rgb;
    float wsum = 1.0;
    for (int ring = 1; ring <= 3; ++ring) {
        float rr = r * float(ring) / 3.0;
        float w = 1.0 / float(ring);
        for (int i = 0; i < 8; ++i) {
            // Each ring is turned half a step, so the 24 taps do not line up into spokes.
            float a = 6.28318530718 * (float(i) + 0.5 * float(ring)) / 8.0;
            sum += src(v_texCoord + vec2(cos(a), sin(a)) * rr * px).rgb * w;
            wsum += w;
        }
    }
    fragColor = vec4(mix(c.rgb, sum / wsum, m), c.a);
}
