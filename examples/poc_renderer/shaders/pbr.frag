#version 330 core
// pbr.frag — PoC PhysicalMaterial (metallic-roughness) fragment shader.
//
// Implements the glTF 2.0 §3.9 metallic-roughness BRDF using analytic
// directional and positional lights, plus image-based light from EnvironmentLights
// (env.glsl).
//
// BRDF summary:
//   f = f_diffuse + f_specular
//   f_diffuse  = (1 - metallic) * baseColor / pi
//   f_specular = D(h) * G(l,v) * F(v,h) / (4 * NdotL * NdotV)
//   D = GGX / Trowbridge-Reitz: alpha^2 / (pi*(NdotH^2*(alpha^2-1)+1)^2)
//   G = Schlick-Smith GGX: separate NdotV and NdotL terms with k=alpha/2
//   F = Schlick: F0 + (1-F0)*(1-VdotH)^5; F0 = mix(0.04, baseColor, metallic)
//
// texture slots (units match the PoC bind order in draw_items.cpp):
//   Unit 0 — base-color (uBaseColorTex / uHasBaseColorTex)   — sRGB
//   Unit 1 — normal map (uNormalTex / uHasNormalTex)         — linear
//   Unit 2 — emissive   (uEmissiveTex / uHasEmissiveTex)     — sRGB
//   Unit 3 — metallic-roughness (uMetallicRoughnessTex)      — linear
//             G=roughness, B=metallic (R unused — see unit 4).
//   Unit 4 — occlusion  (uOcclusionTex / uHasOcclusionTex)   — linear (R only)
// A §34 cube map in slot k is sampled from the draw's cube bank instead
// (multitexture.glsl uSlotCube, slotTexel).
//
// output: always sRGB (linearToSRGB applied at the end).
// two-sided: N flipped via gl_FrontFacing, same as lit.frag.
// normal mapping: same screen-space derivative TBN as lit.frag.

out vec4 FragColor;

const int kMaxLights = 8;
const float PI = 3.14159265358979323846;

in vec3 vNormalEye;
in vec3 vPosEye;
in vec4 vColor;
in vec2 vTexCoord;

#include "texgen.glsl"
#include "multitexture.glsl"

// Material params (physical model)
uniform vec4  uBaseColor;    // rgb = baseColor, a = 1 - transparency.
uniform float uMetallic;     // [0,1].
uniform float uRoughness;    // [0,1] — remapped to alpha = roughness^2.
uniform vec3  uEmissive;     // emissive contribution (pre-multiplied).
uniform float uNormalScale;  // normal map strength.
uniform float uOcclusionStrength; // AO strength.

// Alpha
uniform int   uAlphaMode;    // 0=Opaque, 1=Mask, 2=Blend, 3=Auto (matches ex::AlphaMode).
uniform float uAlphaCutoff;

// Vertex color override
uniform int uHasColors;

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

// Texture slots
uniform int       uHasBaseColorTex;
uniform sampler2D uBaseColorTex;    // unit 0.

uniform int       uHasNormalTex;
uniform vec2 uNormalViewport; // projected span for UV interpolation error
uniform sampler2D uNormalTex;       // unit 1.

uniform int       uHasEmissiveTex;
uniform sampler2D uEmissiveTex;     // unit 2.

uniform int       uHasMetallicRoughnessTex;
uniform sampler2D uMetallicRoughnessTex; // unit 3: ORM (R=AO, G=rough, B=metal).

uniform int       uHasOcclusionTex;
uniform sampler2D uOcclusionTex;    // unit 4: separate occlusion (R channel).

// Lights
uniform int  uNumLights;
uniform vec3 uLightDirEye[kMaxLights]; // direction of TRAVEL, eye space.
uniform vec3 uLightColor[kMaxLights];   // rgb * intensity.
uniform vec3 uLightAmbient[kMaxLights]; // rgb * ambientIntensity: the ambient term.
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


// Fog (§24.4.2 / §17 Table 17.5)
// Fragment distance and visibility range use the same scaled fog frame.
uniform vec3  uFogColor;
uniform int   uFogType;            // 0 = LINEAR, 1 = EXPONENTIAL.
uniform float uFogVisibilityRange;
uniform mat3 uEyeToFogDistance;

// GGX BRDF helpers

// GGX normal distribution function (Trowbridge-Reitz).
float D_GGX(float NdotH, float alpha2) {
    float denom = NdotH * NdotH * (alpha2 - 1.0) + 1.0;
    return alpha2 / (PI * denom * denom);
}

// Schlick-Smith visibility function (combined G/4NL*NV).
float V_SmithGGXCorrelated(float NdotL, float NdotV, float alpha2) {
    float GV = NdotL * sqrt(NdotV * NdotV * (1.0 - alpha2) + alpha2);
    float GL = NdotV * sqrt(NdotL * NdotL * (1.0 - alpha2) + alpha2);
    return 0.5 / max(GV + GL, 1e-5);
}

// Schlick Fresnel approximation.
float schlickGrazingFactor(float VdotH) {
    float f = 1.0 - VdotH;
    float f2 = f * f;
    return f2 * f2 * f;
}

// sRGB gamma encoding (piecewise, same as lit.frag).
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
    // Base color
    vec4 baseCol = uBaseColor;
    if (uHasColors != 0) baseCol.rgb = vColor.rgb; // Color and ColorRGBA
    if (uHasColors == 2) baseCol.a = vColor.a;     // ColorRGBA only (§17.2.2.3)
    if (uNumStages > 0) {
        // §18.4.3 MultiTexture over the base colour (stages uploaded sRGB).
        baseCol = applyMultiTexture(baseCol, baseCol.rgb, vec3(1.0), vPosEye,
                                   vNormalEye);
    } else if (uHasBaseColorTex != 0) {
        // Base-color textures are uploaded as GL_SRGB8_ALPHA8, so the GPU already
        // linearizes on sample — do not pow(2.2) again here (that double-decodes
        // and darkens). Matches lit.frag, which also trusts the hardware decode.
        baseCol *= texture(uBaseColorTex, uv);
    }
    float alpha = baseCol.a;
    if (uAlphaMode == 1 && alpha < uAlphaCutoff) discard; // MASK (== ex::AlphaMode::Mask).

    // Metallic / roughness from ORM texture or uniforms
    float metallic  = uMetallic;
    float roughness = uRoughness;
    if (uHasMetallicRoughnessTex != 0 || uSlotCube[3] > 0) {
        vec3 orm = slotTexel(3, texture(uMetallicRoughnessTex, mapUv(3, vPosEye, vNormalEye)), vPosEye, vNormalEye).rgb;
        // glTF: G = roughness, B = metallic (R unused — occlusion is separate).
        roughness *= orm.g;
        metallic  *= orm.b;
    }
    float alpha2 = max(roughness * roughness, 0.001);
    alpha2 = alpha2 * alpha2; // perceptual roughness -> linear alpha^2

    // Occlusion
    // AO comes only from the occlusion slot (PhysicalMaterial.occlusionTexture,
    // §12.4.6). The metallic-roughness texture carries roughness in G and
    // metallic in B; its R channel is not an occlusion source unless the map is
    // explicitly ORM-packed (the extractor emits no such marker).
    float ao = 1.0;
    if (uHasOcclusionTex != 0 || uSlotCube[4] > 0) {
        ao = slotTexel(4, texture(uOcclusionTex, mapUv(4, vPosEye, vNormalEye)), vPosEye, vNormalEye).r;
    }
    ao = mix(1.0, ao, uOcclusionStrength);

    // Geometric normal (two-sided)
    vec3 Ngeo = normalize(vNormalEye);
    if (!gl_FrontFacing) Ngeo = -Ngeo;

    // Normal mapping (same derivative-TBN approach as lit.frag)
    vec3 N = Ngeo;
    if (uHasNormalTex != 0 || uSlotCube[1] > 0) {
        vec2 nuv = mapUv(1, vPosEye, vNormalEye);
        vec3 tsN = slotTexel(1, texture(uNormalTex, nuv), vPosEye, vNormalEye).rgb * 2.0 - 1.0;
        tsN.xy *= uNormalScale;
        tsN = normalize(tsN);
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
            N = normalize(T * tsN.x + B * tsN.y + Ngeo * tsN.z);
        }
    }

    // PBR setup
    vec3 V    = normalize(-vPosEye);
    float NdV = max(dot(N, V), 0.0);
    // Dielectric base reflectance 0.04; metals absorb diffuse.
    vec3 F0  = mix(vec3(0.04), baseCol.rgb, metallic);
    // Diffuse color for non-metals.
    vec3 diffColor = (1.0 - metallic) * baseCol.rgb;

    // Emissive
    vec3 emissive = uEmissive;
    if (uHasEmissiveTex != 0 || uSlotCube[2] > 0) {
        // Emissive textures are uploaded sRGB (GL_SRGB8_ALPHA8) → GPU linearizes
        // on sample; no shader pow(2.2) (would double-decode). Matches lit.frag.
        vec3 et = slotTexel(2, texture(uEmissiveTex, mapUv(2, vPosEye, vNormalEye)), vPosEye, vNormalEye).rgb;
        emissive *= et;
    }

    // Light accumulation (analytic GGX BRDF, directional and positional lights)
    vec3 reflected = vec3(0.0);

    for (int i = 0; i < uNumLights && i < kMaxLights; ++i) {
        // §17.2.1.2: a light out of this shape's scope adds nothing.
        if ((uLightMask & (1 << i)) == 0) continue;
        vec3 L;
        float atten;
        vec3 projected;
        if (!resolveLight(i, vPosEye, L, atten) || !projectorColor(i, vPosEye, projected))
            continue;
        // Per-light ambient (normal-independent, so applied before the NdL
        // gate below). PhysicalMaterial has no ambientIntensity field, so the
        // ambient surface is diffColor.
        reflected += diffColor * uLightAmbient[i] * atten * projected;
        vec3 lightColor = uLightColor[i] * atten * projected;
        float NdL = max(dot(N, L), 0.0);
        if (NdL <= 0.0 || NdV <= 0.0) continue;

        vec3  H    = normalize(L + V);
        float NdH  = max(dot(N, H), 0.0);
        float VdH  = max(dot(V, H), 0.0);

        // Specular: Cook-Torrance GGX.
        float D   = D_GGX(NdH, alpha2);
        float Vis = V_SmithGGXCorrelated(NdL, NdV, alpha2);
        float grazing = schlickGrazingFactor(VdH);
        vec3 F = F0 + (1.0 - F0) * grazing;
        vec3 spec = D * Vis * F;

        // §12.4.6: use the dielectric Fresnel term for diffuse reflection.
        vec3 diffuse = diffColor * (0.96 * (1.0 - grazing) / PI);
        reflected += (diffuse + spec) * lightColor * NdL;
    }

    // X3D 4.1 EnvironmentLight: diffuse from the irradiance coefficients;
    // specular from the specular cube along the reflection (blended toward the
    // irradiance as roughness rises) times the split-sum environment BRDF.
    vec3 R = reflect(-V, N);
    for (int e = 0; e < uNumEnv && e < kMaxEnvLights; ++e) {
        reflected += diffColor * uEnvAmbient[e];
        vec3 radiance = envIrradiance(e, R);
        if (envHasSpecular(e)) radiance = mix(envSpecular(e, R, true), radiance, roughness);
        // The dielectric's specular layer takes its share before the diffuse base.
        float diffuseShare = 1.0 - envBRDFApprox(vec3(0.04), roughness, NdV).x;
        reflected += (diffColor * diffuseShare * envIrradiance(e, N) + radiance * envBRDFApprox(F0, roughness, NdV)) *
                     uEnvColor[e];
    }

    // §17.2.2.6: occlusion scales the sum from lights before adding emission.
    vec3 color = linearToSRGB(emissive + reflected * ao);

    // §17: fog is the final step, applied to the output (display) colour.
    color = applyFog(hatch ? uHatchColor : color, vPosEye);

    FragColor = vec4(color, alpha);
}
