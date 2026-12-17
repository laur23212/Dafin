#version 330 core
// Dafin Title FX: Light Rays. A light sweeps behind the title and throws rays out past the letters
// (crepuscular rays from the bright text), with a warm halo around the letters. Runs on the
// title's own image (straight alpha), so the rays reach as far as the template's effectPadding.
in vec2 v_texCoord; out vec4 fragColor;
uniform sampler2D u_currentTexture; uniform vec2 u_resolution; uniform float u_time;
uniform float intensity; uniform float rayLength; uniform float sweep; uniform float threshold;
uniform vec3 rayColor; uniform float halo; uniform vec3 haloColor;

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

vec4 overS(vec4 top, vec4 bot)
{
    float a = top.a + bot.a * (1.0 - top.a);
    vec3 c = (top.rgb * top.a + bot.rgb * bot.a * (1.0 - top.a)) / max(a, 1e-5);
    return vec4(c, a);
}

void main()
{
    vec4 src = texture(u_currentTexture, v_texCoord);
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    // The light travels along the title and back; a little vertical drift keeps it alive.
    float ph = 6.2831853 * sweep * u_time;
    vec2 light = vec2(0.5 + 0.46 * sin(ph), 0.5 + 0.10 * cos(ph * 0.7));

    const int N = 48;
    vec2 d = (light - v_texCoord) * clamp(rayLength, 0.0, 1.0) / float(N);
    // A per-pixel start offset turns the step banding into fine noise.
    float jit = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
    vec2 uv = v_texCoord + d * jit;
    float decay = 1.0;
    float acc = 0.0;
    for (int i = 0; i < N; ++i) {
        uv += d;
        vec4 s = texture(u_currentTexture, clamp(uv, 0.0, 1.0));
        float b = max(luma(s.rgb) - threshold, 0.0) / max(1.0 - threshold, 0.05) * s.a;
        acc += b * decay;
        decay *= 0.955;
    }
    acc = acc / float(N) * 3.2 * intensity;
    // Rays fade with their distance from the light, so the far ends trail off.
    vec2 toL = (v_texCoord - light) * vec2(aspect, 1.0);
    acc *= 1.0 / (1.0 + 0.9 * dot(toL, toL));
    // The image ends at the template's padding: fade out before its edges so no ray is cut off.
    vec2 e = min(v_texCoord, 1.0 - v_texCoord) * u_resolution / min(u_resolution.x, u_resolution.y);
    float edge = smoothstep(0.0, 0.22, min(e.x, e.y));
    float rays = clamp(acc, 0.0, 1.0) * edge;

    // Halo: a soft disc blur of the letters' coverage.
    float U = min(u_resolution.x, u_resolution.y);
    float r = 0.07 * U;
    float h = 0.0;
    for (int i = 0; i < 24; ++i) {
        float a = float(i) * 2.39996323;
        float rr = r * sqrt((float(i) + 0.5) / 24.0);
        vec2 o = vec2(cos(a), sin(a)) * rr / u_resolution;
        h += texture(u_currentTexture, v_texCoord + o).a;
    }
    h = h / 24.0 * halo;

    vec4 glowL = vec4(haloColor, clamp(h * 1.3, 0.0, 1.0) * edge);
    vec4 rayL = vec4(mix(haloColor, rayColor, 0.7), rays);
    vec4 back = overS(rayL, glowL);
    fragColor = overS(src, back);
}
