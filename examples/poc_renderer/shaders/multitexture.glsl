// multitexture.glsl — §18.4.3 MultiTexture stage combiner, shared by lit.frag,
// pbr.frag and unlit.frag (main.cpp expands the #include line).
//
// The host sets uNumStages > 0 only when the base-colour slot holds a
// MultiTexture (or a stage with non-default controls); otherwise the shader's
// single-texture multiply applies unchanged. Stage i samples unit 8+i (16+i-4
// from the fifth stage) through mapping kSlotMappings+i of texgen.glsl: its own UV set or
// generator. texgen.glsl must be included first. The mode names are the OpenGL / D3D
// fixed-function texture-environment operators: arg1 = the stage texture,
// arg2 = the previous result (seeded with the surface colour) or the colour the
// stage's source selects. Each stage output is clamped to [0,1]. This mirrors
// examples/cpu_raster/cpuraster/MaterialShader.hpp detail::combineBaseStages.

const int kMaxStages = POC_MAX_STAGES; // texgen.glsl; 8 unless the host lowers it.

uniform int       uNumStages;
uniform sampler2D uStageTex[kMaxStages];
uniform int       uStageHasTex[kMaxStages];  // 0 => sample white.
uniform ivec2     uStageMode[kMaxStages];    // (rgb, alpha) mode codes, below.
uniform int       uStageSource[kMaxStages];  // 0 previous, 1 DIFFUSE, 2 SPECULAR, 3 FACTOR.
uniform int       uStageFunction[kMaxStages]; // 0 none, 1 COMPLEMENT, 2 ALPHAREPLICATE.
uniform vec4      uStageFactor[kMaxStages];  // MultiTexture color.rgb + alpha.
// §34 environment textures: the draw's cube maps, each six layers (front,
// back, left, right, top, bottom), on units 12 and 23-25 (uCube0-3; only
// uCube0 when the context has too few units, main.cpp kCubeUnits). A stage
// with uStageIsCube = n > 0, and material slot k with uSlotCube[k] = n > 0,
// samples cube n - 1 along the direction its mapping gives (envDirection).
uniform int            uStageIsCube[kMaxStages];
uniform int            uSlotCube[5];
uniform sampler2DArray uCube0;
uniform sampler2DArray uCube1;
uniform sampler2DArray uCube2;
uniform sampler2DArray uCube3;
// §33 3D texture: a stage with uStageIsVolume set samples uStageVolume (unit
// 20) at its mapping's volumeCoord (s, t, r) after uStageVolumeMatrix
// (TextureTransform3D / TextureTransformMatrix3D). One 3D texture per material;
// eight-stage contexts only (main.cpp kVolumeUnit).
uniform int uStageIsVolume[kMaxStages];
#if POC_MAX_STAGES > 4
uniform sampler3D uStageVolume;
uniform mat4      uStageVolumeMatrix;
uniform ivec3     uStageVolumeClamp; // 1: boundary mode CLAMP holds s, t or r in [0, 1].
uniform bool      uVolumeBoxCoords; // without a set, the §33.2.4 default instead of (stage uv, 0).
#endif

vec4 sampleVolumeStage(int k, vec3 posEye, vec3 normalEye) {
#if POC_MAX_STAGES > 4
    int set = uVolumeBoxCoords ? 0 : volumeSet(k);
    vec3 str = set >= 0 ? volumeCoord(set, k) : vec3(mapUv(k, posEye, normalEye), 0.0);
    vec4 c = uStageVolumeMatrix * vec4(str, 1.0);
    str = c.xyz / (c.w != 0.0 ? c.w : 1.0);
    return texture(uStageVolume, mix(str, clamp(str, 0.0, 1.0), bvec3(uStageVolumeClamp)));
#else
    return vec4(1.0);
#endif
}

// The face a direction pierces and the in-face UV (cubeFaceCoord returns uv,
// layer), as cpu_raster cubeFaceUv (Texture.hpp): front -Z, back +Z, left -X, right +X, top +Y, bottom -Y, each
// image upright as seen from the cube's centre (Figure 34.1).
vec3 cubeFaceCoord(vec3 d) {
    vec3 a = abs(d);
    vec2 uv;
    float layer;
    if (a.z >= a.x && a.z >= a.y) {
        uv = d.z < 0.0 ? vec2(d.x, d.y) / a.z : vec2(-d.x, d.y) / a.z;
        layer = d.z < 0.0 ? 0.0 : 1.0;
    } else if (a.x >= a.y) {
        uv = d.x > 0.0 ? vec2(d.z, d.y) / a.x : vec2(-d.z, d.y) / a.x;
        layer = d.x > 0.0 ? 3.0 : 2.0;
    } else {
        uv = d.y > 0.0 ? vec2(d.x, d.z) / a.y : vec2(d.x, -d.z) / a.y;
        layer = d.y > 0.0 ? 4.0 : 5.0;
    }
    return vec3(uv * 0.5 + 0.5, layer);
}

vec4 sampleCubeFaces(vec3 d, int cube) {
    vec3 a = abs(d);
    if (a.x + a.y + a.z == 0.0) return vec4(1.0);
    vec3 c = cubeFaceCoord(d);
    return cube == 0 ? texture(uCube0, c)
         : cube == 1 ? texture(uCube1, c)
         : cube == 2 ? texture(uCube2, c)
                     : texture(uCube3, c);
}

// Material slot k's texel: its cube map along envDirection(k) when it holds
// one, else `sampled2D`, the 2D sample.
vec4 slotTexel(int k, vec4 sampled2D, vec3 posEye, vec3 normalEye) {
    return uSlotCube[k] > 0
               ? sampleCubeFaces(envDirection(k, posEye, normalEye), uSlotCube[k] - 1)
               : sampled2D;
}

// Mode codes (main.cpp multiTextureModeCode):
//  0 MODULATE  1 REPLACE/SELECTARG1  2 SELECTARG2  3 MODULATE2X  4 MODULATE4X
//  5 ADD  6 ADDSIGNED  7 ADDSIGNED2X  8 SUBTRACT  9 ADDSMOOTH
// 10 BLENDDIFFUSEALPHA  11 BLENDTEXTUREALPHA  12 BLENDFACTORALPHA
// 13 BLENDCURRENTALPHA  14 MODULATEALPHA_ADDCOLOR  15 MODULATEINVALPHA_ADDCOLOR
// 16 MODULATEINVCOLOR_ADDALPHA  17 DOTPRODUCT3  18 OFF
vec4 mtCombine(int mode, vec4 a1, vec4 a2, vec4 previous, float diffuseAlpha,
               float factorAlpha) {
    vec4 r;
    if (mode == 18)      r = previous;
    else if (mode == 1)  r = a1;
    else if (mode == 2)  r = a2;
    else if (mode == 3)  r = a1 * a2 * 2.0;
    else if (mode == 4)  r = a1 * a2 * 4.0;
    else if (mode == 5)  r = a1 + a2;
    else if (mode == 6)  r = a1 + a2 - vec4(0.5);
    else if (mode == 7)  r = (a1 + a2 - vec4(0.5)) * 2.0;
    else if (mode == 8)  r = a1 - a2;
    else if (mode == 9)  r = a1 + a2 - a1 * a2;
    else if (mode >= 10 && mode <= 13) {
        float t = mode == 10 ? diffuseAlpha : mode == 11 ? a1.a
                : mode == 12 ? factorAlpha : previous.a;
        r = a1 * t + a2 * (1.0 - t);
    }
    else if (mode == 14) r = vec4(a1.rgb + a2.rgb * a1.a, a1.a * a2.a);
    else if (mode == 15) r = vec4(a1.rgb + a2.rgb * (1.0 - a1.a), a1.a * a2.a);
    else if (mode == 16) r = vec4((vec3(1.0) - a1.rgb) * a2.rgb + vec3(a1.a), a1.a * a2.a);
    else if (mode == 17) r = vec4(dot(a1.rgb * 2.0 - 1.0, a2.rgb * 2.0 - 1.0));
    else                 r = a1 * a2; // MODULATE, the default.
    return clamp(r, 0.0, 1.0);
}

vec4 mtStage(int i, vec4 texel, vec4 acc, vec3 diffuse, vec3 specular,
             float alpha0, vec3 posEye, vec3 normalEye) {
    if (uStageIsCube[i] > 0)
        texel = sampleCubeFaces(envDirection(kSlotMappings + i, posEye, normalEye), uStageIsCube[i] - 1);
    else if (uStageIsVolume[i] != 0) texel = sampleVolumeStage(kSlotMappings + i, posEye, normalEye);
    else if (uStageHasTex[i] == 0) texel = vec4(1.0);
    int s = uStageSource[i];
    vec4 arg2 = s == 3 ? uStageFactor[i]
              : s == 2 ? vec4(specular, alpha0)
              : s == 1 ? vec4(diffuse, alpha0) : acc;
    float fa = uStageFactor[i].a;
    vec4 r = vec4(mtCombine(uStageMode[i].x, texel, arg2, acc, alpha0, fa).rgb,
                  mtCombine(uStageMode[i].y, texel, arg2, acc, alpha0, fa).a);
    // The function applies to what the colour and alpha modes gave together.
    if (uStageFunction[i] == 1) return vec4(1.0) - r;
    return uStageFunction[i] == 2 ? vec4(r.a) : r;
}

// Fold the stages into `initial` (the surface colour). Samplers are indexed
// with constants only, as GLSL 3.30 requires.
#define MT_STAGE(i) \
    if (uNumStages > i) \
        acc = mtStage(i, texture(uStageTex[i], mapUv(kSlotMappings + i, posEye, normalEye)), acc, \
                      diffuse, specular, a0, posEye, normalEye);
vec4 applyMultiTexture(vec4 initial, vec3 diffuse, vec3 specular, vec3 posEye,
                       vec3 normalEye) {
    vec4 acc = initial;
    float a0 = initial.a;
    MT_STAGE(0)
    MT_STAGE(1)
    MT_STAGE(2)
    MT_STAGE(3)
#if POC_MAX_STAGES > 4
    MT_STAGE(4)
    MT_STAGE(5)
    MT_STAGE(6)
    MT_STAGE(7)
#endif
    return acc;
}
#undef MT_STAGE
