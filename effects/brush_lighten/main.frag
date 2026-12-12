#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform float strength;
// 0 Shadows, 1 Midtones, 2 Highlights, as Photoshop's Dodge tool offers.
uniform float toneRange;
// The painted area: gray is coverage, stretched over the clip's frame. Written by the brush, not
// by hand (MaskingController's effect paint), so it has no inspector control.
uniform sampler2D matte;

float lum(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

// How much of the brush reaches a pixel of this brightness.
float toneWeight(float y, float mode)
{
    if (mode < 0.5)
        return 1.0 - smoothstep(0.0, 0.55, y);
    if (mode < 1.5)
        return 1.0 - smoothstep(0.0, 1.0, abs(y - 0.5) * 2.0);
    return smoothstep(0.45, 1.0, y);
}

void main()
{
    vec4 c = texture(u_currentTexture, v_texCoord);
    vec3 rgb = clamp(c.rgb, vec3(0.0), vec3(1.0));
    float m = clamp(texture(matte, v_texCoord).r, 0.0, 1.0);
    float k = strength * m * toneWeight(lum(rgb), toneRange);
    if (k <= 0.0005) {
        fragColor = c;
        return;
    }
    // A gamma lift rather than adding light: black stays black and white stays white, so a
    // painted area never flattens into a bright patch the way an exposure offset does.
    fragColor = vec4(pow(rgb, vec3(1.0 / (1.0 + 2.0 * k))), c.a);
}
