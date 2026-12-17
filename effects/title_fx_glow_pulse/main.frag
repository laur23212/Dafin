#version 330 core
// Dafin Title FX: Glow Pulse. A soft glow around the letters that breathes in and out, in a
// colour of its own or the letters' own colours.
in vec2 v_texCoord; out vec4 fragColor;
uniform sampler2D u_currentTexture; uniform vec2 u_resolution; uniform float u_time;
uniform float intensity; uniform float glowSize; uniform vec3 glowColor; uniform float textColour;
uniform float speed; uniform float depth;
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
vec2 hash22(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.xx + p3.yz) * p3.zy); }
vec4 overS(vec4 top, vec4 bot)
{
    float a = top.a + bot.a * (1.0 - top.a);
    vec3 c = (top.rgb * top.a + bot.rgb * bot.a * (1.0 - top.a)) / max(a, 1e-5);
    return vec4(c, a);
}

void main()
{
    vec4 src = texture(u_currentTexture, v_texCoord);
    float U = min(u_resolution.x, u_resolution.y);
    float pulse = 1.0 - clamp(depth, 0.0, 1.0) * (0.5 - 0.5 * cos(6.2831853 * speed * u_time));
    float R = U * 0.09 * glowSize * mix(0.8, 1.0, pulse);
    vec3 col = vec3(0.0); float a = 0.0; float wsum = 0.0;
    for (int i = 0; i < 40; ++i) {
        float ang = float(i) * 2.39996323;
        float rr = R * sqrt((float(i) + 0.5) / 40.0);
        float w = 1.0 - 0.6 * rr / max(R, 1e-3);
        vec4 s = texture(u_currentTexture, v_texCoord + vec2(cos(ang), sin(ang)) * rr / u_resolution);
        col += s.rgb * s.a * w; a += s.a * w; wsum += w;
    }
    vec3 c = mix(glowColor, col / max(a, 1e-4), clamp(textColour, 0.0, 1.0));
    float ga = clamp(a / wsum * 1.8 * intensity * pulse, 0.0, 1.0);
    vec2 e = min(v_texCoord, 1.0 - v_texCoord) * u_resolution / U;
    ga *= smoothstep(0.0, 0.08, min(e.x, e.y));
    fragColor = overS(src, vec4(c, ga));
}
