#version 330 core
// Dafin Title FX: Bubbles. Little air bubbles rise inside the letters (rings and dots), as if the
// title were filled with water. Drawn only where the title is, so the outline stays clean.
in vec2 v_texCoord; out vec4 fragColor;
uniform sampler2D u_currentTexture; uniform vec2 u_resolution; uniform float u_time;
uniform float amount; uniform float bubbleSize; uniform float speed; uniform vec3 bubbleColor;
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
    if (amount <= 1e-4 || src.a <= 0.002) { fragColor = src; return; }
    float U = min(u_resolution.x, u_resolution.y);
    vec2 pix = v_texCoord * u_resolution;
    float cell = U * mix(0.05, 0.14, clamp(bubbleSize, 0.0, 1.0));
    float ring = 0.0;
    for (int layer = 0; layer < 2; ++layer) {
        float lc = cell * (layer == 0 ? 1.0 : 0.6);
        float colX = floor(pix.x / lc);
        float colSpeed = (0.6 + 0.8 * hash12(vec2(colX, 7.0 + float(layer)))) * speed * U * 0.35;
        vec2 p = vec2(pix.x, pix.y + u_time * colSpeed);
        vec2 id = floor(p / lc);
        for (int dy = -1; dy <= 1; ++dy) {
            vec2 cid = id + vec2(0.0, float(dy));
            float h = hash12(cid + float(layer) * 31.7);
            if (h > amount * 0.75) continue;
            vec2 j = hash22(cid * 1.37 + float(layer));
            // Bubbles wobble sideways as they rise.
            float wob = sin(u_time * 3.0 + h * 40.0 + p.y / lc) * 0.12 * lc;
            vec2 c = (cid + vec2(0.2 + 0.6 * j.x, 0.2 + 0.6 * j.y)) * lc + vec2(wob, 0.0);
            float r = lc * (0.10 + 0.22 * j.y);
            float dist = length(p - c);
            float w = max(r * 0.28, 1.0);
            float ringV = 1.0 - smoothstep(w * 0.5, w, abs(dist - r));
            float dot_ = (1.0 - smoothstep(r * 0.25, r * 0.4, length(p - c + vec2(r * 0.35, r * 0.35)))) * step(0.55, j.x);
            ring = max(ring, max(ringV * (j.x < 0.55 ? 1.0 : 0.85), dot_));
        }
    }
    // Keep bubbles off the very edge of the letters.
    float inside = smoothstep(0.6, 1.0, src.a);
    float k = clamp(ring * inside, 0.0, 1.0) * 0.9;
    fragColor = vec4(mix(src.rgb, bubbleColor, k), src.a);
}
