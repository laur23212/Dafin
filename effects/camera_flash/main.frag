#version 330 core
in vec2 v_texCoord; out vec4 fragColor;
uniform sampler2D u_currentTexture; uniform vec2 u_resolution; uniform float u_time;
uniform float rate; uniform float intensity; uniform float decay; uniform float tone; uniform float offset;

void main() {
    vec4 orig = texture(u_currentTexture, v_texCoord);
    // A flash every 1/rate seconds: instant on, then dying away over `decay` seconds.
    float period = 1.0 / max(rate, 0.05);
    float since = mod(u_time + offset * period, period);
    float env = exp(-since / max(decay, 0.01)) * intensity;
    if (env < 0.002) { fragColor = orig; return; }

    int k = int(tone + 0.5);
    vec3 light = k == 0 ? vec3(1.0) : (k == 1 ? vec3(1.0, 0.9, 0.75) : vec3(0.8, 0.9, 1.0));
    // Overexposed: everything pushed toward white, highlights first, colour washed out, and a
    // brighter middle where the flash hits hardest.
    vec2 c = (v_texCoord - 0.5) * vec2(u_resolution.x / u_resolution.y, 1.0);
    float hit = 0.75 + 0.35 * exp(-dot(c, c) / 0.3);
    vec3 col = orig.rgb;
    float l = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = mix(col, vec3(l), clamp(env * 0.5, 0.0, 0.6));
    col = 1.0 - pow(1.0 - clamp(col, 0.0, 1.0), vec3(1.0 + 3.0 * env * hit));
    col = mix(col, light, clamp(env * hit * 0.55, 0.0, 1.0));
    fragColor = vec4(clamp(col, 0.0, 1.0), orig.a);
}
