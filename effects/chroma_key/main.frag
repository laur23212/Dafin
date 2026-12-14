#version 330 core
in vec2 v_texCoord; out vec4 fragColor;
uniform sampler2D u_currentTexture;

uniform float u_keyHue;    // backdrop hue in degrees: 120 = green, 240 = blue
uniform float u_keySat;    // backdrop saturation 0..1 (HSV); 0 = white, grey or black
uniform float u_keyValue;  // backdrop brightness 0..1 (HSV); with u_keySat 0, 1 = white, 0 = black
uniform float u_tolerance; // how far off the key colour still counts as background
uniform float u_softness;  // width of the alpha ramp at the edge
uniform float u_spill;     // how hard to pull the key colour out of what remains
uniform float u_pedestal;      // 0..1: clears what the key left almost transparent (Filmora's Pedestal)
uniform float u_edgeThickness; // px: below 0 pulls the subject's edge in, above 0 pushes it out
uniform float u_alphaView;     // 1: show the matte (white = kept) instead of the picture
uniform vec2 u_resolution;

// Three ways to key, picked from the key colour (u_keyHue, u_keySat, u_keyValue):
//
//   Hue key (u_keySat and u_keyValue both 1: a hue alone, as every key was before the other two
//   existed, or a pure colour picked from the palette). Unchanged: an absolute threshold tuned
//   for vivid green and blue screens, and spill removal that takes all of the key hue out.
//
//   Measured key (any other coloured key: one read from the frame, or picked from the backdrop).
//   The threshold is relative to the backdrop itself — a pixel is backdrop when it is about as
//   strongly the key hue as the picked colour is — so yellow, cyan, pastel, muted and dark
//   backdrops key as well as a green screen. The score is averaged over the pixel and its four
//   neighbours (the pixel weighted most, so one-pixel hair and text survive), which keeps noise in a dim or washed-out backdrop from leaving specks. Spill
//   removal on the opaque subject is bounded by the backdrop: it takes out at most a quarter of
//   the backdrop's own colour (bounce light is never stronger), and for a warm key hue (red,
//   orange, yellow, pink) it spares skin. On the subject's edge, where the backdrop bleeds in,
//   both bounds are dropped and the removal is complete.
//
//   Plain key (white, grey, black: no hue at all). Colour distance, see neutralAlpha.

const vec3 kRec709 = vec3(0.2126, 0.7152, 0.0722);

// Chroma magnitude scales with brightness, so a shadowed fold of the screen reads
// as far less green than a lit one and survives the key. Dividing the score by
// luma removes that; the floor keeps near-black pixels — where chroma is mostly
// sensor noise — from being amplified into a false key. A measured key lowers the
// floor to half its own brightness, so a dark backdrop (navy, forest green) is not
// clipped by it and its shadows still key.
const float kLumaFloor = 0.15;

// A key with this little chroma has no usable hue (white, grey, black, a washed-out pastel), so
// the matte moves from the hue key to a colour-distance key across this range of key chroma.
// Every fully saturated hue lies well above it (pure yellow, the least, has ~0.50).
const vec2 kNeutralChroma = vec2(0.04, 0.10);

// Measured key, spill on the opaque subject: at most this share of the backdrop's own key-hue
// colour is removed, and skin keeps key-hue colour up to kSkinKeep of it. Both give way on an
// edge, a pixel where one of the five sampled for the matte is keyed.
const float kSpillShare = 0.25;
const float kSkinKeep = 0.30;
const vec3 kSkin = vec3(0.92, 0.72, 0.60);

// Set once in main from the uniforms (GLSL does not allow uniform-based global initialisers).
vec2 gKeyDir;       // unit chroma direction of the key hue
vec3 gKeyRgb;       // the key colour
float gHueWeight;   // 0: plain key only, 1: hue or measured key only
bool gMeasured;     // measured key rather than the hue key
float gFloor;       // luma floor of the measured key
float gKeyScore;    // the key colour's own score (measured key)

vec2 chromaOf(vec3 c, float y)
{
    return vec2((c.b - y) * 0.5389, (c.r - y) * 0.6350);
}

vec3 hueToRgb(float degrees)
{
    float h = mod(degrees, 360.0) / 60.0;
    float x = 1.0 - abs(mod(h, 2.0) - 1.0);
    if (h < 1.0) return vec3(1.0, x, 0.0);
    if (h < 2.0) return vec3(x, 1.0, 0.0);
    if (h < 3.0) return vec3(0.0, 1.0, x);
    if (h < 4.0) return vec3(0.0, x, 1.0);
    if (h < 5.0) return vec3(x, 0.0, 1.0);
    return vec3(1.0, 0.0, x);
}

// How strongly a pixel is the key hue: its chroma along the key direction less what lies across
// it, over its brightness.
float hueScore(vec3 rgb, float lumaFloor)
{
    float y = dot(rgb, kRec709);
    vec2 pc = chromaOf(rgb, y);
    float along = dot(pc, gKeyDir);
    float across = length(pc - along * gKeyDir);
    return (along - across) / max(y, lumaFloor);
}

// The hue key: how much of a pixel it keeps, 0 (backdrop) to 1 (subject).
float keyAlpha(vec3 rgb)
{
    float score = hueScore(rgb, kLumaFloor);

    // Tolerance sets the centre of the alpha ramp rather than its start. A pixel on
    // an antialiased or motion-blurred edge is part screen and part subject, so its
    // score lands between the two; a ramp starting at the screen's score would leave
    // that whole blend opaque and ring the subject with a hard fringe. Centred, the
    // blend falls through the ramp and comes out partly transparent, as it should.
    float centre = mix(0.75, 0.05, clamp(u_tolerance, 0.0, 1.0));
    float width = mix(0.05, 0.60, clamp(u_softness, 0.0, 1.0));
    return 1.0 - smoothstep(centre - width * 0.5, centre + width * 0.5, score);
}

// The measured key's alpha ramp over the score as a share of the backdrop's own (1 = as strongly
// the key hue as the picked colour, 0 = neutral, below 0 = another hue).
float ratioAlpha(float ratio)
{
    float centre = mix(0.85, 0.25, clamp(u_tolerance, 0.0, 1.0));
    float width = mix(0.10, 0.60, clamp(u_softness, 0.0, 1.0));
    return 1.0 - smoothstep(centre - width * 0.5, centre + width * 0.5, ratio);
}

// The measured key, averaged over a plus of five pixels. `edge` is how much the most keyed of
// those five is keyed: 0 inside the subject, towards 1 beside the backdrop.
float measuredAlpha(vec2 uv, out float edge)
{
    vec2 texel = 1.0 / max(u_resolution, vec2(1.0));
    float s0 = hueScore(texture(u_currentTexture, uv).rgb, gFloor);
    float s1 = hueScore(texture(u_currentTexture, uv + vec2(texel.x, 0.0)).rgb, gFloor);
    float s2 = hueScore(texture(u_currentTexture, uv - vec2(texel.x, 0.0)).rgb, gFloor);
    float s3 = hueScore(texture(u_currentTexture, uv + vec2(0.0, texel.y)).rgb, gFloor);
    float s4 = hueScore(texture(u_currentTexture, uv - vec2(0.0, texel.y)).rgb, gFloor);
    float keyScore = max(gKeyScore, 1e-4);
    float leastKept = min(min(min(ratioAlpha(s0 / keyScore), ratioAlpha(s1 / keyScore)),
                              min(ratioAlpha(s2 / keyScore), ratioAlpha(s3 / keyScore))),
                          ratioAlpha(s4 / keyScore));
    edge = 1.0 - leastKept;
    // The pixel itself counts most (0.4), so a one-pixel line of hair or text keeps its matte.
    return ratioAlpha((0.4 * s0 + 0.15 * (s1 + s2 + s3 + s4)) / keyScore);
}

// The colour-distance key for keys with no hue: how far the pixel is from the key colour in
// luma and chroma. Chroma counts double, so an off-white (cream paper, a pale skin tone) reads as
// further from a white key than its brightness alone would say. Tolerance's range is tighter than
// the hue key's: near-white subject detail (silver, paper, highlights) sits close to a white
// backdrop, and the default should keep it.
float neutralAlpha(vec3 rgb)
{
    float y = dot(rgb, kRec709);
    float keyY = dot(gKeyRgb, kRec709);
    vec2 dc = chromaOf(rgb, y) - chromaOf(gKeyRgb, keyY);
    float dist = sqrt((y - keyY) * (y - keyY) + 4.0 * dot(dc, dc));
    float centre = mix(0.01, 0.20, clamp(u_tolerance, 0.0, 1.0));
    float width = mix(0.02, 0.30, clamp(u_softness, 0.0, 1.0));
    return smoothstep(centre - width * 0.5, centre + width * 0.5, dist);
}

// The matte at uv, weighted between the keys by how much hue the key colour has. `edge`: see
// measuredAlpha (0 for the other keys).
float matteAt(vec2 uv, out float edge)
{
    edge = 0.0;
    vec3 rgb = texture(u_currentTexture, uv).rgb;
    if (gHueWeight <= 0.0)
        return neutralAlpha(rgb);
    float hueAlpha = gMeasured ? measuredAlpha(uv, edge) : keyAlpha(rgb);
    if (gHueWeight >= 1.0)
        return hueAlpha;
    return mix(neutralAlpha(rgb), hueAlpha, gHueWeight);
}

void main()
{
    vec4 src = texture(u_currentTexture, v_texCoord);

    vec3 hueRgb = hueToRgb(u_keyHue);
    gKeyDir = normalize(chromaOf(hueRgb, dot(hueRgb, kRec709)));
    float keySat = clamp(u_keySat, 0.0, 1.0);
    float keyValue = clamp(u_keyValue, 0.0, 1.0);
    gKeyRgb = keyValue * mix(vec3(1.0), hueRgb, keySat);
    float keyY = dot(gKeyRgb, kRec709);
    float keyChroma = length(chromaOf(gKeyRgb, keyY));
    gHueWeight = smoothstep(kNeutralChroma.x, kNeutralChroma.y, keyChroma);
    gMeasured = keySat < 0.999 || keyValue < 0.999;
    gFloor = gMeasured ? clamp(0.5 * keyY, 0.03, kLumaFloor) : kLumaFloor;
    gKeyScore = keyChroma / max(keyY, gFloor);

    float y = dot(src.rgb, kRec709);
    vec2 pc = chromaOf(src.rgb, y);
    float along = dot(pc, gKeyDir);
    float edge;
    float alpha = matteAt(v_texCoord, edge);

    // Edge Thickness: the matte's smallest (thinner) or largest (thicker) value over a ring of
    // that many pixels — an erode or a dilate of the subject's edge. 0, the default, skips it.
    float radius = min(abs(u_edgeThickness), 10.0);
    if (radius > 0.01) {
        vec2 ring = vec2(radius) / max(u_resolution, vec2(1.0));
        float thinner = alpha;
        float thicker = alpha;
        for (int i = 0; i < 8; ++i) {
            float angle = float(i) * 0.78539816;
            vec2 uv = v_texCoord + vec2(cos(angle), sin(angle)) * ring;
            float ringEdge;
            float edgeAlpha = matteAt(uv, ringEdge);
            thinner = min(thinner, edgeAlpha);
            thicker = max(thicker, edgeAlpha);
        }
        alpha = u_edgeThickness < 0.0 ? thinner : thicker;
    }

    // Pedestal lifts the floor of the matte: what the key left nearly see-through (noise in
    // the screen, a faint shadow) goes fully transparent. 0, the default, changes nothing.
    float pedestal = clamp(u_pedestal, 0.0, 1.0) * 0.5;
    alpha = clamp((alpha - pedestal) / (1.0 - pedestal), 0.0, 1.0);

    // Alpha Channel: the matte itself, white where the subject is kept, to judge the key by.
    if (u_alphaView > 0.5) {
        fragColor = vec4(vec3(alpha * src.a), 1.0);
        return;
    }

    // Screen bounce tints what survives, worst along the subject's edge. Subtract the
    // key-hue component of the chroma and rebuild RGB: luma and the across-axis colour
    // survive, so a warm or blue foreground keeps its character instead of going grey.
    // Removal scales up as alpha falls — a mostly-screen pixel is mostly screen colour,
    // and alpha here is straight, not premultiplied, so that colour still tints the
    // composite and would otherwise ring the subject with a halo.
    float spillStrength = mix(1.0, clamp(u_spill, 0.0, 1.0), alpha);
    float removal = max(along, 0.0);
    if (gMeasured) {
        // The backdrop's own key-hue colour at this pixel's brightness.
        float backdropAlong = gKeyScore * max(y, gFloor);
        float interior = 1.0 - smoothstep(0.15, 0.40, edge);
        // Skin protection, for warm keys only: green, blue and cyan point away from skin, so
        // their despill stays complete, as it always was.
        vec2 skinDir = normalize(chromaOf(kSkin, dot(kSkin, kRec709)));
        float protect = smoothstep(0.0, 0.5, dot(gKeyDir, skinDir)) * interior;
        float keep = kSkinKeep * protect * backdropAlong * alpha;
        float bounded = smoothstep(0.6, 1.0, alpha) * interior;
        float most = backdropAlong * (1.0 - bounded * (1.0 - kSpillShare));
        removal = min(max(along - keep, 0.0), most);
    }
    vec2 corrected = pc - removal * spillStrength * gKeyDir;
    float r = corrected.y / 0.6350 + y;
    float b = corrected.x / 0.5389 + y;
    float g = (y - 0.2126 * r - 0.0722 * b) / 0.7152;

    vec3 hueKeyed = clamp(vec3(r, g, b), 0.0, 1.0);

    // A white (or grey, or black) backdrop has no hue to subtract; what it leaves on the edge is
    // the backdrop blended in. Undo that blend — the edge pixel is alpha parts subject and the
    // rest key colour — so a soft edge does not keep a pale (or dark) halo over the new
    // background. Spill Suppression sets how much; the floor on alpha keeps the near-transparent
    // rim, where the division would only amplify noise, from flaring.
    float kept = max(alpha, 0.05);
    vec3 unblended = clamp((src.rgb - (1.0 - kept) * gKeyRgb) / kept, 0.0, 1.0);
    vec3 neutralKeyed = mix(src.rgb, unblended, clamp(u_spill, 0.0, 1.0));

    fragColor = vec4(mix(neutralKeyed, hueKeyed, gHueWeight), src.a * alpha);
}
