#version 330 core
// Dafin Title FX: Speed Streaks. Horizontal light streaks in the title's own colours run out to
// either side of the letters, flickering row by row, like neon seen at speed.
in vec2 v_texCoord; out vec4 fragColor;
uniform sampler2D u_currentTexture; uniform vec2 u_resolution; uniform float u_time;
uniform float intensity; uniform float reach; uniform float flicker; uniform float direction;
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
    float rowH = max(U * 0.01, 1.5);
    float row = floor(v_texCoord.y * u_resolution.y / rowH);
    float f = floor(u_time * 10.0);
    float rr = mix(hash12(vec2(row, 1.0)), hash12(vec2(row, f)), clamp(flicker, 0.0, 1.0));
    float L = U * 1.2 * reach * (0.25 + 0.75 * rr);
    vec3 col = vec3(0.0); float acc = 0.0; float wsum = 0.0;
    for (int i = 1; i <= 24; ++i) {
        float k = float(i) / 24.0;
        float w = (1.0 - k) * (1.0 - k);
        vec2 o = vec2(L * k / u_resolution.x, 0.0);
        // direction: -1 trails to the left only, 1 to the right only, 0 both ways.
        float wl = clamp(1.0 - direction, 0.0, 1.0), wr = clamp(1.0 + direction, 0.0, 1.0);
        vec4 a = texture(u_currentTexture, clamp(v_texCoord + o, 0.0, 1.0));
        vec4 b = texture(u_currentTexture, clamp(v_texCoord - o, 0.0, 1.0));
        col += (a.rgb * a.a * wl + b.rgb * b.a * wr) * w;
        acc += (a.a * wl + b.a * wr) * w;
        wsum += w;
    }
    vec3 c = col / max(acc, 1e-4);
    float a = clamp(acc / wsum * 1.6 * intensity, 0.0, 1.0);
    vec2 e = min(v_texCoord, 1.0 - v_texCoord) * u_resolution / U;
    a *= smoothstep(0.0, 0.25, e.x);
    fragColor = overS(src, vec4(c, a * 0.85));
}
