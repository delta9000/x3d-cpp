// The shading is the X3D lighting model (ISO/IEC 19775-1 §17.2.2) as the
// reference CPU rasterizer evaluates it (ADR-0027): Phong and unlit colours
// written without a transfer function and clamped at 1, the headlight as an
// extra directional light, scoped lights, LINEAR/EXPONENTIAL fog.
struct Light {
  dir : vec3f, kind : f32,            // kind 0 directional, 1 point, 2 spot
  pos : vec3f, radius : f32,
  color : vec3f, beam : f32,          // color = rgb * intensity
  ambient : vec3f, cutoff : f32,      // ambient = rgb * ambientIntensity
  atten : vec3f, shadowIntensity : f32,
  eyeToFalloff : mat3x3f,
  firstFace : u32, faceCount : u32,
};
// §42 texture projector (ADR-0061): a light whose colour is filtered by the texel it
// projects. Images share one atlas (region: atlas row, width, height, bound).
struct Projector {
  view : mat4x4f, proj : mat4x4f,
  region : vec4f,
  wrap : vec2u, mag : u32, parallel : u32,
  border : vec4f,
  near : f32, far : f32, shadowIntensity : f32, inverseScale : f32,
  at : vec4f,                                // eye-space location (perspective) or direction
  color : vec4f,                             // rgb * intensity
  ambient : vec4f,                           // rgb * ambientIntensity
  pad2 : vec4f,
};
struct Frame {
  view : mat4x4f, proj : mat4x4f,
  numLights : u32, headlight : u32, numProjectors : u32, splatDepth : u32,
  viewport : vec2f, origin : vec2f,          // viewport size and lower-left corner in pixels
  projectors : array<Projector, MAX_PROJECTORS>,
  eyeToWorld : mat3x3f,
  shadowClip : array<mat4x4f, MAX_SHADOW_FACES>,
};
struct Material {
  diffuse : vec4f,                    // rgb, a = 1 - transparency
  emissive : vec3f, ambientIntensity : f32,
  specular : vec3f, shininess : f32,
  metallic : f32, roughness : f32, normalScale : f32, occlusionStrength : f32,
};
struct Item {
  model : mat4x4f, normalModel : mat4x4f,
  material : Material, backMaterial : Material,
  shading : u32, hasColors : u32, lightStart : u32, hasNormals : u32,
  fogColor : vec3f, fogType : f32,    // the item's fog: its LocalFog, else the bound Fog
  fogRange : f32, clipCount : u32, alphaMode : u32, alphaCutoff : f32,
  hasTc3 : u32, projectorMask : u32, glyph : u32, glyphTextured : u32,
  clip : array<vec4f, 6>,             // world planes; visible where dot(plane, (p, 1)) >= 0
  ink : vec4f,                         // a glyph quad's colour (MaterialDesc::toRGBA)
  hatchColor : vec3f, hatchStyle : i32,
  filled : u32, hatched : u32, hasBack : u32, framebufferHeight : i32,
  pointAttenuation : vec3f, lineWidth : f32,
  pointScale : f32, pointMin : f32, pointMax : f32, pointSprite : u32,
  primitiveBlend : u32, envStart : u32, envCount : u32, indexed : u32,
};
@group(0) @binding(0) var<uniform> F : Frame;
@group(0) @binding(1) var projectorAtlas : texture_2d<f32>;
@group(0) @binding(2) var glyphAtlas : texture_2d<f32>;
struct EnvironmentLight {
  environmentToWorld : mat3x3f,
  direct : vec3f, diffuseWorld : u32,
  ambient : vec3f, specularWorld : u32,
  region : vec2u,                      // atlas row, first layer
  hasSpecular : u32, nearestMask : u32,
  faceSize : array<vec2u, 6>,          // CubeFace order, zero for an unresolved face
  sh : array<vec4f, 9>,
};
@group(0) @binding(3) var<storage, read> environment : array<EnvironmentLight>;
@group(0) @binding(4) var<storage, read> envIndices : array<u32>;
@group(0) @binding(5) var specularAtlas : texture_2d_array<f32>;
@group(0) @binding(6) var shadowDepth : texture_depth_2d_array;
@group(0) @binding(7) var<storage, read> lights : array<Light>;
@group(0) @binding(8) var<storage, read> lightIndices : array<u32>;
// The casters of the shadowed projectors, depth first. A box holds the elements
// up to skip between corners a and b; a triangle has skip 0.
struct ProjectorNode { a : vec3f, skip : u32, b : vec3f, c : vec3f };
@group(0) @binding(9) var<storage, read> projectorNodes : array<ProjectorNode>;
override environmentLighting : bool = false;
override shadowPass : bool = false;
// Text glyph coverage (SceneRender glyph path): the atlas bilinear and clamped to its edge.
fn glyphCoverage(uv : vec2f) -> f32 {
  let n = vec2i(textureDimensions(glyphAtlas));
  let p = clamp(uv, vec2f(0.5) / vec2f(n), vec2f(1.0) - vec2f(0.5) / vec2f(n)) * vec2f(n) - vec2f(0.5);
  let i0 = vec2i(floor(p)); let t = p - floor(p);
  let a = mix(textureLoad(glyphAtlas, clamp(i0, vec2i(0), n - 1), 0).w, textureLoad(glyphAtlas, clamp(i0 + vec2i(1, 0), vec2i(0), n - 1), 0).w, t.x);
  let b = mix(textureLoad(glyphAtlas, clamp(i0 + vec2i(0, 1), vec2i(0), n - 1), 0).w, textureLoad(glyphAtlas, clamp(i0 + vec2i(1, 1), vec2i(0), n - 1), 0).w, t.x);
  return mix(a, b, t.y);
}
@group(1) @binding(0) var<uniform> I : Item;
