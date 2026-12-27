#version 330 core
// lit.frag — PoC Phong fragment shader: Blinn-Phong + per-slot texture maps
// + optional tangent-space normal mapping + sRGB gamma output.
//
// LIGHTING MODEL:
//   Up to kMaxLights directional lights in eye space. Two-sided via
//   gl_FrontFacing. The NavigationInfo headlight (§23.4.4) is an additional
//   camera-space light whenever headlight=TRUE (default), independent of the
//   scene's lights.
//
// texture slots (units match the PoC bind order in draw_items.cpp):
//   Unit 0 — diffuse / base-color (uTexture / uHasTexture)
//   Unit 1 — normal map (uNormalTex / uHasNormalTex)      — tangent-space RGB
//   Unit 2 — emissive texture (uEmissiveTex / uHasEmissiveTex)
//   Unit 3 — specular texture (uSpecularTex / uHasSpecularTex)
//   Unit 4 — occlusion texture (uOcclusionTex / uHasOcclusionTex) — R scales the light sum
//   Unit 26 — ambient texture (uAmbientTex / uHasAmbientTex)      — RGB scales the ambient term
//   Unit 27 — shininess texture (uShininessTex / uHasShininessTex) — A scales shininess
// A §34 cube map in slot k is sampled from the draw's cube bank instead
// (multitexture.glsl uSlotCube, slotTexel).
//
// normal mapping: when uHasNormalTex != 0 the tangent-space normal from the
// map is decoded ([0,1]^3 -> [-1,1]^3), scaled by uNormalScale, and transformed
// into eye space via a TBN built from the geometric normal and a synthesized
// tangent frame (Gram-Schmidt from the screen-space derivatives of the position).
// This is a SCREEN-SPACE approximation (no pre-computed tangents in the vertex
// buffer); it suffices for the PoC and avoids an attribute-layout change.
//
// COLOUR SPACE (ADR-0027):
//   Phong shades in display space: colour textures are uploaded without sRGB
//   decode and main.cpp sets uGammaOutput = 0, so authored X3D 3.x colours keep
//   their look and match UnlitMaterial. The uGammaOutput switch remains for
//   callers that want the linear workflow PhysicalMaterial uses.

out vec4 FragColor;

const int kMaxLights = 8;

in vec3 vNormalEye;
in vec3 vPosEye;
in vec4 vColor;
in vec2 vTexCoord;

#include "texgen.glsl"
#include "multitexture.glsl"

uniform vec4 uDiffuse;       // rgb = diffuse/base, a = 1 - transparency.
uniform vec3 uEmissive;      // added unlit (augmented by emissive texture).
uniform vec3 uAmbientColor;  // material ambientIntensity (broadcast); §17 multiplies it by base.
uniform int  uHasColors;     // 1: vColor.rgb replaces uDiffuse.rgb (Color); 2: vColor.a replaces the alpha too (ColorRGBA).

uniform int uFillMode;       // bit 1: fill; bit 2: hatch (polygons only).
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

// Texture slots (all optional — shader guards on Has* flags)
uniform int       uHasTexture;   // 0: diffuse slot absent.
uniform sampler2D uTexture;      // unit 0: diffuse / base-color (or glyph atlas).
uniform int       uGlyphAtlas;   // 1: uTexture is a font coverage atlas (.r = alpha).

uniform int       uHasNormalTex; // 0: no normal map.
uniform vec2 uNormalViewport; // projected span for UV interpolation error
uniform sampler2D uNormalTex;    // unit 1: tangent-space normal map.
uniform float     uNormalScale;  // scales the XY perturbation (default 1.0).

uniform int       uHasEmissiveTex; // 0: no emissive texture.
uniform sampler2D uEmissiveTex;    // unit 2: emissive texture.

uniform int       uHasSpecularTex; // 0: no specular texture.
uniform sampler2D uSpecularTex;    // unit 3: specular texture.

uniform int       uHasOcclusionTex;  // 0: no occlusion texture.
uniform sampler2D uOcclusionTex;     // unit 4: occlusion texture (R).
uniform float     uOcclusionStrength;
uniform int       uHasAmbientTex;    // 0: no ambient texture.
uniform sampler2D uAmbientTex;       // unit 26: ambient texture (RGB), mapping 5.
uniform int       uHasShininessTex;  // 0: no shininess texture.
uniform sampler2D uShininessTex;     // unit 27: shininess texture (A), mapping 6.

// Material params
uniform vec3  uSpecular;     // X3D specularColor (Blinn-Phong tint).
uniform float uShininess;    // X3D shininess [0,1] — exponent = *128.
uniform int   uAlphaMode;    // 0=Opaque, 1=Mask, 2=Blend, 3=Auto (matches ex::AlphaMode).
uniform float uAlphaCutoff;  // Mask threshold.

// Lights
uniform int  uNumLights;
uniform vec3 uLightDirEye[kMaxLights]; // direction of TRAVEL, eye space.
uniform vec3 uLightColor[kMaxLights];   // rgb * intensity: the diffuse and specular terms.
uniform vec3 uLightAmbient[kMaxLights]; // rgb * ambientIntensity: the ambient term (§17.2.2.5).
uniform int uLightType[kMaxLights]; // 0 directional, 1 point, 2 spot.
uniform vec3 uLightPosEye[kMaxLights];
uniform vec3 uLightAttenuation[kMaxLights];
uniform mat3 uLightEyeToFalloff[kMaxLights];
uniform float uLightRadius[kMaxLights];
uniform vec2 uLightCone[kMaxLights]; // beamWidth, cutOffAngle in radians.

#include "shadow.glsl"
#include "projector.glsl"

bool resolveLight(int i, vec3 posEye, out vec3 L, out float atten) {
    if (uLightType[i] == 0) {
        L = normalize(-uLightDirEye[i]);
        atten = shadowVisibility(i, posEye);
        return true;
    }
    vec3 toLight = uLightPosEye[i] - posEye;
    float eyeDistance = length(toLight);
    L = eyeDistance > 1e-6 ? toLight / eyeDistance : vec3(0.0, 0.0, 1.0);
    vec3 fromLight = uLightEyeToFalloff[i] * -toLight;
    float dist = length(fromLight);
    if (dist > uLightRadius[i]) return false;
    vec3 a = uLightAttenuation[i];
    atten = 1.0 / max(a.x + a.y * dist + a.z * dist * dist, 1.0);
    if (uLightType[i] == 2 && dist > 0.0) {
        vec3 axis = normalize(uLightEyeToFalloff[i] * uLightDirEye[i]);
        float ang = acos(clamp(dot(axis, fromLight) / dist, -1.0, 1.0));
        if (ang >= uLightCone[i].y) return false;
        if (ang > uLightCone[i].x && uLightCone[i].y > uLightCone[i].x)
            atten *= (uLightCone[i].y - ang) / (uLightCone[i].y - uLightCone[i].x);
    }
    atten *= shadowVisibility(i, posEye);
    return true;
}


// Output
uniform int uGammaOutput; // 1 => apply LINEARtoSRGB before writing FragColor.

// Fog (§24.4.2 / §17 Table 17.5)
// Fragment distance and visibility range use the same scaled fog frame.
uniform vec3  uFogColor;
uniform int   uFogType;            // 0 = LINEAR, 1 = EXPONENTIAL.
uniform float uFogVisibilityRange;
uniform mat3 uEyeToFogDistance;

// sRGB gamma encoding (approx pow(1/2.2) via piecewise; cleaner than raw pow).
vec3 linearToSRGB(vec3 lin) {
    bvec3 cutoff = lessThan(lin, vec3(0.0031308));
    vec3 lower   = lin * 12.92;
    vec3 upper   = pow(clamp(lin, 0.0, 1.0), vec3(1.0 / 2.4)) * 1.055 - 0.055;
    return mix(upper, lower, cutoff);
}

#include "env.glsl"

in float vFogDepth; // §24.4.3 FogCoordinate depth; < 0 = none.

// §17 fog: fogInterpolant(d) then blend with the fog colour. d = fog-frame
// distance to the viewer, V = visibilityRange. LINEAR f = (V-d)/V (d<V else 0);
// EXPONENTIAL f = exp(-d/(V-d)) (d<V else 0). result = f*color + (1-f)*fogColor.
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
    // §18.4.3/§18.4.8: each slot samples its own mapping (texgen.glsl).
    vec2 uv = mapUv(0, vPosEye, vNormalEye);
    bool hatch = (uFillMode & 2) != 0 && hatchPixel();
    if ((uFillMode & 1) == 0 && !hatch) discard;
    // Base color from diffuse slot ± per-vertex Color
    vec3 base  = (uHasColors != 0) ? vColor.rgb : uDiffuse.rgb;
    float alpha = (uHasColors == 2) ? vColor.a : uDiffuse.a;
    if (uGlyphAtlas != 0) {
        // Font atlas: single-channel coverage in .r. Keep the material color and
        // alpha-test on coverage (no blending in the PoC's opaque depth pass).
        if (texture(uTexture, vTexCoord).r < 0.5) discard;
    } else if (uNumStages > 0) {
        // §18.4.3 MultiTexture: DIFFUSE is the material/vertex diffuse colour.
        vec4 c = applyMultiTexture(vec4(base, alpha), base, uSpecular, vPosEye,
                                   vNormalEye);
        base  = c.rgb;
        alpha = c.a;
    } else if (uHasTexture != 0) {
        vec4 texel = texture(uTexture, uv);
        base  *= texel.rgb;
        alpha *= texel.a;
    }

    // Alpha cut / blend gate
    if (uAlphaMode == 1 && alpha < uAlphaCutoff) discard; // MASK (== ex::AlphaMode::Mask).

    // Geometric normal in eye space (two-sided)
    vec3 Ngeo = normalize(vNormalEye);
    if (!gl_FrontFacing) Ngeo = -Ngeo;

    // Normal mapping (tangent-space, screen-space TBN approximation)
    vec3 N = Ngeo;
    if (uHasNormalTex != 0 || uSlotCube[1] > 0) {
        // Decode tangent-space normal: [0,1]^3 -> [-1,1]^3.
        vec2 nuv = mapUv(1, vPosEye, vNormalEye);
        vec3 tsN = slotTexel(1, texture(uNormalTex, nuv), vPosEye, vNormalEye).rgb * 2.0 - 1.0;
        tsN.xy  *= uNormalScale;
        tsN = normalize(tsN);

        // Build a TBN from derivatives of position and the geometric normal.
        // This is the "derivative TBN" (no precomputed tangent attribute needed).
        vec3 dPdx  = dFdx(vPosEye);
        vec3 dPdy  = dFdy(vPosEye);
        vec2 dUVdx = dFdx(nuv);
        vec2 dUVdy = dFdy(nuv);
        // Scale each UV gradient separately. Differencing interpolated
        // coordinates inherits a few ulps of error from the UV offset.
        vec2 span = max(max(abs(dUVdx), abs(dUVdy)), vec2(1e-37));
        vec2 dx = dUVdx / span;
        vec2 dy = dUVdy / span;
        // At a zero crossing, include the variation over the viewport.
        // Two float epsilons account for the pair of interpolated samples.
        vec2 variation = abs(dx) * uNormalViewport.x + abs(dy) * uNormalViewport.y;
        vec2 error = (1e-6 * abs(nuv)) / span + 2.3841858e-7 * variation;
        float det = dx.x * dy.y - dx.y * dy.x;
        if (abs(det) > 1e-6 + error.x + error.y) {
            vec3 T = normalize((dPdx * dy.y - dPdy * dx.y) * sign(det));
            T = normalize(T - dot(T, Ngeo) * Ngeo);
            vec3 uvBitangent = (dPdy * dx.x - dPdx * dy.x) * sign(det);
            vec3 B = cross(Ngeo, T);
            if (dot(B, uvBitangent) < 0.0) B = -B;
            // Transform tsN into eye space.
            N = normalize(T * tsN.x + B * tsN.y + Ngeo * tsN.z);
        }
    }

    // Emissive: material emissive modulated by emissive texture
    vec3 emissive = uEmissive;
    if (uHasEmissiveTex != 0 || uSlotCube[2] > 0)
        emissive *= slotTexel(2, texture(uEmissiveTex, mapUv(2, vPosEye, vNormalEye)), vPosEye, vNormalEye).rgb;

    // Specular color: material specular ± specular texture
    vec3 specCol = uSpecular;
    if (uHasSpecularTex != 0 || uSlotCube[3] > 0)
        specCol *= slotTexel(3, texture(uSpecularTex, mapUv(3, vPosEye, vNormalEye)), vPosEye, vNormalEye).rgb;

    // Lighting accumulation: the §17.2.2.5 Phong equations as written.
    vec3 V       = normalize(-vPosEye);
    // §17.2.2.3: the shininess texture's alpha scales shininess, the ambient
    // texture's colour scales the ambient parameter.
    float shininess = uShininess;
    if (uHasShininessTex != 0)
        shininess *= texture(uShininessTex, mapUv(6, vPosEye, vNormalEye)).a;
    vec3 ambient = uAmbientColor * base;
    if (uHasAmbientTex != 0)
        ambient *= texture(uAmbientTex, mapUv(5, vPosEye, vNormalEye)).rgb;
    float expo   = shininess * 128.0;
    vec3 lit     = vec3(0.0);

    for (int i = 0; i < uNumLights && i < kMaxLights; ++i) {
        // §17.2.1.2: a light out of this shape's scope adds nothing.
        if ((uLightMask & (1 << i)) == 0) continue;
        vec3 L;
        float atten;
        vec3 projected;
        if (!resolveLight(i, vPosEye, L, atten) || !projectorColor(i, vPosEye, projected))
            continue;
        // ambient_i = light.ambientIntensity × ambientParameter, with
        // ambientParameter = material ambientIntensity × diffuseParameter (the
        // textured/vertex-coloured base). It takes the light's colour and
        // not its intensity.
        lit += ambient * uLightAmbient[i] * atten * projected;
        vec3 lightColor = uLightColor[i] * atten * projected;
        float ndl = max(dot(N, L), 0.0);
        lit      += base * lightColor * ndl;
        // specular_i = intensity × specularParameter × (N·H)^(shininess × 128):
        // the equation has no N·L factor. GLSL leaves pow(0, 0) undefined; the
        // power 0 is 1, as in the CPU rasterizer.
        vec3  H    = L + V;
        float hLen = length(H);
        float ndh  = hLen > 1e-6 ? max(dot(N, H) / hLen, 0.0) : 0.0;
        lit       += specCol * lightColor * (expo > 0.0 ? pow(ndh, expo) : 1.0);
    }

    // X3D 4.1 EnvironmentLight: ambient as the other lights; diffuse from the
    // irradiance coefficients and specular from the specular cube along the
    // reflection, in the space the program shades in (display unless
    // uGammaOutput).
    bool linearShading = uGammaOutput != 0;
    vec3 R = reflect(-V, N);
    for (int e = 0; e < uNumEnv && e < kMaxEnvLights; ++e) {
        lit += ambient * uEnvAmbient[e];
        vec3 E = envIrradiance(e, N);
        lit += base * (linearShading ? E : envEncode(E)) * uEnvColor[e];
        if (envHasSpecular(e))
            lit += specCol * envSpecular(e, R, linearShading) * uEnvColor[e];
    }

    // §17.2.2.3 occlusion(): the occlusion texture's red scales the summed light
    // contributions by occlusionStrength; the emissive term is not occluded.
    if (uHasOcclusionTex != 0 || uSlotCube[4] > 0) {
        float occlusion = slotTexel(4, texture(uOcclusionTex, mapUv(4, vPosEye, vNormalEye)),
                                    vPosEye, vNormalEye).r;
        lit *= mix(1.0, occlusion, uOcclusionStrength);
    }
    lit += emissive;

    // sRGB output encoding
    if (uGammaOutput != 0)
        lit = linearToSRGB(lit);

    // §17: fog is the final step, applied to the output (display) colour.
    lit = applyFog(hatch ? uHatchColor : lit, vPosEye);

    FragColor = vec4(lit, alpha);
}
