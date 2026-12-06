#version 330 core
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform int u_frameIndex;
uniform float u_frameRate;
uniform sampler2D u_texture1; // column sky bottoms
uniform float useDepth;

// Time from the frame index, so preview, scrubbing and export land on the same pattern.
float wxTime() { return float(u_frameIndex) / max(u_frameRate, 1.0); }

// Hashes without sin(): sin() of large arguments differs between GPU vendors.
float hash11(float p) { p = fract(p * 0.1031); p *= p + 33.33; p *= p + p; return fract(p); }
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
vec2 hash22(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973)); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.xx + p3.yz) * p3.zy); }
float hash13(vec3 p3) { p3 = fract(p3 * 0.1031); p3 += dot(p3, p3.zyx + 31.32); return fract((p3.x + p3.y) * p3.z); }

float vnoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 w = f * f * (3.0 - 2.0 * f);
    float a = hash12(i);
    float b = hash12(i + vec2(1.0, 0.0));
    float c = hash12(i + vec2(0.0, 1.0));
    float d = hash12(i + vec2(1.0, 1.0));
    return mix(mix(a, b, w.x), mix(c, d, w.x), w.y);
}

float fbm(vec2 p)
{
    float s = 0.0;
    float a = 0.5;
    for (int i = 0; i < 5; ++i) {
        s += a * vnoise(p);
        p = p * 2.03 + vec2(17.1, 9.2);
        a *= 0.5;
    }
    return s / 0.96875;
}

float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

vec3 srcAt(vec2 uv) { return texture(u_currentTexture, clamp(uv, vec2(0.001), vec2(0.999))).rgb; }

// Average of a small block of source pixels around uv (four bilinear taps a pixel apart), so film
// grain and compression noise do not count as texture.
vec3 blockAt(vec2 uv)
{
    vec2 tx = 1.0 / vec2(textureSize(u_currentTexture, 0));
    return 0.25 * (srcAt(uv + tx * vec2(-1.0, -1.0)) + srcAt(uv + tx * vec2(1.0, -1.0))
                 + srcAt(uv + tx * vec2(-1.0, 1.0)) + srcAt(uv + tx * vec2(1.0, 1.0)));
}

// How free of fine texture and edges the picture is at uv: soft cloud edges, gradients and
// grain still count as smooth.
float smoothAt(vec2 uv)
{
    float o = 0.004;
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    vec3 a = blockAt(uv + vec2(o / aspect, 0.0));
    vec3 b = blockAt(uv - vec2(o / aspect, 0.0));
    vec3 d = blockAt(uv + vec2(0.0, o));
    vec3 e = blockAt(uv - vec2(0.0, o));
    float busy = length(a - b) + length(d - e);
    return 1.0 - smoothstep(0.035, 0.13, busy);
}

// How much the picture at uv looks like open sky: smooth, and either bluish, bright and pale,
// or dark and empty (a night sky). Sky is rarely at the very bottom.
float skyLike(vec2 uv)
{
    vec3 c = srcAt(uv);
    float l = luma(c);
    float mx = max(c.r, max(c.g, c.b));
    float sat = (mx - min(c.r, min(c.g, c.b))) / (mx + 1e-3);
    float blueish = smoothstep(-0.02, 0.12, c.b - max(c.r, c.g) * 0.9);
    float pale = smoothstep(0.35, 0.7, l) * (1.0 - smoothstep(0.3, 0.6, sat));
    // Dark and empty reads as night sky only in the upper part: low down it is a dark road.
    float night = (1.0 - smoothstep(0.03, 0.12, l)) * (1.0 - smoothstep(0.5, 0.75, uv.y));
    float bright = smoothstep(0.42, 0.62, l);
    float cue = max(max(blueish, bright), max(pale, night));
    return smoothAt(uv) * (0.15 + 0.85 * cue) * (1.0 - smoothstep(0.75, 0.95, uv.y));
}

// Where open sky ends in the column at x: the median of seven columns two apart, so a few
// columns whose walk stopped early (grain, a wire, a fading dusk sky) or ran on do not cut
// notches into the sky.
float colBottom(float x)
{
    float dx = 1.0 / float(textureSize(u_texture1, 0).x);
    float v[7];
    for (int i = 0; i < 7; ++i)
        v[i] = texture(u_texture1, vec2(x + float(i - 3) * dx * 2.0, 0.5)).r;
    for (int i = 0; i < 4; ++i) {
        for (int j = i + 1; j < 7; ++j) {
            float lo = min(v[i], v[j]);
            v[j] = max(v[i], v[j]);
            v[i] = lo;
        }
    }
    return v[3];
}

// Skin: warm, moderately saturated, red above green above blue. Faces and hands are never ground
// or ledges, so no snow settles on them and no rain wets them.
float skinLike(vec3 c)
{
    float mx = max(c.r, max(c.g, c.b));
    float sat = (mx - min(c.r, min(c.g, c.b))) / (mx + 1e-3);
    float order = step(c.b, c.g) * step(c.g, c.r);
    float hue = smoothstep(0.03, 0.08, c.r - c.g) * (1.0 - smoothstep(0.30, 0.42, c.r - c.g));
    float s = smoothstep(0.12, 0.22, sat) * (1.0 - smoothstep(0.62, 0.75, sat));
    float l = smoothstep(0.12, 0.25, luma(c)) * (1.0 - smoothstep(0.88, 0.97, luma(c)));
    return order * hue * s * l;
}

void main()
{
    vec2 uv = v_texCoord;
    vec3 c = srcAt(uv);
    float l = luma(c);

    // Horizon: the lowest point where open sky reaches, across the frame.
    float hmax = 0.0;
    float hsum = 0.0;
    for (int i = 0; i < 16; ++i) {
        float b = colBottom((float(i) + 0.5) / 16.0);
        hmax = max(hmax, b);
        hsum += b;
    }
    float horizon = hmax < 0.05 ? 0.45 : clamp(hmax, 0.25, 0.8);
    float myBottom = colBottom(uv.x);

    // Sky: sky-like and connected to the top edge through this column.
    float sky = smoothAt(uv) * (1.0 - smoothstep(myBottom - 0.01, myBottom + 0.02, uv.y));
    sky = smoothstep(0.35, 0.7, sky);

    // Average sky colour near the horizon, for aerial perspective.
    vec3 skyCol = vec3(0.0);
    float sw = 0.0;
    for (int i = 0; i < 8; ++i) {
        float x = (float(i) + 0.5) / 8.0;
        float yb = colBottom(x);
        float w = step(0.05, yb);
        skyCol += srcAt(vec2(x, max(yb - 0.04, 0.01))) * w;
        sw += w;
    }
    skyCol = sw > 0.0 ? skyCol / sw : vec3(0.6);

    // Pseudo-depth from the picture alone: the ground recedes to the horizon; things that look
    // like the sky colour are far (aerial perspective); things that fill a column to the top
    // edge are tall and near.
    float ground = pow(clamp((uv.y - horizon) / max(1.0 - horizon, 0.05), 0.0, 1.0), 0.8);
    float objNear = 0.18 + 0.5 * smoothstep(0.05, 0.45, distance(c, skyCol));
    if (myBottom < 0.03)
        objNear = max(objNear, 0.5);
    float near = uv.y > horizon ? max(0.15 + 0.85 * ground, objNear * 0.8) : objNear;
    near = mix(near, 0.0, sky);

    // Surfaces facing up: ground below the horizon (less where vertical edges dominate, as on
    // walls) and the top edges of things standing against the sky.
    float aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float o = 0.01;
    float gx = length(srcAt(uv + vec2(o / aspect, 0.0)) - srcAt(uv - vec2(o / aspect, 0.0)));
    float gy = length(srcAt(uv + vec2(0.0, o)) - srcAt(uv - vec2(0.0, o)));
    float wall = smoothstep(0.05, 0.25, gx - gy);
    // The ground's colour: the most common colour along the bottom of the frame.
    vec3 refs[7];
    for (int i = 0; i < 7; ++i)
        refs[i] = srcAt(vec2((float(i) + 0.5) / 7.0, 0.94));
    vec3 groundCol = refs[3];
    float bestVotes = -1.0;
    for (int i = 0; i < 7; ++i) {
        float votes = 0.0;
        for (int j = 0; j < 7; ++j)
            votes += step(distance(refs[i], refs[j]), 0.15);
        if (votes > bestVotes) {
            bestVotes = votes;
            groundCol = refs[i];
        }
    }
    // Below the horizon, what looks like the ground is ground; walls and people standing on it
    // count much less.
    float likeGround = 1.0 - smoothstep(0.1, 0.28, distance(c, groundCol));
    float up = (1.0 - sky) * smoothstep(horizon + 0.01, horizon + 0.08, uv.y) * (1.0 - 0.7 * wall)
               * mix(0.2, 1.0, likeGround);
    float above = smoothAt(uv - vec2(0.0, 0.02)) * (1.0 - smoothstep(myBottom - 0.01, myBottom + 0.02, uv.y - 0.02));
    // A ledge is a real edge: the picture changes sharply from the open sky above to the thing
    // below. A sky that merely darkens (dusk, a gradient the sky walk stopped in) is not one.
    float edgeStep = distance(blockAt(uv - vec2(0.0, 0.02)), blockAt(uv));
    float ledge = (1.0 - sky) * smoothstep(0.4, 0.7, above) * smoothstep(0.10, 0.22, edgeStep);
    up = max(up, ledge);
    up *= 1.0 - 0.95 * skinLike(blockAt(uv));

    if (u_hasDepth > 0.5 && useDepth > 0.5) {
        float d = driftDepth(uv);
        near = d;
        vec3 n = driftNormal(uv, 2.5);
        float facing = smoothstep(0.12, 0.5, -n.y);
        float step2 = smoothstep(0.04, 0.12, d - driftDepth(uv - vec2(0.0, 0.025)));
        up = max(facing, step2) * (1.0 - sky) * (1.0 - 0.95 * skinLike(blockAt(uv)));
        // A real depth map knows the sky too: the farthest part of the frame.
        float depthSky = (1.0 - smoothstep(0.02, 0.06, d)) * (0.4 + 0.6 * smoothstep(0.15, 0.45, skyLike(uv)));
        sky = max(sky * (1.0 - smoothstep(0.08, 0.16, d)), depthSky);
    }

    // Light sources: very bright and brighter than their surroundings. The 2x2 max keeps
    // small lamps from vanishing in this quarter-size buffer.
    vec2 tx = 1.0 / vec2(textureSize(u_currentTexture, 0));
    float lm = max(max(luma(srcAt(uv + tx * vec2(-1.5, -1.5))), luma(srcAt(uv + tx * vec2(1.5, -1.5)))),
                   max(luma(srcAt(uv + tx * vec2(-1.5, 1.5))), luma(srcAt(uv + tx * vec2(1.5, 1.5)))));
    lm = max(lm, l);
    // A light is surrounded by darker picture on (nearly) all sides; the edge of a bright sky
    // against a hill is not.
    float surround = 0.0;
    for (int i = 0; i < 8; ++i) {
        float a = float(i) * 0.785398;
        float n1 = luma(srcAt(uv + vec2(cos(a) / aspect, sin(a)) * 0.03));
        surround += step(n1, lm - 0.2);
    }
    float lightV = smoothstep(0.82, 0.97, lm) * smoothstep(5.5, 7.5, surround);

    fragColor = vec4(sky, clamp(near, 0.0, 1.0), lightV, clamp(up, 0.0, 1.0));
}
