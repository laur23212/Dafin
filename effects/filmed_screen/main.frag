#version 330 core
// Filmed Screen: the clip shown on a real screen (LCD, CRT, phone) and filmed with a camera.
// One pass. Each output pixel casts a ray from a virtual camera onto the tilted screen plane,
// samples the clip there through a subpixel grid, then adds the lens: depth of field across the
// tilted plane, barrel bulge, chromatic aberration, glow, flicker, glare and vignette.
in vec2 v_texCoord;
out vec4 fragColor;
uniform sampler2D u_currentTexture;
uniform vec2 u_resolution;
uniform float u_time;

// Screen
uniform float screenType;      // 0 LCD monitor, 1 CRT TV, 2 phone (OLED), 3 clean
uniform float pixelSize;
uniform float gridStrength;
uniform float moire;
uniform float brightness;
uniform float glow;
uniform float flicker;
uniform float flickerSpeed;
uniform float glare;
// Camera
uniform float zoom;
uniform vec2 lookAt;
uniform float tiltUpDown;
uniform float tiltLeftRight;
uniform float roll;
// Movement
uniform float pushIn;
uniform float panLeftRight;
uniform float panUpDown;
uniform float drift;
// Focus
uniform float focusBlur;
uniform vec2 focusPoint;
uniform float focusRange;
// Lens
uniform float lensBulge;
uniform float chromatic;
uniform float rgbSplit;
uniform float vignette;
uniform vec3 surround;

const float PI = 3.14159265;
const float TAN_HALF_FOV = 0.36397;   // 40 degree vertical field of view
// Scale each subpixel mask so a white screen keeps its average brightness.
const float LCD_NORM = 2.45;
const float CRT_NORM = 3.15;
const float OLED_NORM = 7.9;

float hash1(float n) { return fract(sin(n * 12.9898) * 43758.5453); }

// ---- camera ------------------------------------------------------------------------------------
float g_aspect;
vec3 g_camPos;
mat3 g_camRot;

mat3 rotX(float a) { float c = cos(a), s = sin(a); return mat3(1, 0, 0, 0, c, s, 0, -s, c); }
mat3 rotY(float a) { float c = cos(a), s = sin(a); return mat3(c, 0, -s, 0, 1, 0, s, 0, c); }
mat3 rotZ(float a) { float c = cos(a), s = sin(a); return mat3(c, s, 0, -s, c, 0, 0, 0, 1); }

void setupCamera() {
    float t = u_time;
    float wobble = drift * (sin(t * 0.63) + 0.55 * sin(t * 1.71 + 1.3));
    float wobble2 = drift * (sin(t * 0.47 + 2.1) + 0.5 * sin(t * 1.37 + 0.4));
    float z = max(zoom * (1.0 + pushIn * 0.08 * t), 0.05);
    float dist = (0.5 / TAN_HALF_FOV) / z;
    // Look-at point on the screen plane (screen spans x in [-aspect/2, aspect/2], y in [-0.5, 0.5]).
    vec2 target = (lookAt - 0.5) * vec2(g_aspect, 1.0);
    target += vec2(panLeftRight, panUpDown) * 0.05 * t;
    target += vec2(wobble, wobble2) * 0.012 / z;
    float pitch = radians(tiltUpDown + wobble2 * 0.6);
    float yaw = radians(-tiltLeftRight + wobble * 0.6);
    float rl = radians(roll + wobble * 0.4);
    g_camRot = rotY(yaw) * rotX(pitch) * rotZ(rl);
    vec3 fwd = g_camRot * vec3(0.0, 0.0, 1.0);
    g_camPos = vec3(target, 0.0) - fwd * dist;
}

// Lens bulge (barrel when positive) on normalized device coordinates, y down.
vec2 bulge(vec2 p, float k) {
    vec2 q = p * vec2(g_aspect, 1.0) / length(vec2(g_aspect, 1.0));
    float r2 = dot(q, q);
    // Pinch is kept gentle (at most 30 %) so the picture can never fold over itself.
    float kk = k > 0.0 ? k : k * 0.3;
    return p * (1.0 + kk * r2) / (1.0 + max(k, 0.0) * 0.45);
}

// Casts the ray through ndc p onto the screen plane. xy = screen uv, z = camera depth (< 0 = miss).
vec3 castRay(vec2 p) {
    vec3 dir = g_camRot * vec3(p.x * TAN_HALF_FOV * g_aspect, p.y * TAN_HALF_FOV, 1.0);
    if (dir.z <= 1e-4) return vec3(0.0, 0.0, -1.0);
    float t = -g_camPos.z / dir.z;
    if (t <= 0.0) return vec3(0.0, 0.0, -1.0);
    vec3 hit = g_camPos + dir * t;
    vec2 uv = hit.xy / vec2(g_aspect, 1.0) + 0.5;
    if (screenType > 0.5 && screenType < 1.5) {   // CRT glass is curved
        vec2 c = uv - 0.5;
        uv = 0.5 + c * (1.0 + 0.09 * dot(c, c) * 4.0) / 1.09;
    }
    return vec3(uv, t);
}

// ---- screen surface ----------------------------------------------------------------------------
vec3 g_cells;   // xy = cells across the screen, z = cell footprint in cells per output pixel

vec3 subpixelGrid(vec2 uv) {
    vec2 c = uv * g_cells.xy;
    vec2 f = fract(c);
    vec3 phase = vec3(0.0, 1.0, 2.0) / 3.0;
    vec3 m;
    if (screenType < 0.5) {                     // LCD: square cells, dark gaps, RGB stripes
        float gx = smoothstep(0.0, 0.2, f.x) * smoothstep(1.0, 0.8, f.x);
        float gy = smoothstep(0.0, 0.22, f.y) * smoothstep(1.0, 0.78, f.y);
        vec3 s = 0.45 + 0.55 * max(cos(2.0 * PI * (c.x - phase - 1.0 / 6.0)), 0.0);
        m = gx * gy * s * LCD_NORM;
    } else if (screenType < 1.5) {              // CRT: shadow-mask triads with scanlines
        float rowShift = mod(floor(c.y), 2.0) * 0.5;
        vec3 s = 0.35 + 0.65 * max(cos(2.0 * PI * (c.x + rowShift - phase - 1.0 / 6.0)), 0.0);
        float scan = pow(sin(PI * f.y), 1.6);
        m = s * scan * CRT_NORM;
    } else {                                    // OLED phone: round subpixel dots
        vec2 sub = vec2(fract(c.x * 3.0), f.y) - 0.5;
        float dotMask = smoothstep(0.5, 0.3, length(sub * vec2(1.0, 1.4)));
        float idx = mod(floor(c.x * 3.0), 3.0);
        vec3 ch = vec3(idx < 0.5 ? 1.0 : 0.0, (idx > 0.5 && idx < 1.5) ? 1.0 : 0.0, idx > 1.5 ? 1.0 : 0.0);
        m = ch * dotMask * OLED_NORM;
    }
    // Fade the grid out once a cell gets smaller than a pixel, unless Moire asks to keep it
    // (keeping it then aliases into the rainbow interference you get when filming a screen).
    float keep = 1.0 - smoothstep(0.3, 0.85, g_cells.z * (1.0 - 0.9 * moire));
    return mix(vec3(1.0), m, gridStrength * keep);
}

float g_flicker;

vec3 screenColor(vec2 uvR, vec2 uvG, vec2 uvB, float aaPx) {
    vec2 split = vec2(rgbSplit * 0.006, 0.0);
    vec3 col;
    col.r = texture(u_currentTexture, clamp(uvR + split, 0.0, 1.0)).r;
    col.g = texture(u_currentTexture, clamp(uvG, 0.0, 1.0)).g;
    col.b = texture(u_currentTexture, clamp(uvB - split, 0.0, 1.0)).b;
    if (screenType < 2.5) col *= subpixelGrid(uvG);
    col *= brightness * g_flicker;
    if (screenType > 0.5 && screenType < 1.5) {   // CRT rolling brightness bar
        float bar = fract(uvG.y * 0.7 - u_time * (0.12 + flickerSpeed * 0.5));
        col *= 1.0 - flicker * 0.12 * smoothstep(0.0, 0.3, bar) * smoothstep(0.6, 0.3, bar);
    }
    // Glare: a soft diagonal reflection on the glass that also lifts the blacks a little.
    float band = smoothstep(0.55, 0.0, abs(uvG.x * 0.8 + uvG.y * 0.6 - 0.55));
    col = col * (1.0 - 0.12 * glare) + glare * (0.05 + 0.16 * band);
    // Screen edge (antialiased); CRT corners are rounded.
    vec2 e = min(uvG, 1.0 - uvG);
    if (screenType > 0.5 && screenType < 1.5) {
        vec2 d = max(0.06 - e, 0.0);
        e = vec2(0.06 - length(d));
    }
    float inside = smoothstep(0.0, aaPx, min(e.x, e.y));
    return mix(surround, col, inside);
}

void main() {
    g_aspect = u_resolution.x / max(u_resolution.y, 1.0);
    float pxScale = u_resolution.y / 1080.0;
    setupCamera();
    g_flicker = 1.0 - flicker * 0.3 * hash1(floor(u_time * (6.0 + flickerSpeed * 40.0)))
                    - flicker * 0.05 * sin(u_time * (40.0 + flickerSpeed * 80.0));

    vec2 p = v_texCoord * 2.0 - 1.0;
    vec2 q = p * vec2(g_aspect, 1.0) / length(vec2(g_aspect, 1.0));
    float r2 = dot(q, q);
    float ca = chromatic * 0.018 * r2;
    vec2 pG = bulge(p, lensBulge);
    vec3 hitG = castRay(pG);
    if (hitG.z < 0.0) { fragColor = vec4(surround, 1.0); return; }
    vec2 uvR = castRay(bulge(p * (1.0 + ca), lensBulge)).xy;
    vec2 uvB = castRay(bulge(p * (1.0 - ca), lensBulge)).xy;

    // Screen-uv change per output pixel, for the blur taps and for filtering the grid.
    vec2 px = 2.0 / u_resolution;
    vec2 jx = castRay(bulge(p + vec2(px.x, 0.0), lensBulge)).xy - hitG.xy;
    vec2 jy = castRay(bulge(p + vec2(0.0, px.y), lensBulge)).xy - hitG.xy;
    float cellsY = 1080.0 / max(pixelSize, 0.5);
    g_cells.xy = vec2(cellsY * g_aspect, cellsY);
    g_cells.z = max(length(jx * g_cells.xy), length(jy * g_cells.xy));
    float aaPx = max(length(jx), length(jy)) * 1.5;

    // Depth of field across the tilted plane: blur grows with distance from the focus depth.
    vec3 hitF = castRay(bulge(focusPoint * 2.0 - 1.0, lensBulge));
    float zf = hitF.z > 0.0 ? hitF.z : hitG.z;
    float rel = abs(hitG.z - zf) / zf;
    float coc = focusBlur * max(rel - focusRange * 0.2, 0.0) * 260.0 * pxScale;
    coc += focusBlur * 1.2 * pxScale;           // a camera is never perfectly sharp on a screen
    coc = min(coc, 48.0 * pxScale);

    vec3 col;
    if (coc < 0.6) {
        col = screenColor(uvR, hitG.xy, uvB, aaPx);
    } else {
        // Blur footprint makes the grid average out naturally, so widen the filter too.
        g_cells.z = max(g_cells.z, coc * 0.5 * g_cells.z);
        vec3 acc = vec3(0.0);
        // More taps for wide blur, and the spiral turned per pixel so the remaining sparseness
        // reads as fine grain instead of ghost copies of edges.
        int N = coc < 6.0 * pxScale ? 12 : 28;
        float spin = 6.2831853 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        for (int i = 0; i < N; ++i) {
            float fi = float(i) + 0.5;
            float r = sqrt(fi / float(N)) * coc;
            float a = fi * 2.39996 + spin;
            vec2 o = vec2(cos(a), sin(a)) * r;
            vec2 d = jx * o.x + jy * o.y;
            acc += screenColor(uvR + d, hitG.xy + d, uvB + d, aaPx + coc * length(jx));
        }
        col = acc / float(N);
    }

    // Glow: light bleeding from the bright parts of the screen into the lens. Taps on a turned
    // spiral (not a fixed ring) so bright edges spread into a soft halo instead of copies.
    if (glow > 0.001) {
        float gr = (40.0 + coc) * pxScale;
        float spinG = 6.2831853 * fract(52.9829189 * fract(dot(gl_FragCoord.yx, vec2(0.06711056, 0.00583715))));
        vec3 g = vec3(0.0);
        float wsum = 0.0;
        for (int i = 0; i < 12; ++i) {
            float fi = float(i) + 0.5;
            float rr = sqrt(fi / 12.0);
            float a = fi * 2.39996 + spinG;
            vec2 o = vec2(cos(a), sin(a)) * rr * gr;
            vec2 uv = hitG.xy + jx * o.x + jy * o.y;
            vec3 s = texture(u_currentTexture, clamp(uv, 0.0, 1.0)).rgb * brightness * g_flicker;
            float inside = step(0.0, min(min(uv.x, uv.y), min(1.0 - uv.x, 1.0 - uv.y)));
            float w = 1.0 - rr * 0.7;
            g += max(s - 0.6, 0.0) * inside * w;
            wsum += w;
        }
        col += glow * g / wsum * 1.6;
    }

    // Lens vignette.
    float v = smoothstep(0.25, 1.15, sqrt(r2) * 1.1);
    col *= 1.0 - vignette * 0.85 * v;
    // Soft shoulder above 0.7: whites settle at light grey like a filmed screen, and the bright
    // subpixels keep their shape instead of clipping flat.
    vec3 over = max(col - 0.7, 0.0);
    col = min(col, 0.7) + 0.3 * (1.0 - exp(-over / 0.3));
    fragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
