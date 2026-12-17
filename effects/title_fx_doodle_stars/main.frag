#version 330 core
// Dafin Title FX: Doodle Stars. Little hand-drawn outline stars scattered around the title, never
// over the letters, redrawn a few times a second so they wobble like a doodle.
in vec2 v_texCoord; out vec4 fragColor;
uniform sampler2D u_currentTexture; uniform vec2 u_resolution; uniform float u_time;
uniform float density; uniform float starSize; uniform float lineWidth; uniform vec3 starColor;
uniform float rate; uniform float spin;
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
vec2 hash22(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.xx + p3.yz) * p3.zy); }
vec4 overS(vec4 top, vec4 bot)
{
    float a = top.a + bot.a * (1.0 - top.a);
    vec3 c = (top.rgb * top.a + bot.rgb * bot.a * (1.0 - top.a)) / max(a, 1e-5);
    return vec4(c, a);
}

float segDist(vec2 p, vec2 a, vec2 b)
{
    vec2 pa = p - a, ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
    return length(pa - ba * h);
}

void main()
{
    vec4 src = texture(u_currentTexture, v_texCoord);
    if (density <= 1e-4) { fragColor = src; return; }
    float U = min(u_resolution.x, u_resolution.y);
    vec2 pix = v_texCoord * u_resolution;
    float cell = U * 0.16;
    vec2 base = floor(pix / cell);
    float stepT = floor(u_time * max(rate, 0.5));
    float lw = max(U * 0.004 * lineWidth, 1.0);
    float ink = 0.0;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            vec2 cid = base + vec2(float(dx), float(dy));
            if (hash12(cid + 0.37) > density) continue;
            vec2 j = hash22(cid * 1.71);
            vec2 c = (cid + 0.2 + 0.6 * j) * cell;
            float r = cell * mix(0.18, 0.42, clamp(starSize, 0.0, 1.0)) * (0.7 + 0.5 * hash12(cid + 8.8));
            // Stay inside the image and off the letters, but near them.
            if (c.x < r * 1.3 || c.y < r * 1.3 || c.x > u_resolution.x - r * 1.3 || c.y > u_resolution.y - r * 1.3) continue;
            float clear = 0.0, near = 0.0;
            for (int k = 0; k < 8; ++k) {
                float a = float(k) * 0.785398;
                vec2 dir = vec2(cos(a), sin(a));
                clear = max(clear, texture(u_currentTexture, (c + dir * r * 1.4) / u_resolution).a);
                near = max(near, texture(u_currentTexture, (c + dir * U * 0.42) / u_resolution).a);
            }
            clear = max(clear, texture(u_currentTexture, c / u_resolution).a);
            if (clear > 0.05 || near < 0.5) continue;
            float rot = (hash12(cid + 2.2) - 0.5) * 1.2 + sin(u_time * spin + j.x * 6.28) * 0.25 * spin;
            vec2 prev = vec2(0.0), first = vec2(0.0);
            float d = 1e9;
            for (int v = 0; v <= 10; ++v) {
                int vi = v == 10 ? 0 : v;
                float ang = rot - 1.5707963 + float(vi) * 0.6283185;
                float rad = (vi % 2 == 0) ? r : r * 0.45;
                vec2 jit = (hash22(cid * 3.1 + float(vi) + stepT * 7.7) - 0.5) * r * 0.16;
                vec2 pt = c + vec2(cos(ang), sin(ang)) * rad + jit;
                if (v > 0) d = min(d, segDist(pix, prev, pt));
                prev = pt;
            }
            ink = max(ink, 1.0 - smoothstep(lw * 0.5 - 0.7, lw * 0.5 + 0.7, d));
        }
    fragColor = overS(src, vec4(starColor, ink));
}
