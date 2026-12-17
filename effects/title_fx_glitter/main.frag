#version 330 core
// Dafin Title FX: Glitter. Fills the letters with tiny flakes of their own colour that catch the
// light at random, plus a few four-point sparkles that glint over the title.
in vec2 v_texCoord; out vec4 fragColor;
uniform sampler2D u_currentTexture; uniform vec2 u_resolution; uniform float u_time;
uniform float amount; uniform float flakeSize; uniform float twinkle; uniform float sparkles;
uniform vec3 sparkleColor;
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
    vec2 pix = v_texCoord * u_resolution;
    vec4 outc = src;
    if (src.a > 0.002 && amount > 1e-4) {
        float fc = max(U * mix(0.006, 0.02, clamp(flakeSize, 0.0, 1.0)), 1.5);
        vec2 id = floor(pix / fc);
        float h = hash12(id);
        float h2 = hash12(id + 19.19);
        float tw = 0.5 + 0.5 * sin(u_time * (2.0 + 6.0 * h2) * twinkle + h * 6.2831853);
        float b = mix(0.35, 1.75, h) * mix(0.75, 1.25, tw);
        b = (h > 0.93) ? 2.3 * (0.6 + 0.4 * tw) : b;
        vec3 g = clamp(src.rgb * b + vec3(max(b - 1.6, 0.0) * 0.6), 0.0, 1.0);
        // Only coloured parts glitter: white or grey outlines and bevels stay clean.
        float sat = max(src.r, max(src.g, src.b)) - min(src.r, min(src.g, src.b));
        outc.rgb = mix(src.rgb, g, clamp(amount, 0.0, 1.0) * smoothstep(0.12, 0.3, sat));
    }
    // Sparkles: one candidate per big cell, glinting briefly.
    if (sparkles > 1e-4) {
        float cell = U * 0.22;
        vec2 base = floor(pix / cell);
        float glow = 0.0;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                vec2 cid = base + vec2(float(dx), float(dy));
                vec2 j = hash22(cid * 2.11);
                vec2 c = (cid + 0.15 + 0.7 * j) * cell;
                vec2 cuv = c / u_resolution;
                if (texture(u_currentTexture, cuv).a < 0.5) continue;
                float ph = hash12(cid + 3.3) * 6.2831853;
                float tw = max(sin(u_time * 2.2 * max(twinkle, 0.05) + ph), 0.0);
                tw = tw * tw * tw * tw;
                vec2 d = pix - c;
                float r = cell * 0.32 * (0.6 + 0.4 * j.x);
                float th = max(r * 0.05, 0.8);
                float s = max(1.0 - abs(d.y) / th, 0.0) * pow(max(1.0 - abs(d.x) / r, 0.0), 1.8)
                        + max(1.0 - abs(d.x) / th, 0.0) * pow(max(1.0 - abs(d.y) / r, 0.0), 1.8)
                        + pow(max(1.0 - length(d) / (th * 4.0), 0.0), 2.0);
                glow += s * tw;
            }
        glow = clamp(glow * sparkles, 0.0, 1.0);
        outc = overS(vec4(sparkleColor, glow), outc);
    }
    fragColor = outc;
}
