#version 330 core
// unlit.vert — Unlit vertex shader for the topology!=Triangles OR
// !hasNormals shading path (lines, points, and any normal-less mesh). Positions
// are in the geometry's local frame; uModel is the per-path world transform.
// No normal attribute / no light uniforms are consulted — this program is the
// unlit path for lines, points, and meshes without normals. The per-vertex Color
// (aColor) is forwarded; the fragment shader picks vColor vs uBaseColor.
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal; // only the §18.4.8 generators read it.
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec3 aTexCoord; // (s, t, 1) times a weight (mesh_upload.cpp). X3D LOCAL (bottom-left = GL); no flip.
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

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProjection;
// (§11.4.1): the item's enabled ClipPlanes in eye space. The host
// enables GL_CLIP_DISTANCE0..n-1; a point with a*x + b*y + c*z + d < 0 is cut.
uniform int uNumClipPlanes;
uniform vec4 uClipPlane[6];
out float gl_ClipDistance[6];
// §12.4.8 PointProperties. Point size = (A + B·d + C·d²)·
// scale clamped to [min,max] with d the eye-space distance; defaults (scale 1,
// atten (1,0,0), min=max=1) reproduce the historic fixed size.
uniform bool uIsPoint;
uniform float uPointSizeScale;
uniform vec3  uPointAttenuation;
uniform float uPointSizeMin;
uniform float uPointSizeMax;

out vec4 vColor;
out vec2 vTexCoord;        // passed through un-flipped for the sampler.
out vec4 vVolumeCoords[3];  // §33 (texgen.glsl).
out vec4 vUvPairs[4];       // §18.4.3 UV sets 0..7, two per vector (texgen.glsl).
out vec4 vUvWeights[2];     // their weights, four per vector.
out float vFogDepth;
out vec3 vPosLocal;        // §18.4.8 generator inputs (texgen.glsl).
out vec3 vNormalLocal;
out vec3 vNormalEye;
out vec3 vPosEye;          // eye-space position (for the §17 fog distance).

void main() {
    vColor = aColor;
    vTexCoord = aTexCoord.xy / aTexCoord.z;
    vFogDepth = aFogDepth;
    vVolumeCoords = aVolumeCoords;
    vUvPairs[0] = vec4(aTexCoord.xy, aTexCoord1.xy);
    vUvPairs[1] = vec4(aTexCoord2.xy, aTexCoord3.xy);
    vUvPairs[2] = vec4(aTexCoord4.xy, aTexCoord5.xy);
    vUvPairs[3] = vec4(aTexCoord6.xy, aTexCoord7.xy);
    vUvWeights[0] = vec4(aTexCoord.z, aTexCoord1.z, aTexCoord2.z, aTexCoord3.z);
    vUvWeights[1] = vec4(aTexCoord4.z, aTexCoord5.z, aTexCoord6.z, aTexCoord7.z);
    vPosLocal = skinPosition(aPos);
    vNormalLocal = aNormal;
    vNormalEye = transpose(inverse(mat3(uView * uModel))) * aNormal;
    vec4 posEye = uView * uModel * vec4(vPosLocal, 1.0);
    vPosEye = posEye.xyz;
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
    for (int i = 0; i < 6; ++i)
        gl_ClipDistance[i] = i < uNumClipPlanes ? dot(uClipPlane[i], posEye) : 1.0;
}
