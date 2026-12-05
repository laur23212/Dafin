#version 330 core
in vec2 v_texCoord; out vec4 fragColor;
uniform sampler2D u_currentTexture; uniform vec2 u_resolution; uniform float u_time;
uniform float flash; uniform float colorCast; uniform float noise; uniform float softness;
uniform float dateStamp; uniform float year; uniform float month; uniform float day;
uniform vec3 stampColor;

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

// Seven-segment digits, the orange date an old digicam burned into the corner. A digit is 0.55
// wide and 1 tall, y down; bits a..g are top, top-right, bottom-right, bottom, bottom-left,
// top-left, middle.
float capsule(vec2 p, vec2 a, vec2 b) {
    vec2 ab = b - a;
    float t = clamp(dot(p - a, ab) / dot(ab, ab), 0.0, 1.0);
    return length(p - a - ab * t);
}
float digit(vec2 p, int n) {
    const int masks[10] = int[10](0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F);
    int m = masks[clamp(n, 0, 9)];
    float d = 1e3;
    float x0 = 0.06, x1 = 0.49, y0 = 0.04, y1 = 0.5, y2 = 0.96;
    if ((m & 1) != 0) d = min(d, capsule(p, vec2(x0 + 0.06, y0), vec2(x1 - 0.06, y0)));
    if ((m & 2) != 0) d = min(d, capsule(p, vec2(x1, y0 + 0.06), vec2(x1, y1 - 0.06)));
    if ((m & 4) != 0) d = min(d, capsule(p, vec2(x1, y1 + 0.06), vec2(x1, y2 - 0.06)));
    if ((m & 8) != 0) d = min(d, capsule(p, vec2(x0 + 0.06, y2), vec2(x1 - 0.06, y2)));
    if ((m & 16) != 0) d = min(d, capsule(p, vec2(x0, y1 + 0.06), vec2(x0, y2 - 0.06)));
    if ((m & 32) != 0) d = min(d, capsule(p, vec2(x0, y0 + 0.06), vec2(x0, y1 - 0.06)));
    if ((m & 64) != 0) d = min(d, capsule(p, vec2(x0 + 0.06, y1), vec2(x1 - 0.06, y1)));
    return d;
}

// Distance to the stamp "'YY MM DD" laid out from its top-left corner, in digit heights.
float stamp(vec2 p) {
    p.x += p.y * 0.12;                       // the slight slant of the real thing
    int yy = int(year + 0.5), mm = int(month + 0.5), dd = int(day + 0.5);
    int digits[6] = int[6](yy / 10, yy % 10, mm / 10, mm % 10, dd / 10, dd % 10);
    float d = capsule(p, vec2(0.1, 0.02), vec2(0.06, 0.24));   // the apostrophe
    float x = 0.3;
    for (int i = 0; i < 6; ++i) {
        d = min(d, digit(p - vec2(x, 0.0), digits[i]));
        x += (i % 2 == 1) ? 1.05 : 0.72;
    }
    return d;
}

void main() {
    vec4 orig = texture(u_currentTexture, v_texCoord);
    vec2 px = 1.0 / u_resolution;

    // The soft, slightly smeared look of a small sensor and a cheap lens.
    vec3 col = orig.rgb;
    if (softness > 0.001) {
        vec3 acc = col * 2.0;
        float r = 1.6 * softness;
        for (int i = 0; i < 8; ++i) {
            float a = float(i) * 0.785398;
            acc += texture(u_currentTexture, v_texCoord + vec2(cos(a), sin(a)) * px * r * (1.0 + float(i % 2))).rgb;
        }
        col = mix(col, acc / 10.0, clamp(softness * 1.4, 0.0, 1.0));
    }

    // On-camera flash: the middle lit up, the edges falling into the dark, highlights blowing out.
    vec2 c = (v_texCoord - vec2(0.5, 0.45)) * vec2(u_resolution.x / u_resolution.y, 1.0);
    float hot = exp(-dot(c, c) / 0.16);
    col *= mix(1.0, 0.72 + 0.45 * hot, flash);
    col = 1.0 - pow(1.0 - clamp(col, 0.0, 1.0), vec3(1.0 + 0.35 * flash));

    // The colour cast of the camera's white balance.
    int k = int(colorCast + 0.5);
    if (k == 0) col = col * vec3(0.95, 1.0, 1.07) + vec3(0.0, 0.004, 0.015);
    else if (k == 1) col = col * vec3(1.06, 1.0, 0.9) + vec3(0.01, 0.004, 0.0);
    else col = col * vec3(0.96, 1.03, 0.93);
    float l = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = mix(vec3(l), col, 1.12);

    // Sensor noise, coloured and changing every frame.
    vec2 cell = floor(v_texCoord * u_resolution / 1.5) + floor(u_time * 24.0) * 17.0;
    vec3 n = vec3(hash12(cell), hash12(cell + 3.7), hash12(cell + 9.1)) - 0.5;
    col += (n * 0.6 + (n.r + n.g) * 0.4) * 0.12 * noise * (1.2 - l);

    if (dateStamp > 0.5) {
        float h = 0.045 * u_resolution.y;           // digit height in pixels
        vec2 at = vec2(u_resolution.x - h * 6.6 - 0.05 * u_resolution.y, u_resolution.y * 0.92 - h);
        vec2 p = (v_texCoord * u_resolution - at) / h;
        if (p.x > -1.0 && p.x < 7.5 && p.y > -1.0 && p.y < 2.0) {
            float d = stamp(p);
            float ink = 1.0 - smoothstep(0.075, 0.075 + 1.5 / h, d);
            float glow = exp(-max(d - 0.07, 0.0) * 9.0) * 0.55;
            col = mix(col, col + stampColor * glow, 0.8);
            col = mix(col, mix(stampColor, vec3(1.0, 0.95, 0.8), 0.35), ink);
        }
    }
    fragColor = vec4(clamp(col, 0.0, 1.0), orig.a);
}
