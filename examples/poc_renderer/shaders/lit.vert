#version 330 core
// lit.vert — Lit vertex shader. Positions + normals are in the
// geometry's local frame; the model matrix is the per-path world transform from
// the extractor (column-major Mat4 uploaded directly via m.m.data()). MVP order
// is projection * view * model.
//
// We light in CAMERA (eye) space so the NavigationInfo headlight — a
// directional light fixed to the camera — is a trivial constant direction in
// the fragment shader, and world-space LightDesc directions are pre-transformed
// to eye space on the CPU (uLightDirEye). The normal matrix is the inverse-
// transpose of (view*model)'s upper-left 3x3 so non-uniform scale does not skew
// the shading normal.
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec3 aTexCoord; // (s, t, 1) times a weight (mesh_upload.cpp). X3D bottom-left origin matches GL; no flip.
// §18.4.3 MultiTexture: UV sets 1..7 (set 0 is aTexCoord); stages pick by channel.
layout(location = 5) in vec3 aTexCoord1;
layout(location = 6) in vec3 aTexCoord2;
layout(location = 7) in vec3 aTexCoord3;
layout(location = 8) in vec3 aTexCoord4;
layout(location = 9) in vec3 aTexCoord5;
layout(location = 10) in vec3 aTexCoord6;
layout(location = 11) in vec3 aTexCoord7;
layout(location = 12) in float aFogDepth; // §24.4.3 FogCoordinate; -1 = none.
layout(location = 13) in vec4 aVolumeCoords[3]; // §33 3D texture coordinates, four packed (s, t, r).

layout(location = 4) in uvec2 aSkinRange;
uniform bool uSkinEnabled;
uniform samplerBuffer uInfluences;
uniform samplerBuffer uPalette;

vec3 skinPosition(vec3 bindPos) {
    if (!uSkinEnabled || aSkinRange.y == 0u) return bindPos;
    vec3 result = vec3(0.0);
    for (uint k = 0u; k < aSkinRange.y; ++k) {
        vec2 influence = texelFetch(uInfluences, int(aSkinRange.x + k)).rg;
        int base = int(influence.x) * 7;
        mat4 matrix = mat4(texelFetch(uPalette, base), texelFetch(uPalette, base + 1),
                           texelFetch(uPalette, base + 2), texelFetch(uPalette, base + 3));
        result += influence.y * (matrix * vec4(bindPos, 1.0)).xyz;
    }
    return result;
}

vec3 skinNormal(vec3 bindNormal) {
    if (!uSkinEnabled || aSkinRange.y == 0u) return bindNormal;
    vec3 result = vec3(0.0);
    for (uint k = 0u; k < aSkinRange.y; ++k) {
        vec2 influence = texelFetch(uInfluences, int(aSkinRange.x + k)).rg;
        int base = int(influence.x) * 7 + 4;
        mat3 normal = mat3(texelFetch(uPalette, base).xyz,
                           texelFetch(uPalette, base + 1).xyz,
                           texelFetch(uPalette, base + 2).xyz);
        result += influence.y * normal * bindNormal;
    }
    return length(result) > 0.0 ? normalize(result) : bindNormal;
}

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
// (§11.4.1): the item's enabled ClipPlanes in eye space. The host
// enables GL_CLIP_DISTANCE0..n-1; a point with a*x + b*y + c*z + d < 0 is cut.
uniform int uNumClipPlanes;
uniform vec4 uClipPlane[6];
out float gl_ClipDistance[6];
uniform mat3 uNormalMatrix; // inverse-transpose of (view*model) 3x3, eye space.
uniform bool uIsPoint;
uniform float uPointSizeScale;
uniform vec3 uPointAttenuation;
uniform float uPointSizeMin;
uniform float uPointSizeMax;
// §18.4.8 TextureCoordinateGenerator mode, TexCoordGenMode + 1 (0 = off,
// use the authored aTexCoord). lit.frag/pbr.frag recompute every mode per
// fragment (texgen.glsl); vTexCoord carries the per-vertex camera-space modes
// (1 SPHERE, 2 CAMERASPACENORMAL, 3 CAMERASPACEPOSITION, 4 REFLECTIONVECTOR,
// 7 COORD-eye) for a fragment shader without texgen.glsl, and authored UVs
// otherwise.
uniform int  uTexCoordGenMode;

out vec3 vNormalEye;        // shading normal in eye space (not yet normalized).
out vec3 vPosEye;           // vertex position in eye space (for Blinn-Phong view dir).
out vec4 vColor;            // per-vertex Color (only consulted when uHasColors).
out vec2 vTexCoord;         // Passed through without flipping.
out vec4 vVolumeCoords[3];  // §33 (texgen.glsl).
out vec4 vUvPairs[4];       // §18.4.3 UV sets 0..7, two per vector (texgen.glsl).
out vec4 vUvWeights[2];     // their weights, four per vector.
out float vFogDepth;
out vec3 vPosLocal;         // §18.4.8 local-coordinate generator inputs.
out vec3 vNormalLocal;

void main() {
    vPosLocal = skinPosition(aPos);
    vNormalLocal = skinNormal(aNormal);
    vec4 posEye = uView * uModel * vec4(vPosLocal, 1.0);
    float d = length(posEye.xyz);
    gl_Position = uProjection * posEye;
    if (uIsPoint) {
        float denominator = uPointAttenuation.x + uPointAttenuation.y * d +
                            uPointAttenuation.z * d * d;
        float size = denominator > 0.0 ? clamp(uPointSizeScale / denominator,
                     uPointSizeMin, uPointSizeMax) : uPointSizeMax;
        gl_PointSize = max(1.0, size);
        if (!(size > 0.0)) gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
    }
    vNormalEye = uNormalMatrix * vNormalLocal;
    vPosEye = posEye.xyz;
    vColor = aColor;
    vFogDepth = aFogDepth;
    vVolumeCoords = aVolumeCoords;
    vUvPairs[0] = vec4(aTexCoord.xy, aTexCoord1.xy);
    vUvPairs[1] = vec4(aTexCoord2.xy, aTexCoord3.xy);
    vUvPairs[2] = vec4(aTexCoord4.xy, aTexCoord5.xy);
    vUvPairs[3] = vec4(aTexCoord6.xy, aTexCoord7.xy);
    vUvWeights[0] = vec4(aTexCoord.z, aTexCoord1.z, aTexCoord2.z, aTexCoord3.z);
    vUvWeights[1] = vec4(aTexCoord4.z, aTexCoord5.z, aTexCoord6.z, aTexCoord7.z);
    vec3 Neye = normalize(vNormalEye);
    if (uTexCoordGenMode >= 1 && uTexCoordGenMode <= 4 || uTexCoordGenMode == 7) {
        if (uTexCoordGenMode == 1)       vTexCoord = Neye.xy * 0.5 + 0.5; // SPHERE
        else if (uTexCoordGenMode == 2)  vTexCoord = Neye.xy;             // CAMERASPACENORMAL
        else if (uTexCoordGenMode != 4)  vTexCoord = posEye.xy;           // CAMERASPACEPOSITION, COORD-EYE
        else {                                                            // REFLECTIONVECTOR
            // Table 18.6: E points from the position to the eye (the origin).
            vec3 E = normalize(-posEye.xyz);
            vec3 R = reflect(-E, Neye);       // = 2*dot(E,N)*N - E
            vTexCoord = R.xy;
        }
    } else {
        vTexCoord = aTexCoord.xy / aTexCoord.z;
    }
    for (int i = 0; i < 6; ++i)
        gl_ClipDistance[i] = i < uNumClipPlanes ? dot(uClipPlane[i], posEye) : 1.0;
}
