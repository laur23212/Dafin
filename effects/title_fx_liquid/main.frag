#version 330 core
// Dafin Title FX: Liquid. Fills the letters with moving layers of liquid (four tones with wavy
// borders), lets the letter edges wobble like a fluid, and can throw droplets up from the top.
in vec2 v_texCoord; out vec4 fragColor;
uniform sampler2D u_currentTexture; uniform vec2 u_resolution; uniform float u_time;
uniform float amount; uniform vec3 colorTop; uniform vec3 colorMid; uniform vec3 colorDeep;
uniform vec3 colorBottom; uniform float waveSize; uniform float speed; uniform float level;
uniform float wobble; uniform float droplets;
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
    float U = min(u_resolution.x, u_resolution.y);
    vec2 pix = v_texCoord * u_resolution;
    float t = u_time * speed;

    // Fluid edges: sample the letters through a slow wobble.
    float amp = wobble * U * 0.012;
    vec2 off = vec2(sin(pix.y / U * 9.0 + t * 2.1) + 0.6 * sin(pix.y / U * 23.0 - t * 3.3),
                    0.7 * sin(pix.x / U * 7.0 + t * 1.7)) * amp;
    vec4 src = texture(u_currentTexture, (pix + off) / u_resolution);

    // Bands: three wavy borders split the letters into four tones, light on top.
    float y = v_texCoord.y;
    float wl = U * mix(0.6, 0.15, clamp(waveSize, 0.0, 1.0));
    float x = pix.x / wl;
    float a1 = 0.035 * (0.5 + waveSize);
    float b1 = 0.40 + a1 * sin(x * 1.0 + t * 1.3) + a1 * 0.5 * sin(x * 2.3 - t * 0.9);
    float b2 = 0.53 + a1 * sin(x * 1.3 - t * 1.1 + 1.7) + a1 * 0.4 * sin(x * 3.1 + t * 1.6);
    float b3 = 0.65 + a1 * sin(x * 0.8 + t * 0.8 + 3.1) + a1 * 0.5 * sin(x * 2.0 - t * 1.4);
    float aa = 1.5 / u_resolution.y;
    vec3 c = colorTop;
    c = mix(c, colorMid, smoothstep(b1 - aa, b1 + aa, y));
    c = mix(c, colorDeep, smoothstep(b2 - aa, b2 + aa, y));
    c = mix(c, colorBottom, smoothstep(b3 - aa, b3 + aa, y));
    // A few lighter blobs drift through the liquid.
    vec2 q = pix / (U * 0.18) + vec2(t * 0.6, 0.0);
    vec2 qi = floor(q);
    vec2 qj = hash22(qi);
    float blob = 1.0 - smoothstep(0.18, 0.24, length(fract(q) - (0.25 + 0.5 * qj)));
    c = mix(c, mix(c, colorTop, 0.6), blob * step(0.72, hash12(qi + 5.0)));

    // Fill level: above the surface the letters are empty.
    float surf = mix(1.05, -0.05, clamp(level, 0.0, 1.0)) + 0.02 * sin(x * 1.7 + t * 2.0);
    float filled = smoothstep(surf - aa, surf + aa, y);
    vec4 liquid = vec4(mix(src.rgb, c, clamp(amount, 0.0, 1.0)), src.a * filled);

    // Droplets thrown up from the top of the letters.
    vec4 drops = vec4(0.0);
    if (droplets > 1e-4) {
        float cell = U * 0.10;
        float col = floor(pix.x / cell);
        for (int k = -1; k <= 1; ++k) {
            float cc = col + float(k);
            float h = hash12(vec2(cc, 3.7));
            if (h > droplets) continue;
            float cx = (cc + 0.5) * cell + (hash12(vec2(cc, 9.1)) - 0.5) * cell * 0.6;
            // Where the letters start in this column.
            float top = -1.0;
            for (int s = 0; s < 24; ++s) {
                float sy = (float(s) + 0.5) / 24.0;
                if (texture(u_currentTexture, vec2(cx / u_resolution.x, sy)).a > 0.5) { top = sy * u_resolution.y; break; }
            }
            if (top < 0.0) continue;
            float period = 1.1 + 1.2 * hash12(vec2(cc, 1.3));
            float ph = fract(u_time * max(speed, 0.05) / period + h * 7.0);
            float hgt = U * (0.10 + 0.22 * hash12(vec2(cc, 4.4)));
            vec2 p = vec2(cx + (ph - 0.5) * cell * 0.5, top - hgt * 4.0 * ph * (1.0 - ph));
            float r = U * (0.010 + 0.014 * hash12(vec2(cc, 6.6))) * (1.0 - 0.4 * ph);
            float d = 1.0 - smoothstep(r - 1.0, r + 1.0, length(pix - p));
            drops = overS(vec4(mix(colorTop, colorMid, step(0.5, h * 2.0 - floor(h * 2.0))), d), drops);
        }
    }
    fragColor = overS(liquid, drops);
}
