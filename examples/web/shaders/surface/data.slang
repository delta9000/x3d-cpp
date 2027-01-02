implementing surface;
// Sizes shared with webgpu/layout.js. examples/web/tests/shaders.test.mjs compares them.
static const uint STRIDE = 22u;          // floats per vertex
static const uint WIDE_STRIDE = 35u;     // of a mesh with several sets of 3D coordinates, or with weights
static const uint TC3 = 19u;             // a vertex's first 3D coordinate
static const uint TC_WEIGHTS = 31u;      // the weights of its four sets in a wide vertex
static const int SLOTS = 10;            // texture slots per placement
static const int SHADOW_SIDE = 1024;    // texels per shadow map side
static const int MAX_SHADOW_FACES = 48;
static const int MAX_PROJECTORS = 4;

// The shading is the X3D lighting model (ISO/IEC 19775-1 §17.2.2) as the
// reference CPU rasterizer evaluates it (ADR-0027): Phong and unlit colours
// written without a transfer function and clamped at 1, the headlight as an
// extra directional light, scoped lights, LINEAR/EXPONENTIAL fog.
struct Light {
  float3 dir; float kind;  // kind 0 directional, 1 point, 2 spot
  float3 pos; float radius;
  float3 color; float beam;  // color = rgb * intensity
  float3 ambient; float cutoff;  // ambient = rgb * ambientIntensity
  float3 atten; float shadowIntensity;
  float3x3 eyeToFalloff;
  uint firstFace; uint faceCount;
};
// §42 texture projector (ADR-0061): a light whose colour is filtered by the texel it
// projects. Images share one atlas (region: atlas row, width, height, bound).
struct Projector {
  float4x4 view; float4x4 proj;
  float4 region;
  uint2 wrap; uint mag; uint parallel;
  float4 border;
  float near; float far; float shadowIntensity; float inverseScale;
  float4 at;  // eye-space location (perspective) or direction
  float4 color;  // rgb * intensity
  float4 ambient;  // rgb * ambientIntensity
  float4 pad2;
};
struct Frame {
  float4x4 view; float4x4 proj;
  uint numLights; uint headlight; uint numProjectors; uint splatDepth;
  float2 viewport; float2 origin;  // viewport size and lower-left corner in pixels
  Projector projectors[MAX_PROJECTORS];
  float3x3 eyeToWorld;
  float4x4 shadowClip[MAX_SHADOW_FACES];
};
struct Material {
  float4 diffuse;  // rgb, a = 1 - transparency
  float3 emissive; float ambientIntensity;
  float3 specular; float shininess;
  float metallic; float roughness; float normalScale; float occlusionStrength;
};
static const uint BOX_COORDS = 16u;
static const uint WEIGHTED_COORDS = 32u;
struct Item {
#ifdef TRANSFORM_TABLE
  uint slot;
#else
  float4x4 model; float4x4 normalModel;
#endif
  Material material; Material backMaterial;
  uint shading; uint hasColors; uint lightStart; uint hasNormals;
  float3 fogColor; float fogType;  // the item's fog: its LocalFog, else the bound Fog
  float fogRange; uint clipCount; uint alphaMode; float alphaCutoff;
  // coords3: bit k for an authored 3D set k, or BOX_COORDS for the defaults of clause 33.2.4.
  // WEIGHTED_COORDS: the coordinates are to be interpolated times their weights (clause 33.4.5).
  uint coords3; uint projectorMask; uint glyph; uint indexed;
  float4 clip[6];  // world planes; visible where dot(plane, (p, 1)) >= 0
  float3 hatchColor; int hatchStyle;
  uint filled; uint hatched; uint hasBack; int framebufferHeight;
  float3 pointAttenuation; float lineWidth;
  float pointScale; float pointMin; float pointMax; uint pointSprite;
  uint primitiveBlend; uint envStart; uint envCount;
  uint4 padding;  // to 512 bytes: a uniform's dynamic offset is a multiple of 256
};
[[vk::binding(0, 0)]] ConstantBuffer<Frame> F;
[[vk::binding(1, 0)]] Texture2D<float4> projectorAtlas;
[[vk::binding(2, 0)]] Texture2D<float4> glyphAtlas;
struct EnvironmentLight {
  float3x3 environmentToWorld;
  float3 direct; uint diffuseWorld;
  float3 ambient; uint specularWorld;
  uint2 region;  // atlas row, first layer
  uint hasSpecular; uint nearestMask;
  uint2 faceSize[6];  // CubeFace order, zero for an unresolved face
  float4 sh[9];
};
[[vk::binding(3, 0)]] StructuredBuffer<EnvironmentLight> environment;
[[vk::binding(4, 0)]] StructuredBuffer<uint> envIndices;
[[vk::binding(5, 0)]] Texture2DArray<float4> specularAtlas;
[[vk::binding(6, 0)]] DepthTexture2DArray shadowDepth;
[[vk::binding(7, 0)]] StructuredBuffer<Light> lights;
[[vk::binding(8, 0)]] StructuredBuffer<uint> lightIndices;
// The casters of the shadowed projectors, depth first. A box holds the elements
// up to skip between corners a and b; a triangle has skip 0.
struct ProjectorNode { float3 a; uint skip; float3 b; float3 c; };
[[vk::binding(9, 0)]] StructuredBuffer<ProjectorNode> projectorNodes;
[SpecializationConstant] const bool environmentLighting = false;
[SpecializationConstant] const bool shadowPass = false;
[SpecializationConstant] const bool msaa = false;     // capture into a multisampled target
[SpecializationConstant] const bool wideLine = false;
[SpecializationConstant] const bool wideVertex = false; // capture reads WIDE_STRIDE floats per vertex
// The CPU framebuffer rounds half steps up when storing opaque colour.
[SpecializationConstant] const bool byteTarget = true;
// A host that knows the material may drop work the item's fields would skip.
// classicSurface: Phong or unlit, at most one plain base-colour texture, no projectors.
// plainTextures: every texture is a 2D image at the mesh's coordinates, and no projectors.
// fullCoverage: filled, with no clip plane, glyph or alpha cutoff.
[SpecializationConstant] const bool classicSurface = false;
[SpecializationConstant] const bool plainTextures = false;
[SpecializationConstant] const bool fullCoverage = false;
#ifdef SMOOTH_TEXT
// The glyphs are drawn by fsText, which discards samples instead of whole pixels.
[SpecializationConstant] const bool smoothText = false;
#else
static const bool smoothText = false;
#endif
#ifdef CORNER_SQUARES
[SpecializationConstant] const float cornerSide = 1.0;
#endif
#ifdef FLOAT_TARGET
[SpecializationConstant] const bool premultiply = false;
#endif
// The ink of an atlas texel: its red in an atlas of one channel, else its alpha.
float ink(int2 at) {
  let texel = glyphAtlas.Load(int3(clamp(at, int2(0), size(glyphAtlas) - 1), 0));
  return min(texel.x, texel.w);
}
// Text glyph coverage (SceneRender glyph path): the atlas bilinear and clamped to its edge.
float glyphCoverage(float2 uv) {
  let n = size(glyphAtlas);
  let p = clamp(uv, float2(0.5) / float2(n), float2(1.0) - float2(0.5) / float2(n)) * float2(n) - float2(0.5);
  let i0 = int2(floor(p)); let t = p - floor(p);
  let a = lerp(ink(i0), ink(i0 + int2(1, 0)), t.x);
  let b = lerp(ink(i0 + int2(0, 1)), ink(i0 + int2(1, 1)), t.x);
  return lerp(a, b, t.y);
}
#ifdef INSTANCED
// Every entry point sets the placement before it reads an item.
[[vk::binding(0, 1)]] StructuredBuffer<Item> items;
static uint placement;
property Item I { [ForceInline] get { return items[placement]; } }
#else
[[vk::binding(0, 1)]] ConstantBuffer<Item> I;
#endif
#ifdef INSTANCE_SLOTS
[[vk::binding(2, 1)]] StructuredBuffer<uint> slots; // the placement of each instance
#endif
#ifdef TRANSFORM_TABLE
struct Transform { float4x4 model; float4x4 normalModel; };
[[vk::binding(1, 1)]] StructuredBuffer<Transform> transforms;
float4x4 itemModel() { return transforms[I.slot].model; }
float4x4 itemNormalModel() { return transforms[I.slot].normalModel; }
#else
float4x4 itemModel() { return I.model; }
float4x4 itemNormalModel() { return I.normalModel; }
#endif
