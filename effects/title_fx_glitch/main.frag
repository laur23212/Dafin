#version 330 core
// Dafin Title FX: Glitch. Bursts of digital damage on the title: slices that jump sideways, colour
// fringes on either side, and horizontal scan streaks. Between bursts the title can rest clean or
// keep a light constant glitch (Steady).
in vec2 v_texCoord; out vec4 fragColor;
uniform sampler2D u_currentTexture; uniform vec2 u_resolution; uniform float u_time;
uniform float amount; uniform float bursts; uniform float steady; uniform float slices;
uniform float split; uniform float streaks; uniform vec3 colorA; uniform vec3 colorB; uniform float seed;
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
vec2 hash22(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.xx + p3.yz) * p3.zy); }
vec4 overS(vec4 top, vec4 bot)
{
    float a = top.a + bot.a * (1.0 - top.a);
    vec3 c = (top.rgb * top.a + bot.rgb * bot.a * (1.0 - top.a)) / max(a, 1e-5);
    return vec4(c, a);
}

vec4 tex(vec2 uv) { return (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) ? vec4(0.0) : texture(u_currentTexture, uv); }

void main()
{
    float U = min(u_resolution.x, u_resolution.y);
    float f = floor(u_time * 14.0);
    // Bursts: a beat of about 1.4 s with a run of broken frames in it.
    float beat = floor(u_time / 1.2);
    float inBeat = fract(u_time / 1.2);
    float start = 0.05 + 0.4 * hash12(vec2(beat, seed + 1.0));
    float len = mix(0.08, 0.6, clamp(bursts, 0.0, 1.0));
    float burst = (inBeat > start && inBeat < start + len && hash12(vec2(beat, seed + 2.0)) < 0.5 + 0.5 * bursts) ? 1.0 : 0.0;
    float e = amount * max(burst, steady * step(0.55, hash12(vec2(f, seed + 3.0))));

    vec2 uv = v_texCoord;
    // Slices: random horizontal bands jump sideways.
    float bandH = U * mix(0.03, 0.12, hash12(vec2(f, seed + 4.0)));
    float band = floor(uv.y * u_resolution.y / bandH);
    float hb = hash12(vec2(band, f + seed * 13.0));
    if (hb > 1.0 - 0.45 * slices)
        uv.x += (hash12(vec2(band, f + 91.0 + seed)) - 0.5) * 0.4 * slices * e * U / u_resolution.x;

    vec4 main_ = tex(uv);
    // Colour fringes: two tinted copies, either side.
    float dx = (U * 0.045 * split * e + U * 0.006 * split * steady) / u_resolution.x;
    float dy = (hash12(vec2(f, seed + 5.0)) - 0.5) * U * 0.01 * split * e / u_resolution.y;
    vec4 ga = tex(uv + vec2(dx, dy));
    vec4 gb = tex(uv - vec2(dx, dy));
    vec4 fringe = overS(vec4(colorA, ga.a * 0.9), vec4(colorB, gb.a * 0.9));

    // Scan streaks: thin rows smear the letters sideways, broken by scan lines.
    vec4 streak = vec4(0.0);
    if (streaks > 1e-4 && e > 1e-4) {
        float rowH = max(U * 0.012, 2.0);
        float row = floor(v_texCoord.y * u_resolution.y / rowH);
        if (hash12(vec2(row, f + seed * 7.0)) > 0.55) {
            float dir = hash12(vec2(row, f + 3.0)) > 0.5 ? 1.0 : -1.0;
            float reach = U * 0.25 * streaks * e * (0.3 + hash12(vec2(row, f + 5.0)));
            float acc = 0.0; vec3 col = vec3(0.0);
            for (int i = 1; i <= 10; ++i) {
                vec4 s = tex(uv - vec2(dir * reach * float(i) / 10.0 / u_resolution.x, 0.0));
                float w = (1.0 - float(i) / 11.0);
                acc = max(acc, s.a * w);
                col += s.rgb * s.a * w;
            }
            float scan = step(0.5, fract(v_texCoord.y * u_resolution.y / max(U * 0.006, 1.5)));
            streak = vec4(col / max(acc * 5.5, 1e-4), acc * scan * 0.85);
            streak.rgb = clamp(streak.rgb, 0.0, 1.0);
        }
    }
    vec4 outc = overS(main_, overS(streak, fringe * vec4(1.0, 1.0, 1.0, step(1e-4, split))));
    fragColor = outc;
}
