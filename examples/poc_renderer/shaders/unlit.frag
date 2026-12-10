#version 330 core
// unlit.frag — PoC unlit fragment shader. Normal-less geometry and
// UnlitMaterial use the per-vertex Color when present (uHasColors != 0),
// otherwise uBaseColor.rgb. For lines and points, the caller supplies the
// material emissiveColor (§11.2.2.5). Alpha is uBaseColor.a.
//
// A textured Appearance with no Material is unlit per spec (§12.2.5): the
// extractor surfaces it as MaterialModel::Unlit with the image on the Emissive
// slot. When uHasTexture != 0 the texture modulates the (white) surface color so
// the unlit textured surface shows the image — without it the sphere/texture-style
// scenes (Appearance + ImageTexture, no Material) render flat white.
out vec4 FragColor;

in vec4 vColor;
in vec2 vTexCoord;

#include "texgen.glsl"
#include "multitexture.glsl"
in vec3 vPosEye;
in vec3 vNormalEye;

uniform vec4 uBaseColor; // rgb = unlit surface color, a = 1 - transparency.
uniform int  uHasColors; // 1: vColor.rgb replaces uBaseColor.rgb (Color); 2: vColor.a replaces the alpha too (ColorRGBA).
uniform sampler2D uTexture;
uniform int  uHasTexture; // 1 => modulate the surface color by the texture.
uniform int   uAlphaMode;   // 0=Opaque, 1=Mask, 2=Blend, 3=Auto (matches ex::AlphaMode).
uniform float uAlphaCutoff; // MASK discards a fragment whose alpha is below it.

// FillProperties applies to polygons only; the draw path sends mode 1 for
// lines, points, and appearances without FillProperties. Bit 1 fills, bit 2
// hatches. The hatch grid is anchored to the window, in 8-pixel cells.
uniform int uFillMode;
uniform int uHatchStyle;
uniform vec3 uHatchColor;

bool hatchPixel() {
    vec2 p = floor(gl_FragCoord.xy);
    int style = (uHatchStyle >= 1 && uHatchStyle <= 6) ? uHatchStyle : 1;
    bool horizontal = mod(p.y, 8.0) < 1.0;
    bool vertical = mod(p.x, 8.0) < 1.0;
    bool positive = mod(p.x - p.y, 8.0) < 1.0;
    bool negative = mod(p.x + p.y, 8.0) < 1.0;
    if (style == 1) return horizontal;
    if (style == 2) return vertical;
    if (style == 3) return positive;
    if (style == 4) return negative;
    if (style == 5) return horizontal || vertical;
    return positive || negative;
}

// Fog (§24.4.2 / §17 Table 17.5)
// Fragment distance and visibility range use the same scaled fog frame.
uniform vec3  uFogColor;
uniform int   uFogType;            // 0 = LINEAR, 1 = EXPONENTIAL.
uniform float uFogVisibilityRange;
uniform mat3 uEyeToFogDistance;

in float vFogDepth; // §24.4.3 FogCoordinate depth; < 0 = none.

// §17 fog: d = fog-frame distance, V = visibilityRange. LINEAR f = (V-d)/V
// (d<V else 0); EXPONENTIAL f = exp(-d/(V-d)) (d<V else 0).
vec3 applyFog(vec3 color, vec3 posEye) {
    float V = uFogVisibilityRange;
    if (V <= 0.0) return color;       // fog disabled.
    // §24.4.3 FogCoordinate: the authored depth (interpolated, in [0,1])
    // replaces the distance-derived one, whatever the fog type.
    if (vFogDepth >= 0.0) return mix(color, uFogColor, min(vFogDepth, 1.0));
    float d = length(uEyeToFogDistance * posEye);
    float f = 0.0;                    // d >= V => fully fogged.
    if (d < V)
        f = (uFogType == 1) ? exp(-d / (V - d)) : (V - d) / V;
    return color * f + uFogColor * (1.0 - f);
}

void main() {
    // §18.4.3/§18.4.8: the texture samples its own mapping (texgen.glsl).
    vec2 uv = mapUv(0, vPosEye, vNormalEye);
    bool hatch = (uFillMode & 2) != 0 && hatchPixel();
    if ((uFillMode & 1) == 0 && !hatch) discard;
    vec3 rgb = (uHasColors != 0) ? vColor.rgb : uBaseColor.rgb;
    float a  = (uHasColors == 2) ? vColor.a   : uBaseColor.a;
    if (uNumStages > 0) {
        // §18.4.3 MultiTexture over the unlit surface colour.
        vec4 c = applyMultiTexture(vec4(rgb, a), rgb, vec3(1.0), vPosEye, vNormalEye);
        rgb = c.rgb;
        a   = c.a;
    } else if (uHasTexture != 0) {
        vec4 tx = texture(uTexture, uv);
        rgb *= tx.rgb;
        a   *= tx.a;
    }
    if (uAlphaMode == 1 && a < uAlphaCutoff) discard; // MASK (§12.4.2).
    // §17: fog applies to the unlit equation too, as the final step.
    rgb = applyFog(hatch ? uHatchColor : rgb, vPosEye);
    FragColor = vec4(rgb, a);
}
