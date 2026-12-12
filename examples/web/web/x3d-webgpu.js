// x3d-webgpu.js — draws an X3DBrowser's render feed with WebGPU and WGSL.
// The shading is the X3D lighting model (ISO/IEC 19775-1 §17.2.2) as the
// reference CPU rasterizer evaluates it (ADR-0027): Phong and unlit colours
// written without a transfer function and clamped at 1, the headlight as an
// extra directional light, scoped lights, LINEAR/EXPONENTIAL fog.
import { C } from './x3d_c.js';

const SHADOW_SIDE = 512, MAX_SHADOW_FACES = 48; // ADR-0113
const LIGHT_BYTES = 144;
const MAX_PROJECTORS = 4;             // §42 texture projectors per frame
const PROJ_BYTES = 256;
const PROJ_OFF = 160;
const EYE_TO_WORLD_OFF = PROJ_OFF + MAX_PROJECTORS * PROJ_BYTES;
const SHADOW_OFF = EYE_TO_WORLD_OFF + 48;
const FRAME_BYTES = SHADOW_OFF + MAX_SHADOW_FACES * 64;
const ITEM_BYTES = 512;
const ENV_BYTES = 240;                // EnvironmentLight: frame, colours, specular region, nine SH coefficients
const SH_BYTES = 9 * 16;
const SH_BASIS = /* wgsl */`
fn shBasis(d : vec3f) -> array<f32, 9> {
  return array<f32, 9>(0.282095, 0.488603*d.y, 0.488603*d.z, 0.488603*d.x,
    1.092548*d.x*d.y, 1.092548*d.y*d.z, 0.315392*(3.0*d.z*d.z - 1.0),
    1.092548*d.x*d.z, 0.546274*(d.x*d.x - d.y*d.y));
}
`;

const SLOTS = 10;                     // texture slots per placement (see WGSL)
const TEX_BYTES = 352, TEXS_BYTES = SLOTS * TEX_BYTES + 16;
const SHARED = new WeakMap();         // device -> shader module, layouts, pipelines
const STRIDE = 22;                    // floats per vertex: pos 3, normal 3, colour 4, fog 1, uv 4 x 2, authored (s, t, r) 3

// Both surface and volume lighting measure the spot angle in the falloff
// frame. SwiftShader's acos loses precision in a narrow beam-to-cutoff ramp.
const SPOT_ANGLE = /* wgsl */`
fn spotAngle(axis : vec3f, fromLight : vec3f, d : f32) -> f32 {
  let n = length(axis);
  let unit = axis / select(1.0, n, n > 1e-12);
  let c = clamp(dot(unit, fromLight) / d, -1.0, 1.0);
  return atan2(sqrt((1.0 - c) * (1.0 + c)), c);
}
`;

export const WGSL = /* wgsl */`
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
  near : f32, far : f32, pad0 : f32, pad1 : f32,
  at : vec4f,                                // eye-space location (perspective) or direction
  color : vec4f,                             // rgb * intensity
  ambient : vec4f,                           // rgb * ambientIntensity
  pad2 : vec4f,
};
struct Frame {
  view : mat4x4f, proj : mat4x4f,
  numLights : u32, headlight : u32, numProjectors : u32, splatDepth : u32,
  viewport : vec2f, origin : vec2f,          // viewport size and lower-left corner in pixels
  projectors : array<Projector, ${MAX_PROJECTORS}>,
  eyeToWorld : mat3x3f,
  shadowClip : array<mat4x4f, ${MAX_SHADOW_FACES}>,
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
  ambient : vec3f, specularFlags : u32, // bit 0: world axes, bit 1: nearest filter
  cube : vec4u,                        // atlas row, first layer, width (zero: absent), height
  sh : array<vec4f, 9>,
};
@group(0) @binding(3) var<storage, read> environment : array<EnvironmentLight>;
@group(0) @binding(4) var<storage, read> envIndices : array<u32>;
@group(0) @binding(5) var specularAtlas : texture_2d_array<f32>;
@group(0) @binding(6) var shadowDepth : texture_depth_2d_array;
@group(0) @binding(7) var<storage, read> lights : array<Light>;
@group(0) @binding(8) var<storage, read> lightIndices : array<u32>;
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

// Textures (examples/cpu_raster Texture.hpp, sampled texel by texel so that
// wrap, border and filter rules are the reference's, not the GPU sampler's).
// Slots 0-3: base-colour stages (§18.4.3); 4 normal, 5 emissive, 6 specular,
// 7 occlusion, 8 ambient, 9 shininess.
struct Tex {
  size : vec2f, levels : u32, bound : u32,
  wrap : vec2u, mag : u32, minf : u32,       // x3d_boundary_mode, x3d_mag_filter, x3d_min_filter
  border : vec4f,
  channel : u32, aniso : f32, modeRGB : u32, modeA : u32,
  source : u32, func : u32, genMode : u32, kind : u32,   // kind 1: a §34 cube map
  factor : vec4f,
  gp0 : vec4f, gp1 : vec4f,                  // §18.4.8 generator parameters, defaults filled in
  gx0 : vec4f, gx1 : vec4f, gx2 : vec4f,     // generated_transform rows on (s, t, 1)
  m3d : mat4x4f,                             // texture3d_matrix on (s, t, r, 1)
  faces : array<vec4f, 6>,                   // cube faces in CubeFace order: atlas row, width, height, array layer + 1 (0: unbound)
  srgb : u32, pad0b : u32, pad1b : u32, pad2b : u32,   // srgb: decode colour texels (PhysicalMaterial)
};
struct Texs { t : array<Tex, ${SLOTS}>, stages : u32, pad0 : u32, pad1 : u32, pad2 : u32 };
@group(2) @binding(0) var<uniform> T : Texs;
${Array.from({ length: SLOTS }, (_, i) => `@group(2) @binding(${i + 1}) var t${i} : texture_2d_array<f32>;`).join('\n')}

fn load(slot : u32, p : vec2i, level : u32, layer : u32) -> vec4f {
  switch slot {
${Array.from({ length: SLOTS }, (_, i) => `    case ${i}u: { return textureLoad(t${i}, p, layer, level); }`).join('\n')}
    default: { return vec4f(1.0); }
  }
}
fn decode(c : vec4f) -> vec4f {                // Texture::srgbToLinear
  let lo = c.xyz / 12.92; let hi = pow((c.xyz + vec3f(0.055)) / 1.055, vec3f(2.4));
  return vec4f(select(hi, lo, c.xyz <= vec3f(0.04045)), c.w);
}
fn fetch(slot : u32, p : vec2i, level : u32, layer : u32) -> vec4f {
  // Texture::texel divides the byte by 255. Split 1/255 into high and low
  // parts to avoid a rounded reciprocal at MASK and captured shadow edges.
  let bytes = round(load(slot, p, level, layer) * 255.0);
  let c = bytes * (1.0 / 256.0) + bytes * (1.0 / 65280.0);
  return select(c, decode(c), T.t[slot].srgb != 0u);
}
fn levelSize(slot : u32, level : u32) -> vec2i {
  let s = vec2i(T.t[slot].size);
  return max(vec2i(1), vec2i(s.x >> level, s.y >> level));
}
// Integer wrap (Texture::wrapIndex); -1 marks a border read.
fn wrapIndex(x : i32, n : i32, m : u32) -> i32 {
  if (m == 1u) { return ((x % n) + n) % n; }
  if (m == 5u) { let p = 2 * n; let k = ((x % p) + p) % p; return select(p - 1 - k, k, k < n); }
  if (m == 3u) { return clamp(x, 0, n - 1); }
  if (x < 0 || x >= n) { return -1; }
  return x;
}
fn texel(slot : u32, level : u32, x : i32, y : i32) -> vec4f {
  let n = levelSize(slot, level); let w = T.t[slot].wrap;
  let ix = wrapIndex(x, n.x, w.x); let iy = wrapIndex(y, n.y, w.y);
  if (ix < 0 || iy < 0) { return T.t[slot].border; }
  return fetch(slot, vec2i(ix, iy), level, 0u);
}
// Coordinate into the mode's §18.4.9 Table 18.7 range (Texture::wrapf).
fn wrapf(c : f32, m : u32, n : i32) -> f32 {
  let half = 0.5 / f32(n);
  if (m == 1u) { return c - floor(c); }
  if (m == 5u) { let f = c - floor(c); let i = i32(floor(c)); return clamp(select(f, 1.0 - f, (i & 1) != 0), half, 1.0 - half); }
  if (m == 2u) { return clamp(c, 0.0, 1.0); }
  if (m == 3u) { return clamp(c, half, 1.0 - half); }
  if (m == 4u) { return clamp(c, -half, 1.0 + half); }
  return clamp(c, 0.0, 1.0);
}
fn nearestTexel(slot : u32, level : u32, fx : f32, fy : f32) -> vec4f {
  let n = levelSize(slot, level); let w = T.t[slot].wrap;
  var ix = i32(floor(fx + 0.5)); var iy = i32(floor(fy + 0.5));
  if (w.x == 2u && ix >= n.x) { ix = n.x - 1; }   // §18.2.3: CLAMP holds s = 1 on the last pixel
  if (w.y == 2u && iy >= n.y) { iy = n.y - 1; }
  return texel(slot, level, ix, iy);
}
fn bilinear(slot : u32, level : u32, fx : f32, fy : f32) -> vec4f {
  let x0 = i32(floor(fx)); let y0 = i32(floor(fy));
  let tx = fx - f32(x0); let ty = fy - f32(y0);
  let a = mix(texel(slot, level, x0, y0), texel(slot, level, x0 + 1, y0), tx);
  let b = mix(texel(slot, level, x0, y0 + 1), texel(slot, level, x0 + 1, y0 + 1), tx);
  return mix(a, b, ty);
}
fn at(slot : u32, level : u32, uv : vec2f, nearest : bool) -> vec4f {
  let n = levelSize(slot, level); let w = T.t[slot].wrap;
  let fx = wrapf(uv.x, w.x, n.x) * f32(n.x) - 0.5; let fy = wrapf(uv.y, w.y, n.y) * f32(n.y) - 0.5;
  if (nearest) { return nearestTexel(slot, level, fx, fy); }
  return bilinear(slot, level, fx, fy);
}
fn sampleMinified(slot : u32, uv : vec2f, lodIn : f32) -> vec4f {
  let f = T.t[slot].minf;
  let nearest = f == 5u || f == 6u || f == 7u || f == 8u;
  let mip = f == 3u || f == 4u || f == 6u || f == 7u;
  let linearMip = f == 3u || f == 6u;
  let extra = T.t[slot].levels - 1u;
  if (!mip || extra == 0u) { return at(slot, 0u, uv, nearest); }
  let lod = clamp(lodIn, 0.0, f32(extra));
  if (!linearMip) { return at(slot, u32(floor(lod + 0.5)), uv, nearest); }
  let low = u32(floor(lod));
  return mix(at(slot, low, uv, nearest), at(slot, min(low + 1u, extra), uv, nearest), lod - f32(low));
}
// Texture::sample(uv, dx, dy): magnification, or footprint-aware minification.
fn sampleTex(slot : u32, uv : vec2f, dx : vec2f, dy : vec2f) -> vec4f {
  if (T.t[slot].bound == 0u) { return vec4f(1.0); }
  let s = T.t[slot].size;
  let lx = sqrt(dx.x * dx.x * s.x * s.x + dx.y * dx.y * s.y * s.y);
  let ly = sqrt(dy.x * dy.x * s.x * s.x + dy.y * dy.y * s.y * s.y);
  let major = max(lx, ly); let minor = max(min(lx, ly), 1.0);
  if (major <= 1.0) { return at(slot, 0u, uv, T.t[slot].mag == 3u || T.t[slot].mag == 4u); }
  let taps = i32(ceil(min(major / minor, clamp(T.t[slot].aniso, 1.0, 16.0))));
  let lod = log2(max(major / f32(taps), 1.0));
  let axis = select(dy, dx, lx >= ly);
  var r = vec4f(0.0);
  for (var i = 0; i < taps; i++) { r += sampleMinified(slot, uv + axis * ((f32(i) + 0.5) / f32(taps) - 0.5), lod); }
  return r * (1.0 / f32(taps));
}
// §34 cube map: six faces stacked in one atlas, each clamped to its edge (Texture::sampleCube).
fn faceTexel(slot : u32, f : vec4f, x : i32, y : i32) -> vec4f {
  let w = i32(f.y); let h = i32(f.z);
  return fetch(slot, vec2i(clamp(x, 0, w - 1), clamp(y, 0, h - 1) + i32(f.x)), 0u, u32(f.w) - 1u);
}
fn cubeFaceUv(dir : vec3f) -> vec3f {
  let a = abs(dir);
  var face = 0u; var uv : vec2f;                 // Texture.hpp cubeFaceUv
  if (a.z >= a.x && a.z >= a.y) {
    let u = dir.x / a.z; let v = dir.y / a.z;
    if (dir.z < 0.0) { face = 0u; uv = vec2f(u, v); } else { face = 1u; uv = vec2f(-u, v); }
  } else if (a.x >= a.y) {
    let u = -dir.z / a.x; let v = dir.y / a.x;
    if (dir.x > 0.0) { face = 2u; uv = vec2f(-u, v); } else { face = 3u; uv = vec2f(u, v); }
  } else {
    let u = dir.x / a.y; let v = -dir.z / a.y;
    if (dir.y > 0.0) { face = 4u; uv = vec2f(u, -v); } else { face = 5u; uv = vec2f(u, v); }
  }
  return vec3f(uv * 0.5 + vec2f(0.5), f32(face));
}
fn sampleCube(slot : u32, dir : vec3f) -> vec4f {
  if (T.t[slot].bound == 0u || all(dir == vec3f(0.0))) { return vec4f(1.0); }
  let lookup = cubeFaceUv(dir);
  let uv = lookup.xy;
  let f = T.t[slot].faces[u32(lookup.z)];
  if (f.w == 0.0) { return vec4f(1.0); }
  let n = vec2f(f.y, f.z); let half = vec2f(0.5) / n;
  let p = clamp(uv, half, vec2f(1.0) - half) * n - vec2f(0.5);
  let mag = T.t[slot].mag;
  if (mag == 3u || mag == 4u) { return faceTexel(slot, f, i32(floor(p.x + 0.5)), i32(floor(p.y + 0.5))); }
  let x0 = i32(floor(p.x)); let y0 = i32(floor(p.y)); let t = p - floor(p);
  // Texture::lerp uses a + (b - a) * t. The order matters at half-byte steps.
  let lo = faceTexel(slot, f, x0, y0); let hi = faceTexel(slot, f, x0, y0 + 1);
  let a = lo + (faceTexel(slot, f, x0 + 1, y0) - lo) * t.x;
  let b = hi + (faceTexel(slot, f, x0 + 1, y0 + 1) - hi) * t.x;
  return a + (b - a) * t.y;
}
// §33 3D texture: slices stacked in one atlas (faces[0] = width, height, depth, bound;
// faces[1] = repeat s, t, r, nearest). Texture3D.hpp sampleVolume after texture3d_matrix.
fn volTexel(slot : u32, i : vec3i) -> vec4f {
  let d = vec3i(T.t[slot].faces[0].xyz); let r = T.t[slot].faces[1];
  var j = i;
  for (var a = 0; a < 3; a++) {
    if (r[a] != 0.0) { j[a] = ((i[a] % d[a]) + d[a]) % d[a]; } else { j[a] = clamp(i[a], 0, d[a] - 1); }
  }
  return load(slot, vec2i(j.x, j.y + j.z * d.y), 0u, 0u);
}
fn sample3D(slot : u32, strIn : vec3f) -> vec4f {
  if (T.t[slot].bound == 0u) { return vec4f(1.0); }
  let m = T.t[slot].m3d * vec4f(strIn, 1.0);
  let st = m.xyz / select(1.0, m.w, m.w != 0.0);
  let d = T.t[slot].faces[0].xyz; let r = T.t[slot].faces[1];
  var c : vec3f;
  for (var a = 0; a < 3; a++) {
    let x = st[a];
    if (x != x || abs(x) > 3.4e38) { c[a] = 0.0; } else if (r[a] != 0.0) { c[a] = x - floor(x); } else { c[a] = clamp(x, -1.0, 2.0); }
  }
  if (r.w != 0.0) { let o = volTexel(slot, vec3i(floor(c * d))); return select(o, decode(o), T.t[slot].srgb != 0u); }
  let u = c * d - vec3f(0.5); let i0 = vec3i(floor(u)); let f = u - floor(u);
  var out = vec4f(0.0);
  for (var k = 0; k < 8; k++) {
    let b = vec3i(k & 1, (k >> 1) & 1, (k >> 2) & 1);
    let w = select(1.0 - f.x, f.x, b.x == 1) * select(1.0 - f.y, f.y, b.y == 1) * select(1.0 - f.z, f.z, b.z == 1);
    out += volTexel(slot, i0 + b) * w;
  }
  return select(out, decode(out), T.t[slot].srgb != 0u);
}
// Deterministic gradient noise (MaterialShader perlinNoise; Table 18.6 names no seed).
fn perlinGrad(a : i32, b : i32, c : i32, dx : f32, dy : f32, dz : f32, seed : u32) -> f32 {
  var h = ((u32(a) & 255u) * 374761393u) ^ ((u32(b) & 255u) * 668265263u) ^ ((u32(c) & 255u) * 2246822519u) ^ seed;
  h = (h ^ (h >> 13u)) * 1274126177u;
  h = (h ^ (h >> 16u)) & 15u;
  let u = select(dy, dx, h < 8u);
  let v = select(select(dz, dx, h == 12u || h == 14u), dy, h < 4u);
  return select(u, -u, (h & 1u) != 0u) + select(v, -v, (h & 2u) != 0u);
}
fn perlinNoise(p : vec3f, seed : u32) -> f32 {
  let i = vec3i(floor(p % vec3f(256.0)));
  let q = p - floor(p);
  let fd = q * q * q * (q * (q * 6.0 - vec3f(15.0)) + vec3f(10.0));
  var a : array<f32, 2>;
  for (var k = 0; k < 2; k++) {
    var b : array<f32, 2>;
    for (var j = 0; j < 2; j++) {
      b[j] = mix(perlinGrad(i.x, i.y + j, i.z + k, q.x, q.y - f32(j), q.z - f32(k), seed),
                 perlinGrad(i.x + 1, i.y + j, i.z + k, q.x - 1.0, q.y - f32(j), q.z - f32(k), seed), fd.x);
    }
    a[k] = mix(b[0], b[1], fd.y);
  }
  return mix(a[0], a[1], fd.z);
}
// §18.4.8 Table 18.6 (MaterialShader texCoordGenVec).
fn genVec(mode : u32, slot : u32, pe : vec3f, ne : vec3f, pl : vec3f, nlIn : vec3f, front : bool) -> vec3f {
  let n = select(-normalize(ne), normalize(ne), front);
  let nl = select(-normalize(nlIn), normalize(nlIn), front);
  let g0 = T.t[slot].gp0; let g1 = T.t[slot].gp1;
  switch mode {
    case 5u: { return nl * 0.5 + vec3f(0.5); }
    case 6u: { return pl; }
    case 8u, 9u: {
      let p = select(pe, pl, mode == 8u) * g0.xyz + vec3f(g0.w, g1.x, g1.y);
      return vec3f(perlinNoise(p, 0u), perlinNoise(p, 1013u), perlinNoise(p, 2026u));
    }
    case 10u, 11u: {
      let local = mode == 11u;
      let incident = normalize(select(pe, pl - g0.yzw, local));
      let nn = -select(n, nl, local);
      let eta = g0.x; let d = dot(nn, incident);
      let k = 1.0 - eta * eta * (1.0 - d * d);
      if (k < 0.0) { return vec3f(0.0); }
      return incident * eta - nn * (eta * d + sqrt(k));
    }
    case 2u: { return n; }
    case 3u, 7u: { return pe; }
    case 4u: {
      // glsl::normalize divides by length. A reciprocal multiply can move a
      // filtered reflection across an 8-bit rounding boundary.
      return reflect(pe / max(length(pe), 1e-12), ne / max(length(ne), 1e-12));
    }
    default: { return n * 0.5 + vec3f(0.5); }
  }
}
fn transformUv(slot : u32, uv : vec2f) -> vec2f {
  let s = vec3f(uv, 1.0);
  let w = dot(T.t[slot].gx2.xyz, s);
  return vec2f(dot(T.t[slot].gx0.xyz, s), dot(T.t[slot].gx1.xyz, s)) / select(1.0, w, w != 0.0);
}
fn genUv(slot : u32, pe : vec3f, ne : vec3f, pl : vec3f, nl : vec3f, front : bool) -> vec2f {
  return transformUv(slot, genVec(T.t[slot].genMode, slot, pe, ne, pl, nl, front).xy);
}
fn eyeSpaceGen(mode : u32) -> bool { return mode == 2u || mode == 3u || mode == 4u || mode == 7u || mode == 9u || mode == 10u; }

fn projTexel(P : Projector, x : i32, y : i32) -> vec4f {
  let n = vec2i(P.region.yz);
  let ix = wrapIndex(x, n.x, P.wrap.x); let iy = wrapIndex(y, n.y, P.wrap.y);
  if (ix < 0 || iy < 0) { return P.border; }
  return textureLoad(projectorAtlas, vec2i(ix, iy + i32(P.region.x)), 0);
}
// The projected rgb x alpha at a world point (white when unresolved); false outside the volume.
fn projected(P : Projector, world : vec3f, rgb : ptr<function, vec3f>) -> bool {
  let e = P.view * vec4f(world, 1.0);
  let d = -e.z;
  if (select(d <= 0.0, d < 0.0, P.parallel != 0u)) { return false; }
  if (P.near > 0.0 && d < P.near) { return false; }
  if (P.far > 0.0 && d > P.far) { return false; }
  let c = P.proj * e;
  if (c.w <= 0.0 || c.x < -c.w || c.x > c.w || c.y < -c.w || c.y > c.w) { return false; }
  if (P.region.w == 0.0) { *rgb = vec3f(1.0); return true; }
  let st = c.xy / c.w * 0.5 + vec2f(0.5);
  let n = vec2i(P.region.yz);
  let fx = wrapf(st.x, P.wrap.x, n.x) * f32(n.x) - 0.5; let fy = wrapf(st.y, P.wrap.y, n.y) * f32(n.y) - 0.5;
  var t : vec4f;
  if (P.mag == 3u || P.mag == 4u) {
    var ix = i32(floor(fx + 0.5)); var iy = i32(floor(fy + 0.5));
    if (P.wrap.x == 2u && ix >= n.x) { ix = n.x - 1; }
    if (P.wrap.y == 2u && iy >= n.y) { iy = n.y - 1; }
    t = projTexel(P, ix, iy);
  } else {
    let x0 = i32(floor(fx)); let y0 = i32(floor(fy)); let tx = fx - f32(x0); let ty = fy - f32(y0);
    t = mix(mix(projTexel(P, x0, y0), projTexel(P, x0 + 1, y0), tx), mix(projTexel(P, x0, y0 + 1), projTexel(P, x0 + 1, y0 + 1), tx), ty);
  }
  *rgb = t.xyz * t.w;
  return true;
}

// §18.4.3 MultiTexture stage operator (MaterialShader multiCombine).
fn combine(mode : u32, func : u32, a1 : vec4f, a2 : vec4f, diffuseAlpha : f32, factorAlpha : f32) -> vec4f {
  var r : vec4f;
  switch mode {
    case 1u: { r = a2; }
    case 2u: { r = a1; }
    case 3u: { r = a2; }
    case 4u: { r = a1 * a2 * 2.0; }
    case 5u: { r = a1 * a2 * 4.0; }
    case 6u: { r = a1 + a2; }
    case 7u: { r = a1 + a2 - vec4f(0.5); }
    case 8u: { r = (a1 + a2 - vec4f(0.5)) * 2.0; }
    case 9u: { r = a1 - a2; }
    case 10u: { r = a1 + a2 - a1 * a2; }
    case 11u, 12u, 13u, 14u: {
      var al = a2.w;
      if (mode == 11u) { al = diffuseAlpha; } else if (mode == 12u) { al = a1.w; } else if (mode == 13u) { al = factorAlpha; }
      r = a1 * al + a2 * (1.0 - al);
    }
    case 15u: { r = vec4f(a1.xyz + a2.xyz * a1.w, a1.w * a2.w); }
    case 16u: { r = vec4f(a1.xyz + a2.xyz * (1.0 - a1.w), a1.w * a2.w); }
    case 17u: { r = vec4f((vec3f(1.0) - a1.xyz) * a2.xyz + vec3f(a1.w), a1.w * a2.w); }
    case 18u: { r = vec4f(dot(a1.xyz * 2.0 - vec3f(1.0), a2.xyz * 2.0 - vec3f(1.0))); }
    default: { r = a1 * a2; }
  }
  if (func == 1u) { r = vec4f(1.0) - r; } else if (func == 2u) { r = vec4f(r.w); }
  return clamp(r, vec4f(0.0), vec4f(1.0));
}

struct VOut {
  @builtin(position) clip : vec4f,
  @location(0) posEye : vec3f,
  @location(1) normalEye : vec3f,
  @location(2) color : vec4f,
  @location(3) posWorld : vec3f,
  @location(4) fogDepth : f32,
  @location(5) uv01 : vec4f,          // texture coordinate sets 0 and 1
  @location(6) uv23 : vec4f,          // sets 2 and 3
  @location(7) posLocal : vec3f,
  @location(8) normalLocal : vec3f,
  @location(9) tc3 : vec3f,           // authored TextureCoordinate3D/4D
};

fn eyeNormal(n : vec3f) -> vec3f {
  let world = (I.normalModel * vec4f(n, 0.0)).xyz;
  if (environmentLighting || shadowPass) { return transpose(F.eyeToWorld) * world; }
  return (F.view * vec4f(world, 0.0)).xyz;
}
// Fully covered opaque casters need only position and fixed-function depth.
@vertex fn vsDepth(@location(0) p : vec3f) -> @builtin(position) vec4f {
  return (F.proj * (F.view * I.model)) * vec4f(p, 1.0);
}
@vertex fn vs(@location(0) p : vec3f, @location(1) n : vec3f, @location(2) c : vec4f,
              @location(3) fd : f32, @location(4) uv01 : vec4f, @location(5) uv23 : vec4f,
              @location(6) tc3 : vec3f) -> VOut {
  return triangleVertex(p, n, c, fd, uv01, uv23, tc3);
}
fn triangleVertex(p : vec3f, n : vec3f, c : vec4f, fd : f32, uv01 : vec4f, uv23 : vec4f, tc3 : vec3f) -> VOut {
  var o : VOut;
  o.uv01 = uv01; o.uv23 = uv23; o.posLocal = p; o.normalLocal = n; o.tc3 = tc3;
  let world = I.model * vec4f(p, 1.0);
  o.posWorld = world.xyz;
  o.fogDepth = fd;
  if (shadowPass || F.splatDepth != 0u) {
    let mv = F.view * I.model;
    o.clip = (F.proj * mv) * vec4f(p, 1.0);
    o.posEye = (mv * vec4f(p, 1.0)).xyz;
  } else {
    let eye = F.view * world;
    o.clip = F.proj * eye;
    o.posEye = eye.xyz;
  }
  o.normalEye = eyeNormal(n);
  o.color = c;
  return o;
}

${SPOT_ANGLE}
// §17.2.2.3 attenuation and §17.4.3 spot factor; false when the light misses.
fn resolveLight(L : Light, posEye : vec3f, Lout : ptr<function, vec3f>, att : ptr<function, f32>) -> bool {
  if (L.kind == 0.0) {
    *Lout = select(vec3f(0.0), normalize(-L.dir), length(L.dir) > 1e-12);
    *att = 1.0;
    return true;
  }
  let toLight = L.pos - posEye;
  let dist = length(toLight);
  *Lout = select(vec3f(0.0, 0.0, 1.0), toLight * (1.0 / dist), dist > 1e-6);
  let fromLight = L.eyeToFalloff * -toLight;
  let d = length(fromLight);
  if (d > L.radius) { return false; }
  *att = 1.0 / max(L.atten.x + L.atten.y * d + L.atten.z * d * d, 1.0);
  if (L.kind == 2.0 && d > 0.0) {
    let ang = spotAngle(L.eyeToFalloff * L.dir, fromLight, d);
    if (ang >= L.cutoff) { return false; }
    if (ang > L.beam && L.cutoff > L.beam) { *att *= (L.cutoff - ang) / (L.cutoff - L.beam); }
  }
  return true;
}

// First face in the closed clip volume wins, including at cube seams.
fn visibility(first : u32, count : u32, intensity : f32, posEye : vec3f) -> f32 {
  for (var i = first; i < first + count; i++) {
    let c = F.shadowClip[i] * vec4f(posEye, 1.0);
    if (!(c.w > 0.0 && all(abs(c.xy) <= c.ww) && c.z >= 0.0 && c.z <= c.w)) { continue; }
    let uv = vec2f(0.5) + vec2f(0.5, -0.5) * (c.xy / c.w);
    let texel = clamp(vec2i(floor(uv * ${SHADOW_SIDE}.0)), vec2i(0), vec2i(${SHADOW_SIDE - 1}));
    if (c.z / c.w - 0x1p-20 > textureLoad(shadowDepth, texel, i, 0)) { return 1.0 - intensity; }
    break;
  }
  return 1.0;
}

struct Surface {
  N : vec3f, V : vec3f, base : vec3f, ambient : vec3f, specCol : vec3f, expo : f32,
  physical : bool, NdV : f32, F0 : vec3f, diffColor : vec3f, alpha2 : f32,
};
const PI = 3.14159265358979323846;
// One light's contribution: direct = its colour x intensity x attenuation, amb = colour x ambientIntensity x attenuation.
fn lightTerm(S : Surface, L : vec3f, direct : vec3f, amb : vec3f) -> vec3f {
  if (S.physical) {
    var r = S.diffColor * amb;
    let NdL = max(dot(S.N, L), 0.0);
    if (NdL <= 0.0 || S.NdV <= 0.0) { return r; }
    // Match glsl::normalize's division. A rounded inverse length can
    // move a GGX highlight across an 8-bit colour boundary.
    let h = L + S.V;
    let len = length(h);
    let H = select(vec3f(0.0), h / len, len > 1e-12);
    let NdH = max(dot(S.N, H), 0.0); let VdH = max(dot(S.V, H), 0.0);
    let den = NdH * NdH * (S.alpha2 - 1.0) + 1.0;
    let D = S.alpha2 / (PI * den * den);
    let GV = NdL * sqrt(S.NdV * S.NdV * (1.0 - S.alpha2) + S.alpha2);
    let GL = S.NdV * sqrt(NdL * NdL * (1.0 - S.alpha2) + S.alpha2);
    let Vis = 0.5 / max(GV + GL, 1e-5);
    let f = 1.0 - VdH; let grazing = f * f * f * f * f;
    let F = S.F0 + (vec3f(1.0) - S.F0) * grazing;
    let diffuse = S.diffColor * (0.96 * (1.0 - grazing) / PI);
    return r + (diffuse + D * Vis * F) * direct * NdL;
  }
  var r = S.ambient * amb + S.base * direct * max(dot(S.N, L), 0.0);
  let H = L + S.V;
  let hl = length(H);
  let ndh = select(0.0, max(dot(S.N, H) / hl, 0.0), hl > 1e-6);
  return r + S.specCol * direct * select(1.0, pow(ndh, S.expo), S.expo > 0.0);
}
fn linearToSRGB(c : vec3f) -> vec3f {
  let hi = 1.055 * pow(clamp(c, vec3f(0.0), vec3f(1.0)), vec3f(1.0 / 2.4)) - vec3f(0.055);
  return select(hi, c * 12.92, c < vec3f(0.0031308));
}

${SH_BASIS}
fn irradiance(i : u32, direction : vec3f) -> vec3f {
  let basis = shBasis(normalize(direction));
  var e = vec3f(0.0);
  for (var k = 0u; k < 9u; k++) { e += environment[i].sh[k].xyz * basis[k]; }
  return max(e, vec3f(0.0));
}
fn envTexel(p : vec2i, layer : i32, physical : bool) -> vec3f {
  let c = textureLoad(specularAtlas, p, layer, 0);
  return select(c.xyz, decode(c).xyz, physical);
}
fn envSpecular(region : vec4u, direction : vec3f, nearest : bool, physical : bool) -> vec3f {
  if (all(direction == vec3f(0.0))) { return vec3f(1.0); }
  let lookup = cubeFaceUv(direction);
  let size = vec2i(region.zw);
  let p = clamp(lookup.xy * vec2f(size) - 0.5, vec2f(0.0), vec2f(size - 1));
  let offset = vec2i(0, i32(region.x));
  let layer = i32(region.y) + i32(lookup.z);
  if (nearest) { return envTexel(vec2i(floor(p + 0.5)) + offset, layer, physical); }
  let lo = vec2i(floor(p)) + offset;
  let hi = min(vec2i(floor(p)) + 1, size - 1) + offset;
  let t = fract(p);
  return mix(mix(envTexel(lo, layer, physical), envTexel(vec2i(hi.x, lo.y), layer, physical), t.x),
             mix(envTexel(vec2i(lo.x, hi.y), layer, physical), envTexel(hi, layer, physical), t.x), t.y);
}
fn envBRDF(F0 : vec3f, roughness : f32, NdV : f32) -> vec3f {
  let r = vec4f(-1.0, -0.0275, -0.572, 0.022) * roughness + vec4f(1.0, 0.0425, 1.04, -0.04);
  let a = min(r.x*r.x, exp2(-9.28*NdV)) * r.x + r.y;
  return F0 * (-1.04*a + r.z) + (1.04*a + r.w);
}
fn environmentTerm(i : u32, S : Surface, roughness : f32, N : vec3f, R : vec3f) -> vec3f {
  let rotation = transpose(environment[i].environmentToWorld);
  let localR = rotation * R;
  let worldSH = environment[i].diffuseWorld != 0u;
  let diffuse = irradiance(i, select(rotation * N, N, worldSH));
  let region = environment[i].cube;
  var specular = vec3f(0.0);
  if (region.z != 0u) {
    let flags = environment[i].specularFlags;
    specular = envSpecular(region, select(localR, R, (flags & 1u) != 0u), (flags & 2u) != 0u, S.physical);
  }
  let direct = environment[i].direct;
  let ambient = environment[i].ambient;
  if (S.physical) {
    var radiance = irradiance(i, select(localR, R, worldSH));
    if (region.z != 0u) { radiance = mix(specular, radiance, roughness); }
    return S.diffColor * ambient + (S.diffColor * diffuse + radiance * envBRDF(S.F0, roughness, S.NdV)) * direct;
  }
  return S.ambient * ambient + S.base * linearToSRGB(diffuse) * direct + S.specCol * specular * direct;
}

// Rasterizer::stamp: a square of whole pixels centred on each rounded DDA step or point.
override wideLine : bool = false;
@group(3) @binding(0) var<storage, read> verts : array<f32>;
@group(3) @binding(1) var<storage, read> indices : array<u32>;
// §12.4.4 linetype: (linetype, run unit, then each segment's pattern offset in pixels), as Rasterizer drawLines
// carries the pattern along a chain of segments; linetype 1 draws solid.
@group(3) @binding(2) var<storage, read> dash : array<f32>;
// Rasterizer linetypeOn: Table 12.3 runs in units of the line width.
fn linetypeOn(lt : u32, along : f32, unit : f32) -> bool {
  var runs = array<f32, 6>(0.0, 0.0, 0.0, 0.0, 0.0, 0.0); var n = 0;
  switch lt {
    case 2u: { runs = array<f32, 6>(8.0, 4.0, 0.0, 0.0, 0.0, 0.0); n = 2; }
    case 3u: { runs = array<f32, 6>(2.0, 3.0, 0.0, 0.0, 0.0, 0.0); n = 2; }
    case 4u: { runs = array<f32, 6>(8.0, 3.0, 2.0, 3.0, 0.0, 0.0); n = 4; }
    case 5u: { runs = array<f32, 6>(8.0, 3.0, 2.0, 3.0, 2.0, 3.0); n = 6; }
    default: { return true; }
  }
  var period = 0.0;
  for (var i = 0; i < n; i++) { period += runs[i] * unit; }
  var at = max(0.0, along) - floor(max(0.0, along) / period) * period;
  for (var i = 0; i < n; i++) {
    if (at < runs[i] * unit) { return i % 2 == 0; }
    at -= runs[i] * unit;
  }
  return true;
}
struct Prim { clip : vec4f, posEye : vec3f, normalEye : vec3f, color : vec4f, fog : f32, world : vec3f };
fn primVertex(i : u32) -> Prim {
  let o = i * ${STRIDE}u;
  let p = vec3f(verts[o], verts[o + 1u], verts[o + 2u]);
  let n = vec3f(verts[o + 3u], verts[o + 4u], verts[o + 5u]);
  var r : Prim;
  let world = I.model * vec4f(p, 1.0);
  let eye = F.view * world;
  r.world = world.xyz; r.posEye = eye.xyz; r.clip = F.proj * eye;
  r.normalEye = eyeNormal(n);
  r.color = vec4f(verts[o + 6u], verts[o + 7u], verts[o + 8u], verts[o + 9u]);
  r.fog = verts[o + 10u];
  return r;
}
fn lround(x : f32) -> f32 { return select(-floor(-x + 0.5), floor(x + 0.5), x >= 0.0); }
fn screen(c : vec4f) -> vec3f { let n = c.xyz / c.w; return vec3f((n.xy * 0.5 + vec2f(0.5)) * F.viewport, n.z); }
fn primOut(px : vec2f, z : f32, a : Prim, b : Prim, t : f32) -> VOut {
  var o : VOut;
  o.clip = vec4f(px / F.viewport * 2.0 - vec2f(1.0), z, 1.0);
  o.posEye = mix(a.posEye, b.posEye, t); o.normalEye = mix(a.normalEye, b.normalEye, t);
  o.color = mix(a.color, b.color, t); o.fogDepth = mix(a.fog, b.fog, t); o.posWorld = mix(a.world, b.world, t);
  o.normalLocal = vec3f(0.0, 0.0, 1.0);
  return o;
}
fn culled() -> VOut { var o : VOut; o.clip = vec4f(2.0, 2.0, 2.0, 1.0); return o; }
fn lerpPrim(a : Prim, b : Prim, t : f32) -> Prim {
  var r : Prim;
  r.clip = mix(a.clip, b.clip, t); r.posEye = mix(a.posEye, b.posEye, t); r.normalEye = mix(a.normalEye, b.normalEye, t);
  r.color = mix(a.color, b.color, t); r.fog = mix(a.fog, b.fog, t); r.world = mix(a.world, b.world, t);
  return r;
}
fn stampSide(size : f32) -> f32 {
  return floor(clamp(size, 1.0, 2.0 * max(F.viewport.x, F.viewport.y) + 1.0) + 0.5);
}
fn corner(i : u32) -> vec2f { return vec2f(f32(i & 1u), f32(i >> 1u)); }

@vertex fn vsLine(@builtin(vertex_index) vertex : u32, @builtin(instance_index) seg : u32) -> VOut {
  let a = primVertex(indices[2u * seg]); let b = primVertex(indices[2u * seg + 1u]);
  var enter = 0.0; var leave = 1.0;
  for (var k = 0; k < 6; k++) {                 // x, y against w; z against [0, w]
    var da : f32; var db : f32;
    let axis = k / 2; let sg = select(-1.0, 1.0, (k & 1) == 1);
    if (axis < 2) { da = a.clip.w + sg * a.clip[axis]; db = b.clip.w + sg * b.clip[axis]; }
    else if (sg < 0.0) { da = a.clip.z; db = b.clip.z; }
    else { da = a.clip.w - a.clip.z; db = b.clip.w - b.clip.z; }
    if (da < 0.0 && db < 0.0) { leave = -1.0; }
    else if (da < 0.0) { enter = max(enter, da / (da - db)); }
    else if (db < 0.0) { leave = min(leave, da / (da - db)); }
  }
  if (enter > leave) { return culled(); }
  let fa = lerpPrim(a, b, enter); let fb = lerpPrim(a, b, leave);
  if (!(fa.clip.w > 0.0 && fb.clip.w > 0.0)) { return culled(); }
  let sa = screen(fa.clip); let sb = screen(fb.clip);
  let steps = max(1u, u32(ceil(max(abs(sb.x - sa.x), abs(sb.y - sa.y)))));
  let step = select(vertex, vertex / 6u, wideLine);
  if (step > steps) { return culled(); }
  let t = f32(step) / f32(steps);
  let lt = u32(dash[0]);
  if (lt > 1u && !linetypeOn(lt, dash[2u + seg] + t * length(sb.xy - sa.xy), dash[1])) { return culled(); }
  let pz = sa.z + (sb.z - sa.z) * t;
  if (pz < 0.0 || pz > 1.0) { return culled(); }
  let centre = vec2f(lround(sa.x + (sb.x - sa.x) * t), lround(sa.y + (sb.y - sa.y) * t));
  var px = centre + 0.5;
  if (wideLine) {
    let side = stampSide(I.lineWidth);
    let corners = array<u32, 6>(0, 1, 2, 2, 1, 3);
    px = centre - floor(side * 0.5) + corner(corners[vertex % 6u]) * side;
  }
  return primOut(px, pz, fa, fb, t);
}
@vertex fn vsPoint(@builtin(vertex_index) vertex : u32, @builtin(instance_index) i : u32) -> VOut {
  let a = primVertex(indices[i]);
  let c = a.clip;
  if (!(c.w > 0.0) || abs(c.x) > c.w || abs(c.y) > c.w) { return culled(); }
  let s = screen(c);
  if (s.z < 0.0 || s.z > 1.0) { return culled(); }
  let d = length(a.posEye);
  let att = I.pointAttenuation;
  let denom = att.x + att.y * d + att.z * d * d;
  var size = I.pointMax;
  if (denom > 0.0) {
    let scaled = I.pointScale / denom;
    size = select(min(scaled, I.pointMax), I.pointMin, scaled < I.pointMin);
  }
  if (!(size > 0.0)) { return culled(); }
  let side = stampSide(size);
  let lower = vec2f(lround(s.x), lround(s.y)) - floor(side * 0.5);
  var o = primOut(lower + corner(vertex) * side, s.z, a, a, 0.0);
  // Constant across both triangles, including when a viewport clips the footprint.
  if (I.pointSprite != 0u) { o.uv01 = vec4f(lower + F.origin, 1.0 / side, 0.0); }
  return o;
}

// §24.4.2 fog; §24.4.3 an authored FogCoordinate depth replaces the distance.
fn applyFog(c : vec3f, posEye : vec3f, fogDepth : f32) -> vec3f {
  let V = I.fogRange;
  if (I.fogType == 0.0 || V <= 0.0) { return c; }
  if (fogDepth >= 0.0) { return mix(c, I.fogColor, min(fogDepth, 1.0)); }
  let d = length(posEye);
  var f = 0.0;
  if (d < V) { f = select((V - d) / V, exp(-d / (V - d)), I.fogType == 2.0); }
  return c * f + I.fogColor * (1.0 - f);
}

fn shade(v : VOut, front : bool, sprite : bool) -> vec4f {
  for (var k = 0u; k < I.clipCount; k++) {       // §11.4.1 ClipPlane
    if (dot(I.clip[k], vec4f(v.posWorld, 1.0)) < 0.0) { discard; }
  }
  if (I.glyph != 0u && glyphCoverage(v.uv23.zw) < 0.5) { discard; }
  if (shadowPass && I.alphaMode != 2u) { return vec4f(0.0); }
  // Coordinates and their screen derivatives, in uniform control flow.
  let ddx01 = dpdxFine(v.uv01); let ddy01 = dpdyFine(v.uv01); let ddx23 = dpdxFine(v.uv23); let ddy23 = dpdyFine(v.uv23);
  let dPx = dpdxFine(v.posEye); let dPy = dpdyFine(v.posEye);
  var uvs = array<vec2f, 4>(v.uv01.xy, v.uv01.zw, v.uv23.xy, v.uv23.zw);
  var dxs = array<vec2f, 4>(ddx01.xy, ddx01.zw, ddx23.xy, ddx23.zw);
  var dys = array<vec2f, 4>(ddy01.xy, ddy01.zw, ddy23.xy, ddy23.zw);
  if (sprite) {
    let pixel = vec2f(v.clip.x, f32(I.framebufferHeight) - v.clip.y);
    let step = v.uv01.z;
    for (var k = 0u; k < 4u; k++) {
      uvs[k] = (pixel - v.uv01.xy) * step;
      dxs[k] = vec2f(step, 0.0); dys[k] = vec2f(0.0, step);
    }
  }
  let dNx = dpdxFine(v.normalEye); let dNy = dpdyFine(v.normalEye);
  let dLx = dpdxFine(v.posLocal); let dLy = dpdyFine(v.posLocal);
  let dMx = dpdxFine(v.normalLocal); let dMy = dpdyFine(v.normalLocal);
  var eyeToWorld = transpose(mat3x3f(F.view[0].xyz, F.view[1].xyz, F.view[2].xyz));
  if (shadowPass) { eyeToWorld = F.eyeToWorld; }
  var texels : array<vec4f, ${SLOTS}>;
  for (var k = 0u; k < ${SLOTS}u; k++) {
    let c = min(T.t[k].channel, 3u);
    let mode = T.t[k].genMode;
    if (T.t[k].kind == 1u) {                       // Texture3D.hpp cubeLookupDirection
      var d : vec3f;
      if (mode != 0u) {
        d = genVec(mode, k, v.posEye, v.normalEye, v.posLocal, v.normalLocal, front);
        if (eyeSpaceGen(mode)) { d = eyeToWorld * d; }
      } else if (I.hasTc3 == 1u) { d = v.tc3; }
      else { d = eyeToWorld * genVec(4u, k, v.posEye, v.normalEye, v.posLocal, v.normalLocal, front); }
      let m = T.t[k].m3d * vec4f(d, 1.0);
      texels[k] = sampleCube(k, m.xyz / select(1.0, m.w, m.w != 0.0));
    } else if (T.t[k].kind == 2u) {                // MaterialShader volumeTextureCoordinate
      var str = vec3f(uvs[c], 0.0);
      if (I.hasTc3 != 0u) { str = v.tc3; }
      else if (mode != 0u) { str = vec3f(genUv(k, v.posEye, v.normalEye, v.posLocal, v.normalLocal, front), 0.0); }
      texels[k] = sample3D(k, str);
    } else {                                       // MaterialShader textureCoordinates
      var uv = uvs[c]; var ux = dxs[c]; var uy = dys[c];
      if (sprite) {
        uv = transformUv(k, uvs[c]);
        ux = transformUv(k, uvs[c] + ux) - uv;
        uy = transformUv(k, uvs[c] + uy) - uv;
      } else if (mode != 0u) {
        uv = genUv(k, v.posEye, v.normalEye, v.posLocal, v.normalLocal, front);
        ux = genUv(k, v.posEye + dPx, v.normalEye + dNx, v.posLocal + dLx, v.normalLocal + dMx, front) - uv;
        uy = genUv(k, v.posEye + dPy, v.normalEye + dNy, v.posLocal + dLy, v.normalLocal + dMy, front) - uv;
      }
      texels[k] = sampleTex(k, uv, ux, uy);
    }
  }

  // A glyph quad draws where its atlas cell has ink: the material colour, or the textured material.
  if (!shadowPass && I.glyph != 0u && I.glyphTextured == 0u) { return I.ink; }
  var m = I.material;
  if (!front && I.hasBack != 0u) { m = I.backMaterial; }
  let unlit = I.shading == 1u;
  let physical = I.shading == 2u;
  // Unlit colour is the emissive colour (UnlitMaterial, no material, lines, points).
  let surface = select(m.diffuse.rgb, m.emissive, unlit);
  var base = select(surface, v.color.rgb, I.hasColors != 0u);
  var alpha = select(m.diffuse.a, v.color.a, I.hasColors == 2u);
  // §18.4.3: fold each base-colour stage into the surface colour.
  let initial = vec4f(base, alpha);
  var acc = initial;
  for (var k = 0u; k < T.stages; k++) {
    let st = T.t[k];
    var a2 = acc;
    if (st.source == 1u) { a2 = vec4f(base, initial.w); }
    else if (st.source == 2u) { a2 = vec4f(select(m.specular, vec3f(1.0), I.shading != 0u), initial.w); }
    else if (st.source == 3u) { a2 = st.factor; }
    let rgb = combine(st.modeRGB, st.func, texels[k], a2, initial.w, st.factor.w);
    let al = combine(st.modeA, st.func, texels[k], a2, initial.w, st.factor.w);
    acc = vec4f(rgb.xyz, al.w);
  }
  base = acc.rgb; alpha = acc.a;
  if (I.alphaMode == 2u && alpha < I.alphaCutoff) { discard; }    // §12.4.2 MASK
  if (shadowPass) { return vec4f(0.0); }
  if (unlit) {
    return vec4f(clamp(applyFog(base, v.posEye, v.fogDepth), vec3f(0.0), vec3f(1.0)), alpha);
  }
  var Ngeo = normalize(v.normalEye);
  if (I.hasNormals == 0u) { Ngeo = normalize(cross(dPx, dPy)); }
  if (!front) { Ngeo = -Ngeo; }
  var N = Ngeo;
  if (T.t[4].bound != 0u) {                     // tangent-space normal map, derivative TBN
    let c = min(T.t[4].channel, 3u);
    var tsN = texels[4].xyz * 2.0 - vec3f(1.0);
    tsN = normalize(vec3f(tsN.xy * m.normalScale, tsN.z));
    let duvx = dxs[c]; let duvy = dys[c];
    let det = duvx.x * duvy.y - duvx.y * duvy.x;
    if (abs(det) > 1e-6) {
      var Tg = normalize((dPx * duvy.y - dPy * duvx.y) / det);
      Tg = normalize(Tg - dot(Tg, Ngeo) * Ngeo);
      let uvB = (dPy * duvx.x - dPx * duvy.x) / det;
      var B = cross(Ngeo, Tg);
      if (dot(B, uvB) < 0.0) { B = -B; }
      N = normalize(Tg * tsN.x + B * tsN.y + Ngeo * tsN.z);
    }
  }
  let V = normalize(-v.posEye);
  var emissive = m.emissive;
  if (T.t[5].bound != 0u) { emissive *= texels[5].xyz; }
  var S : Surface;
  S.N = N; S.V = V; S.base = base; S.physical = physical;
  S.specCol = m.specular;
  if (!physical && T.t[6].bound != 0u) { S.specCol *= texels[6].xyz; }
  S.ambient = m.ambientIntensity * base;
  if (T.t[8].bound != 0u) { S.ambient *= texels[8].xyz; }
  var shin = 1.0;
  if (T.t[9].bound != 0u) { shin = texels[9].w; }
  S.expo = m.shininess * shin * 128.0;
  // §12.4.6 PhysicalMaterial (MaterialShader makePbrShader): metallic-roughness texture in slot 6.
  var metallic = m.metallic; var roughness = m.roughness;
  if (physical && T.t[6].bound != 0u) { roughness *= texels[6].y; metallic *= texels[6].z; }
  let a2r = max(roughness * roughness, 0.001);
  S.alpha2 = a2r * a2r;
  S.NdV = max(dot(N, V), 0.0);
  S.F0 = mix(vec3f(0.04), base, metallic);
  S.diffColor = (1.0 - metallic) * base;
  var lit = vec3f(0.0);
  let count = lightIndices[I.lightStart];
  for (var j = 0u; j < count + F.headlight; j++) {
    var i = F.numLights; // headlight follows the authored lights
    if (j < count) { i = lightIndices[I.lightStart + 1u + j]; }
    let Lt = lights[i];
    var L : vec3f; var att = 1.0;
    if (!resolveLight(Lt, v.posEye, &L, &att)) { continue; }
    if (Lt.faceCount != 0u) { att *= visibility(Lt.firstFace, Lt.faceCount, Lt.shadowIntensity, v.posEye); }
    lit += lightTerm(S, L, Lt.color * att, Lt.ambient * att);
  }
  for (var p = 0u; p < F.numProjectors; p++) {     // §42 projectors as lights, no attenuation
    if ((I.projectorMask & (1u << p)) == 0u) { continue; }
    let P = F.projectors[p];
    var filt : vec3f;
    if (!projected(P, v.posWorld, &filt)) { continue; }
    let L = select(normalize(P.at.xyz - v.posEye), normalize(-P.at.xyz), P.parallel != 0u);
    lit += lightTerm(S, L, P.color.xyz * filt, P.ambient.xyz * filt);
  }
  if (environmentLighting) {
    let worldN = F.eyeToWorld * N;
    let worldR = F.eyeToWorld * reflect(-V, N);
    for (var j = 0u; j < I.envCount; j++) {
      lit += environmentTerm(envIndices[I.envStart + j], S, roughness, worldN, worldR);
    }
  }
  // §17.2.2.3 occlusion(): scales the light sum, not the emissive term.
  if (T.t[7].bound != 0u) { lit *= mix(1.0, texels[7].x, m.occlusionStrength); }
  lit += emissive;
  if (physical) { lit = linearToSRGB(lit); }      // shaded in linear, written encoded
  return vec4f(clamp(applyFog(lit, v.posEye, v.fogDepth), vec3f(0.0), vec3f(1.0)), alpha);
}

// Rasterizer::hatchAt: one-pixel lines every eight pixels in the lower-left
// framebuffer coordinates, independent of the viewport and sample positions.
fn hatchAt(pos : vec2f, height : i32) -> bool {
  let x = i32(pos.x);
  let y = height - 1 - i32(pos.y);
  let vertical = x % 8 == 0;
  let horizontal = y % 8 == 0;
  let rising = (x - y) % 8 == 0;
  let falling = (x + y) % 8 == 0;
  switch I.hatchStyle {
    case 2: { return vertical; }
    case 3: { return rising; }
    case 4: { return falling; }
    case 5: { return vertical || horizontal; }
    case 6: { return rising || falling; }
    default: { return horizontal; }
  }
}

// The CPU framebuffer rounds half steps up when storing opaque colour.
override byteTarget : bool = true;
fn primColor(c : vec4f) -> vec4f {
  if (!byteTarget || I.primitiveBlend != 0u) { return c; }
  return floor(clamp(c, vec4f(0.0), vec4f(1.0)) * 255.0 + 0.5) / 255.0;
}
@fragment fn fsStamp(v : VOut) -> @location(0) vec4f {
  if (I.hasNormals != 0u || I.pointSprite != 0u) {
    return primColor(shade(v, true, I.pointSprite != 0u));
  }
  return primColor(vec4f(select(I.material.emissive, v.color.rgb, I.hasColors != 0u),
                         select(I.material.diffuse.a, v.color.a, I.hasColors == 2u)));
}
fn triangleColor(v : VOut, front : bool) -> vec4f {
  let color = shade(v, front, false);
  if (I.hatched != 0u && hatchAt(v.clip.xy, I.framebufferHeight)) {
    return vec4f(applyFog(I.hatchColor, v.posEye, v.fogDepth), color.a);
  }
  if (I.filled == 0u) { discard; }
  return color;
}
@fragment fn fs(v : VOut, @builtin(front_facing) front : bool) -> @location(0) vec4f {
  return primColor(triangleColor(v, front));
}
@fragment fn fsShadow(v : VOut, @builtin(front_facing) front : bool) {
  if (I.filled == 0u && (I.hatched == 0u || !hatchAt(v.clip.xy, ${SHADOW_SIDE}))) { discard; }
  _ = shade(v, front, false);
}

// Capture lookups magnify interpolation errors. Keep hardware coverage, but
// evaluate the original triangle as Rasterizer::rasterTriangle does. At a
// silhouette the nearest face at a sample can differ from the one at the centre.
struct Triangle {
  @builtin(position) clip : vec4f,
  @location(0) @interpolate(flat) ids : vec3u,
  @location(1) @interpolate(flat) sampleIndex : u32,
};
@vertex fn vsCapture(@builtin(vertex_index) i : u32, @builtin(instance_index) sampleIndex : u32) -> Triangle {
  let first = i - i % 3u;
  var ids = vec3u(first, first + 1u, first + 2u);
  if (I.indexed != 0u) { ids = vec3u(indices[ids.x], indices[ids.y], indices[ids.z]); }
  var clip = primVertex(ids[i % 3u]).clip;
  if (F.splatDepth != 0u) { clip.z = (clip.z + clip.w) * 0.5; }
  return Triangle(clip, ids, sampleIndex);
}
fn captureVertex(i : u32) -> VOut {
  let o = i * ${STRIDE}u;
  return triangleVertex(vec3f(verts[o], verts[o + 1u], verts[o + 2u]),
    vec3f(verts[o + 3u], verts[o + 4u], verts[o + 5u]),
    vec4f(verts[o + 6u], verts[o + 7u], verts[o + 8u], verts[o + 9u]), verts[o + 10u],
    vec4f(verts[o + 11u], verts[o + 12u], verts[o + 13u], verts[o + 14u]),
    vec4f(verts[o + 15u], verts[o + 16u], verts[o + 17u], verts[o + 18u]),
    vec3f(verts[o + 19u], verts[o + 20u], verts[o + 21u]));
}
fn captureScreen(c : vec4f) -> vec4f {
  let iw = 1.0 / select(1e-12, c.w, c.w != 0.0);
  let n = c.xyz * iw;
  return vec4f(F.origin + (n.xy * 0.5 + 0.5) * F.viewport, n.z, iw);
}
fn edge(a : vec2f, b : vec2f, p : vec2f) -> f32 {
  return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}
fn edges(a : vec2f, b : vec2f, c : vec2f, p : vec2f) -> vec3f {
  return vec3f(edge(b, c, p), edge(c, a, p), edge(a, b, p));
}
struct Fragment { @location(0) color : vec4f, @builtin(frag_depth) depth : f32, @builtin(sample_mask) mask : u32 };
override msaa : bool = false;
@fragment fn fsCapture(t : Triangle, @builtin(front_facing) front : bool) -> Fragment {
  let A = captureVertex(t.ids.x); let B = captureVertex(t.ids.y); let C = captureVertex(t.ids.z);
  let a = captureScreen(A.clip); let b = captureScreen(B.clip); let c = captureScreen(C.clip);
  let area = edge(a.xy, b.xy, c.xy);
  if (abs(area) < 1e-9) { discard; }
  let inv = 1.0 / area;
  let pixel = floor(t.clip.xy) + 0.5;
  let p = vec2f(pixel.x, f32(I.framebufferHeight) - pixel.y);
  let r = edges(a.xy, b.xy, c.xy, p) * inv * vec3f(a.w, b.w, c.w);
  let iw = r.x + r.y + r.z;
  let w = select(0.0, 1.0 / iw, abs(iw) > 1e-12);
  var v : VOut;
  v.clip = vec4f(pixel, t.clip.zw);
  ${['posEye', 'normalEye', 'color', 'posWorld', 'fogDepth', 'uv01', 'uv23', 'posLocal', 'normalLocal', 'tc3'].map(k =>
    `v.${k} = (A.${k} * r.x + B.${k} * r.y + C.${k} * r.z) * w;`).join('\n  ')}
  // Framebuffer::kOffsets4 relative to the centre, in bottom-up coordinates.
  let offsets = array<vec2f, 4>(vec2f(-0.125, 0.375), vec2f(0.375, 0.125), vec2f(-0.375, -0.125), vec2f(0.125, -0.375));
  let s = edges(a.xy, b.xy, c.xy, p + select(vec2f(0.0), offsets[t.sampleIndex], msaa)) * inv;
  var depth = dot(s, vec3f(a.z, b.z, c.z));
  if (F.splatDepth != 0u) { depth = depth * 0.5 + 0.5; }
  return Fragment(primColor(triangleColor(v, front)), depth, 1u << t.sampleIndex);
}
`;

// §24.4.1 Background: the sky/ground colour ramps and the panorama cube behind the
// geometry, drawn as cpu_raster SceneRender drawBackground does (one ray per pixel).
const BG_BYTES = 816;
export const BG_WGSL = /* wgsl */`
struct Bg {
  eyeToBg : mat4x4f,
  projX : f32, projY : f32, ortho : u32, opacity : f32,
  nSky : u32, nSkyAng : u32, nGround : u32, nGroundAng : u32,
  sky : array<vec4f, 16>,             // rgb; .w of entry i + 1 holds angle i
  ground : array<vec4f, 16>,
  faces : array<vec4f, 6>,            // CubeFace order: atlas row, width, height, bound
  faceWrap : array<vec4u, 6>,         // wrap s, wrap t, mag filter
  capture : u32, opaquePanorama : u32,
};
@group(0) @binding(0) var<uniform> B : Bg;
@group(0) @binding(1) var atlas : texture_2d<f32>;
struct VOut { @builtin(position) pos : vec4f, @location(0) ndc : vec2f };
@vertex fn vs(@builtin(vertex_index) i : u32) -> VOut {
  let p = vec2f(f32((i << 1u) & 2u), f32(i & 2u)) * 2.0 - vec2f(1.0);
  var o : VOut; o.pos = vec4f(p, 0.0, 1.0); o.ndc = p; return o;
}
fn ramp(ang : f32, ground : bool) -> vec3f {
  let nc = select(B.nSky, B.nGround, ground); let na = select(B.nSkyAng, B.nGroundAng, ground);
  var c : array<vec4f, 16> = B.sky;
  if (ground) { c = B.ground; }
  if (nc <= 1u || na == 0u) { return c[0].xyz; }
  let a0 = c[1].w;
  if (ang <= a0) { return mix(c[0].xyz, c[1].xyz, select(0.0, ang / a0, a0 > 1e-6)); }
  for (var i = 1u; i < na && i + 1u < nc; i++) {
    if (ang <= c[i + 1u].w) {
      let span = c[i + 1u].w - c[i].w;
      return c[i].xyz + (c[i + 1u].xyz - c[i].xyz) * select(0.0, (ang - c[i].w) / span, span > 1e-6);
    }
  }
  return c[nc - 1u].xyz;
}
fn wrapIndex(x : i32, n : i32, m : u32) -> i32 {
  if (m == 1u) { return ((x % n) + n) % n; }
  return clamp(x, 0, n - 1);
}
fn faceTexel(f : u32, x : i32, y : i32) -> vec4f {
  let r = B.faces[f]; let w = B.faceWrap[f];
  return textureLoad(atlas, vec2i(wrapIndex(x, i32(r.y), w.x), wrapIndex(y, i32(r.z), w.y) + i32(r.x)), 0);
}
fn wrapf(c : f32, m : u32, n : f32) -> f32 {
  if (m == 1u) { return c - floor(c); }
  let half = 0.5 / n; return clamp(c, half, 1.0 - half);
}
@fragment fn fs(v : VOut) -> @location(0) vec4f {
  let ray = select(vec3f(v.ndc.x / B.projX, v.ndc.y / B.projY, -1.0), vec3f(0.0, 0.0, -1.0), B.ortho != 0u);
  let dir = normalize((B.eyeToBg * vec4f(ray, 0.0)).xyz);
  var angle = acos(clamp(dir.y, -1.0, 1.0));
  if (B.capture != 0u) { angle = atan2(length(dir.xz), dir.y); }
  var color = vec3f(0.0);
  if (B.nSky > 0u) { color = ramp(angle, false); }
  if (B.nGround > 0u) {
    let maxGround = select(0.0, B.ground[B.nGroundAng].w, B.nGroundAng > 0u);
    if (3.14159265358979323846 - angle <= maxGround) { color = ramp(3.14159265358979323846 - angle, true); }
  }
  // Texture.hpp cubeFaceUv
  let a = abs(dir);
  var face = 0u; var uv : vec2f;
  if (a.z >= a.x && a.z >= a.y) {
    let u = dir.x / a.z; let w = dir.y / a.z;
    if (dir.z < 0.0) { face = 0u; uv = vec2f(u, w); } else { face = 1u; uv = vec2f(-u, w); }
  } else if (a.x >= a.y) {
    let u = -dir.z / a.x; let w = dir.y / a.x;
    if (dir.x > 0.0) { face = 2u; uv = vec2f(-u, w); } else { face = 3u; uv = vec2f(u, w); }
  } else {
    let u = dir.x / a.y; let w = -dir.z / a.y;
    if (dir.y > 0.0) { face = 4u; uv = vec2f(u, -w); } else { face = 5u; uv = vec2f(u, w); }
  }
  uv = uv * 0.5 + vec2f(0.5);
  var texel = vec4f(0.0);
  let r = B.faces[face];
  if (r.w != 0.0) {
    let wm = B.faceWrap[face];
    let fx = wrapf(uv.x, wm.x, r.y) * r.y - 0.5; let fy = wrapf(uv.y, wm.y, r.z) * r.z - 0.5;
    if (wm.z == 3u || wm.z == 4u) { texel = faceTexel(face, i32(floor(fx + 0.5)), i32(floor(fy + 0.5))); }
    else {
      let x0 = i32(floor(fx)); let y0 = i32(floor(fy)); let tx = fx - f32(x0); let ty = fy - f32(y0);
      texel = mix(mix(faceTexel(face, x0, y0), faceTexel(face, x0 + 1, y0), tx), mix(faceTexel(face, x0, y0 + 1), faceTexel(face, x0 + 1, y0 + 1), tx), ty);
    }
  }
  // Premultiplied: the gradient at the Background's opacity, then the face texel over it by its alpha.
  let ta = clamp(texel.w, 0.0, 1.0);
  let alpha = select(1.0 - (1.0 - B.opacity) * (1.0 - ta), 1.0, B.opaquePanorama != 0u);
  return vec4f(color * B.opacity * (1.0 - ta) + texel.xyz * ta, alpha);
}
`;

// Clears depth inside a layer's viewport (§35: each layer starts with an empty depth buffer).
const FULLSCREEN_VS = /* wgsl */`
@vertex fn vs(@builtin(vertex_index) i : u32) -> @builtin(position) vec4f {
  return vec4f(vec2f(f32((i << 1u) & 2u), f32(i & 2u)) * 2.0 - vec2f(1.0), 1.0, 1.0);
}
`;
const CLEAR_WGSL = FULLSCREEN_VS + '@fragment fn fs() -> @location(0) vec4f { return vec4f(0.0); }';

const CAPTURE_WGSL = FULLSCREEN_VS + /* wgsl */`
@group(0) @binding(0) var color : texture_2d<f32>;
@group(0) @binding(1) var depth : texture_depth_2d;
@group(0) @binding(2) var<uniform> params : vec4f; // near, far, channels (0: depth), ortho
@fragment fn store(@builtin(position) p : vec4f) -> @location(0) vec4f {
  let xy = vec2i(i32(p.x), i32(textureDimensions(color).y) - 1 - i32(p.y));
  var c = textureLoad(color, xy, 0);
  if (params.z == 0.0) {
    let z = textureLoad(depth, xy, 0);
    var linear = z;
    if (params.w == 0.0 && z < 1.0) { linear = params.x * z / (params.y * (1.0 - z) + params.x * z); }
    return vec4f(vec3f(floor(linear * 255.0 + 0.5) / 255.0), 1.0);
  }
  if (params.z <= 2.0) { c = vec4f(c.rrr, c.a); }
  if (params.z == 1.0 || params.z == 3.0) { c.a = 1.0; }
  return c;
}
@fragment fn mip(@builtin(position) p : vec4f) -> @location(0) vec4f {
  let xy = vec2i(p.xy) * 2; let edge = vec2i(textureDimensions(color)) - 1;
  var sum = vec4f(0.0);
  for (var y = 0; y < 2; y++) { for (var x = 0; x < 2; x++) {
    sum += round(textureLoad(color, min(edge, xy + vec2i(x, y)), 0) * 255.0);
  }}
  return floor((sum + 2.0) * 0.25) / 255.0;
}
`;

// X3D §41 volumes (cpu_raster VolumeRender.hpp over runtime/extract/VolumeTrace.hpp): one ray per
// pixel of the box's screen rectangle, marched front to back to the depth already drawn, the style
// chain applied per sample; blended back to front over the frame without writing depth.
// Project a bottom-up cube into irradiance / pi, as projectIrradiance does.
// Each invocation integrates one face column. The second pass sums columns and
// applies the cosine-lobe convolution to each band, once per captured image.
const IRRADIANCE_WGSL = SH_BASIS + /* wgsl */`
@group(0) @binding(0) var cube : texture_2d_array<f32>;
@group(0) @binding(1) var<storage, read_write> columns : array<array<vec4f, 9>>;
@group(0) @binding(2) var<storage, read_write> coefficients : array<vec4f, 9>;
@compute @workgroup_size(64) fn project(@builtin(global_invocation_id) id : vec3u) {
  let n = textureDimensions(cube);
  if (id.x >= n.x) { return; }
  var sum : array<vec3f, 9>;
  let u = 2.0 * (f32(id.x) + 0.5) / f32(n.x) - 1.0;
  for (var y = 0u; y < n.y; y++) {
    let v = 2.0 * (f32(y) + 0.5) / f32(n.y) - 1.0;
    var d : vec3f;
    switch id.y {
      case 0u: { d = vec3f(u, v, -1.0); }
      case 1u: { d = vec3f(-u, v, 1.0); }
      case 2u: { d = vec3f(1.0, v, u); }
      case 3u: { d = vec3f(-1.0, v, -u); }
      case 4u: { d = vec3f(u, 1.0, v); }
      default: { d = vec3f(u, -1.0, -v); }
    }
    let r2 = 1.0 + u*u + v*v;
    let weight = 4.0 / (f32(n.x*n.y) * r2 * sqrt(r2));
    let c = textureLoad(cube, vec2u(id.x, y), id.y, 0).xyz;
    let linear = select(pow((c + 0.055) / 1.055, vec3f(2.4)), c / 12.92, c <= vec3f(0.04045));
    let basis = shBasis(normalize(d));
    for (var k = 0u; k < 9u; k++) { sum[k] += linear * (basis[k] * weight); }
  }
  for (var k = 0u; k < 9u; k++) { columns[id.y*n.x + id.x][k] = vec4f(sum[k], 0.0); }
}
@compute @workgroup_size(9) fn convolve(@builtin(local_invocation_index) k : u32) {
  var sum = vec4f(0.0);
  for (var i = 0u; i < arrayLength(&columns); i++) { sum += columns[i][k]; }
  let band = select(select(0.25, 2.0 / 3.0, k < 4u), 1.0, k == 0u);
  coefficients[k] = sum * band;
}
`;

const VOL_FRAME_FLOATS = 72, VOL_LIGHT_FLOATS = 40, VOL_STYLE_FLOATS = 60, VOL_TEX_WORDS = 8;
const VOL_WGSL = /* wgsl */`
struct VLight { a : vec4f, color : vec4f, ldir : vec4f, lpos : vec4f, wpos : vec4f, wdir : vec4f, atten : vec4f, worldToFalloff : mat3x3f };
struct VTex { dims : vec3u, base : u32, components : u32 };
struct VStyle { v : array<vec4f, 14>, density : i32, first : u32, count : u32 };
struct Vol {
  invVP : mat4x4f, invWorld : mat4x4f, world : mat4x4f,
  region : vec4f,                 // framebuffer x, top y, width, height
  dims : vec4f,                   // box size, kind
  ids : vec4f,                    // voxels, gradients, segment identifiers, light count
  iso : vec4f,                    // surface tolerance, iso value count, top-level style count
  disabled : array<vec4u, 2>,     // one bit per 8-bit segment identifier
  lights : array<VLight>,
};
@group(0) @binding(0) var<storage, read> V : Vol;
@group(0) @binding(1) var atlas : texture_2d_array<f32>;
@group(0) @binding(2) var depthTex : texture_depth_2d;
@group(0) @binding(3) var<storage, read> textures : array<VTex>;
@group(0) @binding(4) var<storage, read> styles : array<VStyle>;
// (0, style) applies a leaf, (1, style, voxels2, child on) opens a blend, (2, style) closes it.
@group(0) @binding(5) var<storage, read> ops : array<vec4i>;
@group(0) @binding(6) var<storage, read> surfaces : array<vec2f>;  // sorted (iso value, style)

var<private> gOrigin : vec3f;
var<private> gDir : vec3f;
var<private> gView : vec3f;
var<private> gDensity : i32;
var<private> gSpacing : vec3f;
var<private> gRefStep : f32;
var<private> gStep : f32;

fn sv(s : i32, k : u32) -> vec4f { return styles[s].v[k]; }
fn texOk(i : i32) -> bool { return i >= 0 && u32(i) < arrayLength(&textures) && textures[i].dims.x != 0u; }
fn vecTexOk(i : i32) -> bool { return texOk(i) && textures[i].components >= 3u; }
// Texture3D.hpp sampleVolume without repeat. Clamp before mapping the linear texel
// index into the array so interpolation never crosses into another volume.
fn texel(t : VTex, i : vec3i) -> vec4f {
  let j = vec3u(clamp(i, vec3i(0), vec3i(t.dims) - 1));
  let index = t.base + j.x + t.dims.x * (j.y + t.dims.y * j.z);
  let size = textureDimensions(atlas);
  let row = index / size.x;
  let bytes = round(textureLoad(atlas, vec2u(index % size.x, row % size.y), row / size.y, 0) * 255.0);
  return bytes * (1.0 / 256.0) + bytes * (1.0 / 65280.0);
}
fn samp(i : i32, stp : vec3f, linear : bool) -> vec4f {
  let t = textures[i];
  let c = clamp(stp, vec3f(-1.0), vec3f(2.0)) * vec3f(t.dims);
  if (!linear) { return texel(t, vec3i(floor(c))); }
  let u = c - 0.5; let i0 = vec3i(floor(u)); let f = u - floor(u);
  var out = vec4f(0.0);
  for (var k = 0; k < 8; k++) {
    let b = vec3i(k & 1, (k >> 1) & 1, (k >> 2) & 1);
    let w = select(1.0 - f, f, b == vec3i(1));
    out += texel(t, i0 + b) * (w.x * w.y * w.z);
  }
  return out;
}
fn voxelsId() -> i32 { return i32(V.ids.x); }
fn texCoord(p : vec3f) -> vec3f {
  let d = V.dims.xyz;
  return select(vec3f(0.5), p / d + 0.5, d != vec3f(0.0));
}
fn scalar(stp : vec3f) -> f32 { return samp(voxelsId(), stp, true).r; }
fn gradient(stp : vec3f) -> vec3f {
  let gi = i32(V.ids.y);
  if (vecTexOk(gi)) { let v = samp(gi, stp, true); return v.rgb * 2.0 - 1.0; }
  let d = 1.0 / vec3f(textures[voxelsId()].dims);
  return vec3f(scalar(stp + vec3f(d.x, 0.0, 0.0)) - scalar(stp - vec3f(d.x, 0.0, 0.0)),
               scalar(stp + vec3f(0.0, d.y, 0.0)) - scalar(stp - vec3f(0.0, d.y, 0.0)),
               scalar(stp + vec3f(0.0, 0.0, d.z)) - scalar(stp - vec3f(0.0, 0.0, d.z))) * 0.5;
}
fn safeNormalize(v : vec3f) -> vec3f { let l = length(v); return select(vec3f(0.0), v / l, l > 0.0); }
fn normalAt(s : i32, stp : vec3f) -> vec3f {
  let ni = i32(sv(s, 0u).z);
  if (vecTexOk(ni)) { return safeNormalize(samp(ni, stp, true).rgb * 2.0 - 1.0); }
  let g = gradient(stp);
  if (length(g) < 1e-6) { return vec3f(0.0); }
  return -safeNormalize(g / gSpacing);
}
fn toLight(L : VLight, p : vec3f) -> vec3f {
  if (L.a.x == 0.0) { return L.ldir.xyz; }
  return safeNormalize(L.lpos.xyz - p);
}
fn lightDistance(L : VLight, p : vec3f) -> f32 {
  if (L.a.x == 0.0) { return 1e30; }
  return length(L.lpos.xyz - p);
}
${SPOT_ANGLE}
// RenderItem.hpp lightFalloff (world frame).
fn falloff(L : VLight, w : vec3f) -> f32 {
  if (L.a.x == 0.0) { return 1.0; }
  let fl = L.worldToFalloff * (w - L.wpos.xyz);
  let d = length(fl);
  if (d > L.a.w) { return 0.0; }
  var f = 1.0 / max(L.atten.x + L.atten.y * d + L.atten.z * d * d, 1.0);
  if (L.a.x == 2.0 && d > 0.0) {
    let ang = spotAngle(L.worldToFalloff * L.wdir.xyz, fl, d);
    let beam = L.color.w; let cutoff = L.ldir.w;
    if (ang >= cutoff) { return 0.0; }
    if (ang > beam && cutoff > beam) { f *= (ang - cutoff) / (beam - cutoff); }
  }
  return f;
}
fn opacityMap(s : i32, voxel : vec4f, c : vec4f) -> vec4f {
  let tf = i32(sv(s, 0u).w);
  if (!texOk(tf)) { return vec4f(c.rgb, voxel.r); }
  let comps = textures[voxelsId()].components;
  var comp = vec3f(voxel.r, 0.0, 0.0);
  if (comps == 2u) { comp.y = voxel.a; }
  if (comps >= 3u) { comp = vec3f(voxel.r, voxel.g, voxel.b); }
  let r = select(0.5, comp.z, textures[tf].dims.z > 1u);
  let t = select(0.5, comp.y, textures[tf].dims.y > 1u);
  return samp(tf, vec3f(comp.x, t, r), true);
}
fn shadowTransmittance(L : VLight, p : vec3f) -> f32 {
  let l = toLight(L, p);
  var t0 = 0.0; var t1 = 0.0;
  if (!rayBox(p, l, &t0, &t1)) { return 1.0; }
  t1 = min(t1, lightDistance(L, p));
  let m = march(0.0, t1, gStep * 2.0);
  var trans = 1.0;
  for (var i = 1; i < i32(m.y) && trans > 0.005; i++) {
    let q = p + l * (f32(i) * m.x);
    let voxel = samp(voxelsId(), texCoord(q), true);
    var c = voxel;
    if (gDensity >= 0) { c = opacityMap(gDensity, voxel, c); } else { c.a = voxel.r; }
    trans *= pow(1.0 - clamp(c.a, 0.0, 1.0), m.x / gRefStep);
  }
  return trans;
}
fn weight(f : f32, constant : f32, table : i32, o1 : f32, o2 : f32) -> f32 {
  if (f == 1.0) { return constant; }
  if (f == 2.0) { return o1; }
  if (f == 3.0) { return o2; }
  if (f == 4.0) { return 1.0 - o1; }
  if (f == 5.0) { return 1.0 - o2; }
  if (f == 6.0) { if (texOk(table)) { return samp(table, vec3f(o1, o2, 0.5), true).r; } return o1; }
  return constant;
}
fn toHsv(c : vec3f) -> vec3f {
  let mx = max(c.r, max(c.g, c.b)); let mn = min(c.r, min(c.g, c.b)); let d = mx - mn;
  var h = 0.0;
  if (d > 0.0) {
    if (mx == c.r) { h = (c.g - c.b) / d; h = h - 6.0 * trunc(h / 6.0); }
    else if (mx == c.g) { h = (c.b - c.r) / d + 2.0; }
    else { h = (c.r - c.g) / d + 4.0; }
    h /= 6.0;
    if (h < 0.0) { h += 1.0; }
  }
  return vec3f(h, select(0.0, d / mx, mx > 0.0), mx);
}
fn fromHsv(h : f32, s : f32, v : f32) -> vec3f {
  let c = v * s; let hp = h * 6.0;
  let x = c * (1.0 - abs(hp - 2.0 * trunc(hp / 2.0) - 1.0));
  var rgb = vec3f(c, 0.0, x);
  if (hp < 1.0) { rgb = vec3f(c, x, 0.0); }
  else if (hp < 2.0) { rgb = vec3f(x, c, 0.0); }
  else if (hp < 3.0) { rgb = vec3f(0.0, c, x); }
  else if (hp < 4.0) { rgb = vec3f(0.0, x, c); }
  else if (hp < 5.0) { rgb = vec3f(x, 0.0, c); }
  return rgb + (v - c);
}
fn cartoonMix(par : vec4f, orth : vec4f, w : f32) -> vec4f {
  var a = toHsv(par.rgb); var b = toHsv(orth.rgb);
  if (a.y == 0.0) { a.x = b.x; }
  if (b.y == 0.0) { b.x = a.x; }
  var dh = b.x - a.x;
  if (dh > 0.5) { dh -= 1.0; }
  if (dh < -0.5) { dh += 1.0; }
  var h = a.x + w * dh;
  if (h < 0.0) { h += 1.0; }
  if (h >= 1.0) { h -= 1.0; }
  return vec4f(fromHsv(h, a.y + w * (b.y - a.y), a.z + w * (b.z - a.z)), par.a + w * (orth.a - par.a));
}
// §41.4.4-§41.4.13 for every style but Composed and Blended.
fn applyLeaf(s : i32, p : vec3f, stp : vec3f, voxel : vec4f, cin : vec4f) -> vec4f {
  var c = cin;
  if (sv(s, 0u).y == 0.0) { return c; }
  let kind = u32(sv(s, 0u).x);
  if (kind == 1u) { return opacityMap(s, voxel, c); }
  if (kind == 2u) {
    let d = 1.0 / vec3f(textures[voxelsId()].dims);
    let f = scalar(stp);
    let g = vec3f(scalar(stp + vec3f(d.x, 0.0, 0.0)) - f, scalar(stp + vec3f(0.0, d.y, 0.0)) - f, scalar(stp + vec3f(0.0, 0.0, d.z)) - f);
    let b = sv(s, 1u);
    c.a = c.a * (b.x + b.y * pow(length(g), b.z));
    return c;
  }
  if (kind == 6u || kind == 4u || kind == 10u) { return c; }
  let lighting = sv(s, 6u).z; let hasMat = sv(s, 7u).x > 0.0;
  if (kind == 8u && lighting == 0.0) {
    if (hasMat) { c = vec4f(sv(s, 8u).xyz, c.a * (1.0 - sv(s, 7u).w)); }
    return c;
  }
  let n = normalAt(s, stp);
  if (length(n) == 0.0) { return c; }
  let nv = dot(n, gView);
  if (kind == 3u) {
    if (nv < 0.0) { c.a = 0.0; return c; }
    let theta = acos(min(1.0, nv));
    let steps = max(1, i32(sv(s, 1u).w));
    var col = sv(s, 2u);
    if (steps != 1) {
      let i = min(steps - 1, i32(theta / 1.5707963 * f32(steps)));
      var w = 1.0 - (f32(i) + 0.5) / f32(steps);
      if (i == 0) { w = 1.0; } else if (i == steps - 1) { w = 0.0; }
      col = cartoonMix(sv(s, 3u), sv(s, 2u), w);
    }
    return vec4f(col.rgb, c.a);
  }
  if (kind == 5u) {
    let a = abs(nv);
    if (a >= cos(sv(s, 5u).x)) { return c; }
    return vec4f(c.rgb * a + sv(s, 4u).rgb * (1.0 - a), c.a);
  }
  if (kind == 7u) {
    c.a = c.a * (sv(s, 6u).x + sv(s, 5u).w * pow(1.0 - abs(nv), sv(s, 6u).y));
    return c;
  }
  if (kind == 9u) {
    var rgb = vec3f(0.0);
    for (var k = 0; k < i32(V.ids.w); k++) {
      let cc = (1.0 + dot(toLight(V.lights[k], p), n)) / 2.0;
      rgb += cc * sv(s, 12u).rgb + (1.0 - cc) * sv(s, 11u).rgb;
    }
    return vec4f(clamp(rgb, vec3f(0.0), vec3f(1.0)), c.a);
  }
  if (kind == 8u) {
    let om = select(1.0, 1.0 - sv(s, 7u).w, hasMat);
    let cd = select(c.rgb, sv(s, 8u).xyz, hasMat);
    let cs = select(vec3f(0.0), sv(s, 9u).xyz, hasMat);
    let ce = select(vec3f(0.0), sv(s, 10u).xyz, hasMat);
    let ca = select(0.0, sv(s, 7u).y, hasMat);
    let shin = select(0.0, sv(s, 7u).z * 128.0, hasMat);
    var sum = ce;
    let world = (V.world * vec4f(p, 1.0)).xyz;
    for (var k = 0; k < i32(V.ids.w); k++) {
      let L = V.lights[k];
      let fall = falloff(L, world);
      if (fall <= 0.0) { continue; }
      let l = toLight(L, p);
      let h = safeNormalize(l + gView);
      let ndl = max(0.0, dot(n, l)); let ndh = max(0.0, dot(n, h));
      let spec = select(0.0, pow(ndh, shin), cs.x + cs.y + cs.z > 0.0);
      var shadow = 1.0;
      if (sv(s, 6u).w > 0.0) { shadow = shadowTransmittance(L, p); }
      let amb = L.a.z * L.color.rgb * cd * ca;
      let lit = L.a.y * L.color.rgb * (cd * ndl + cs * spec);
      sum += (amb + lit * shadow) * fall;
    }
    return vec4f(clamp(sum, vec3f(0.0), vec3f(1.0)), c.a * om);
  }
  return c;
}
fn blended(s : i32, c : vec4f, b : vec4f) -> vec4f {
  let w = sv(s, 13u);
  let w1 = weight(w.x, sv(s, 9u).w, i32(w.z), c.a, b.a);
  let w2 = weight(w.y, sv(s, 10u).w, i32(w.w), c.a, b.a);
  return clamp(c * w1 + b * w2, vec4f(0.0), vec4f(1.0));
}
// §41.4.4 ComposedVolumeStyle and §41.4.13 BlendedVolumeStyle as the host's flattened op list.
fn runStyle(s : i32, p : vec3f, stp : vec3f, voxel : vec4f) -> vec4f {
  let first = styles[s].first; let count = styles[s].count;
  var c = voxel; var vox = voxel;
  // Volume.hpp styleOf accepts the root and children through depth 16.
  var savedC : array<vec4f, 17>; var savedV : array<vec4f, 17>; var depth = 0;
  for (var k = 0u; k < count; k++) {
    let op = ops[first + k];
    if (op.x == 0) { c = applyLeaf(op.y, p, stp, vox, c); }
    else if (op.x == 1) {
      savedC[depth] = c; savedV[depth] = vox; depth++;
      vox = samp(op.z, stp, true);
      c = select(vec4f(vox.rgb, vox.r), vox, op.w > 0);
    } else {
      depth--;
      c = blended(op.y, savedC[depth], c); vox = savedV[depth];
    }
  }
  return c;
}
// A style index, or -1 for the default OpacityMap (opacity = the scalar); a disabled style is absent.
fn applyStyle(s : i32, p : vec3f, stp : vec3f, voxel : vec4f) -> vec4f {
  if (s < 0 || sv(s, 0u).y == 0.0) { return vec4f(voxel.rgb, voxel.r); }
  return runStyle(s, p, stp, voxel);
}
fn rayBox(o : vec3f, d : vec3f, t0 : ptr<function, f32>, t1 : ptr<function, f32>) -> bool {
  *t0 = -1e30; *t1 = 1e30;
  let lo = -V.dims.xyz / 2.0;
  for (var a = 0; a < 3; a++) {
    if (abs(d[a]) < 1e-12) { if (o[a] < lo[a] || o[a] > -lo[a]) { return false; } continue; }
    var ta = (lo[a] - o[a]) / d[a]; var tb = (-lo[a] - o[a]) / d[a];
    if (ta > tb) { let t = ta; ta = tb; tb = t; }
    *t0 = max(*t0, ta); *t1 = min(*t1, tb);
  }
  return *t1 > *t0;
}
// (step, count): VolumeTrace March, at most 65536 samples.
fn march(t0 : f32, t1 : f32, step : f32) -> vec2f {
  let span = t1 - t0;
  if (!(span > 0.0) || !(step > 0.0)) { return vec2f(1.0, 0.0); }
  let n = ceil(span / step);
  if (!(n <= 65536.0)) { return vec2f(span / 65536.0, 65536.0); }
  return vec2f(step, n);
}
fn over(acc : vec4f, c : vec4f, alpha : f32) -> vec4f {
  let w = (1.0 - acc.a) * clamp(alpha, 0.0, 1.0);
  return vec4f(acc.rgb + w * c.rgb, acc.a + w);
}
fn finish(acc : vec4f) -> vec4f {
  if (acc.a <= 0.0) { return vec4f(0.0); }
  return clamp(vec4f(acc.rgb / acc.a, acc.a), vec4f(0.0), vec4f(1.0));
}
struct Proj { best : f32, alpha : f32, sum : f32, alphaSum : f32, count : f32, found : bool, settled : bool };
fn projectSample(s : i32, pr : ptr<function, Proj>, voxel : vec4f) {
  let I = (voxel.r + voxel.g + voxel.b) / 3.0;
  let comps = textures[voxelsId()].components;
  let a = select(1.0, voxel.a, comps == 2u || comps == 4u);
  (*pr).count += 1.0; (*pr).sum += I; (*pr).alphaSum += a;
  if ((*pr).settled) { return; }
  let ptype = sv(s, 5u).y;
  if (ptype == 3.0) { return; }
  let isMax = ptype == 1.0;
  let thr = sv(s, 5u).z;
  let better = !(*pr).found || select((I < (*pr).best), (I > (*pr).best), isMax);
  if (thr > 0.0) {
    let past = select(((*pr).best < thr), ((*pr).best > thr), isMax);
    if ((*pr).found && past && !better) { (*pr).settled = true; return; }
  }
  if (better) { (*pr).best = I; (*pr).alpha = a; (*pr).found = true; }
}
fn projectResult(s : i32, pr : Proj) -> vec4f {
  if (pr.count == 0.0) { return vec4f(0.0); }
  if (sv(s, 5u).y == 3.0) { let I = pr.sum / pr.count; return vec4f(I, I, I, pr.alphaSum / pr.count); }
  return vec4f(pr.best, pr.best, pr.best, pr.alpha);
}
fn at(t : f32) -> vec3f { return gOrigin + gDir * t; }
fn project(s : i32, t0 : f32, t1 : f32) -> vec4f {
  var pr = Proj(0.0, 1.0, 0.0, 0.0, 0.0, false, false);
  let m = march(t0, t1, gStep);
  for (var i = 0; i < i32(m.y) && t0 + (f32(i) + 0.5) * m.x < t1; i++) {
    projectSample(s, &pr, samp(voxelsId(), texCoord(at(t0 + (f32(i) + 0.5) * m.x)), true));
  }
  return clamp(projectResult(s, pr), vec4f(0.0), vec4f(1.0));
}
fn segmentAt(stp : vec3f) -> i32 {
  let ids = i32(V.ids.z);
  if (!texOk(ids)) { return 0; }
  if (any(textures[ids].dims != textures[voxelsId()].dims)) { return 0; }
  return i32(round(samp(ids, stp, false).r * 255.0));
}
fn segmentOn(id : i32) -> bool {
  return (V.disabled[id / 128][(id / 32) % 4] & (1u << (u32(id) % 32u))) == 0u;
}
fn composite(t0 : f32, t1 : f32) -> vec4f {
  var acc = vec4f(0.0);
  var projected : array<Proj, 256>;
  var lastProjected = -1;
  let segmented = V.dims.w == 3.0;
  let m = march(t0, t1, gStep);
  for (var i = 0; i < i32(m.y) && t0 + (f32(i) + 0.5) * m.x < t1 && acc.a < 0.995; i++) {
    let p = at(t0 + (f32(i) + 0.5) * m.x);
    let stp = texCoord(p);
    let voxel = samp(voxelsId(), stp, true);
    var style = select(-1, 0, V.iso.z > 0.0);
    if (segmented) {
      let id = segmentAt(stp);
      if (!segmentOn(id)) { continue; }
      style = select(-1, id, id >= 0 && f32(id) < V.iso.z);
      if (style >= 0 && u32(sv(style, 0u).x) == 6u && sv(style, 0u).y > 0.0) {
        projectSample(style, &projected[id], voxel);
        lastProjected = max(lastProjected, id);
        continue;
      }
    }
    gDensity = -1;
    if (style >= 0) { gDensity = styles[style].density; }
    let c = applyStyle(style, p, stp, voxel);
    acc = over(acc, c, 1.0 - pow(1.0 - clamp(c.a, 0.0, 1.0), m.x / gRefStep));
  }
  for (var k = 0; k <= lastProjected; k++) {
    if (projected[k].count > 0.0) { let r = projectResult(k, projected[k]); acc = over(acc, r, r.a); }
  }
  return finish(acc);
}
fn isoSurfaces(t0 : f32, t1 : f32) -> vec4f {
  let nv = i32(V.iso.y);
  if (nv == 0) { return vec4f(0.0); }
  var acc = vec4f(0.0);
  var prevT = t0;
  var prev = scalar(texCoord(at(t0)));
  let m = march(t0, t1, gStep);
  for (var i = 1; i <= max(1, i32(m.y)) && acc.a < 0.995; i++) {
    let tc = min(t0 + f32(i) * m.x, t1);
    let cur = scalar(texCoord(at(tc)));
    // Values are sorted. Traverse in the direction of the scalar change so
    // crossings are already in ray order, without a fixed-size hit list.
    for (var k = 0; k < nv; k++) {
      let surface = surfaces[select(nv - 1 - k, k, cur >= prev)];
      let v = surface.x;
      if (!((prev < v && cur >= v) || (prev > v && cur <= v))) { continue; }
      let p = at(prevT + (v - prev) / (cur - prev) * (tc - prevT));
      let stp = texCoord(p);
      let g = gradient(stp);
      if (!(length(g) > V.iso.x)) { continue; }
      var voxel = samp(voxelsId(), stp, true);
      voxel.a = 1.0;
      var c = voxel;
      let s = i32(surface.y);
      if (s >= 0 && sv(s, 0u).y > 0.0) { gDensity = styles[s].density; c = runStyle(s, p, stp, voxel); }
      acc = over(acc, c, c.a);
    }
    prev = cur; prevT = tc;
    if (tc >= t1) { break; }
  }
  return finish(acc);
}
fn unproject(x : f32, y : f32, z : f32) -> vec3f {
  let p = V.invVP * vec4f(x, y, z, 1.0);
  return select(p.xyz, p.xyz / p.w, p.w != 0.0);
}
override byteTarget : bool = true;
@vertex fn vs(@builtin(vertex_index) i : u32) -> @builtin(position) vec4f {
  return vec4f(vec2f(f32((i << 1u) & 2u), f32(i & 2u)) * 2.0 - vec2f(1.0), 0.0, 1.0);
}
@fragment fn fs(@builtin(position) pos : vec4f) -> @location(0) vec4f {
  let R = V.region;
  let nx = (pos.x - R.x) / R.z * 2.0 - 1.0;
  let ny = (R.y + R.w - pos.y) / R.w * 2.0 - 1.0;
  let depth = min(1.0, textureLoad(depthTex, vec2i(pos.xy), 0));
  let o = (V.invWorld * vec4f(unproject(nx, ny, 0.0), 1.0)).xyz;
  let e = (V.invWorld * vec4f(unproject(nx, ny, depth), 1.0)).xyz;
  let direction = e - o;
  gSpacing = V.dims.xyz / vec3f(textures[voxelsId()].dims);
  gRefStep = max(1e-6, min(abs(gSpacing.x), min(abs(gSpacing.y), abs(gSpacing.z))));
  gStep = gRefStep;
  gDir = safeNormalize(direction); gOrigin = o; gDensity = -1;
  let scale = length(direction);
  let limit = select(1.0, scale, scale > 0.0);
  var t0 = 0.0; var t1 = 0.0;
  if (!rayBox(o, gDir, &t0, &t1)) { discard; }
  t0 = max(t0, 0.0); t1 = min(t1, limit);
  if (t1 <= t0) { discard; }
  gView = -gDir;
  var c = vec4f(0.0);
  if (V.dims.w == 2.0) { c = isoSurfaces(t0, t1); }
  else if (V.dims.w == 1.0 && u32(sv(0, 0u).x) == 6u && sv(0, 0u).y > 0.0) { c = project(0, t0, t1); }
  else { c = composite(t0, t1); }
  if (c.a < 1.0 / 255.0) { discard; }
  // As for opaque triangles, a transfer table can land exactly on a half step.
  if (byteTarget && c.a == 1.0) { return floor(c * 255.0 + 0.5) / 255.0; }
  return c;
}
`;

// X3D 4.1 GaussianSplats (cpu_raster SplatRender.hpp, ADR-0116):
// one quad per sorted index, written back to front; the EWA projection, conic, 3-sigma radius
// and spherical-harmonic colour are evaluated here; depth tested, not written.
const SPLAT_BATCH = 4096;
const SPLAT_WGSL = /* wgsl */`
struct Frame { view : mat4x4f, proj : mat4x4f, counts : vec3u, splatDepth : u32, viewport : vec4f };
@group(0) @binding(0) var<uniform> F : Frame;
struct Shape { s0 : vec4f, s1 : vec2f, placement : u32, sh : u32 };
struct Placement { a0 : vec4f, a1 : vec4f, a2 : vec4f };
@group(1) @binding(0) var<storage, read> order : array<vec2u>;
@group(1) @binding(1) var<storage, read> centres : array<vec4f>;
@group(1) @binding(2) var<storage, read> shapes : array<Shape>;
@group(1) @binding(3) var<storage, read> placements : array<Placement>;
@group(1) @binding(4) var<storage, read> sh : array<f32>;
struct VOut { @builtin(position) pos : vec4f, @location(0) @interpolate(flat) centre : vec2f,
  @location(1) @interpolate(flat) conic : vec3f,
  @location(2) @interpolate(flat) color : vec4f };
fn srgb(c : f32) -> f32 { let x = clamp(c, 0.0, 1.0); return select(1.055 * pow(x, 1.0 / 2.4) - 0.055, 12.92 * x, x <= 0.0031308); }
@vertex fn vs(@builtin(vertex_index) vi : u32, @builtin(instance_index) ii : u32) -> VOut {
  var o : VOut; o.pos = vec4f(2.0, 2.0, 2.0, 1.0);
  let index = order[ii * ${SPLAT_BATCH}u + vi / 4u].y;
  let centre = centres[index];
  let w = F.viewport.x; let h = F.viewport.y;
  let t = (F.view * vec4f(centre.xyz, 1.0)).xyz;
  let z = -t.z;
  if (z <= 1e-4 || centre.w <= 0.0) { return o; }
  let clip = F.proj * vec4f(t, 1.0);
  if (clip.w <= 1e-6) { return o; }
  var ndc = clip.xyz / clip.w;
  if (F.splatDepth != 0u) { ndc.z = ndc.z * 0.5 + 0.5; }
  if (ndc.z < 0.0 || ndc.z > 1.0) { return o; }
  let sx = (ndc.x * 0.5 + 0.5) * w; let sy = (ndc.y * 0.5 + 0.5) * h;
  let V = mat3x3f(F.view[0].xyz, F.view[1].xyz, F.view[2].xyz);
  let sp = shapes[index];
  let Sw = mat3x3f(vec3f(sp.s0.x, sp.s0.y, sp.s0.z), vec3f(sp.s0.y, sp.s0.w, sp.s1.x), vec3f(sp.s0.z, sp.s1.x, sp.s1.y));
  let fx = F.proj[0][0] * w * 0.5; let fy = F.proj[1][1] * h * 0.5;
  let dw = -F.proj[2].w / (clip.w * clip.w); // zero for orthographic views
  let j0 = vec3f(fx / clip.w, 0.0, fx * t.x * dw) * V;
  let j1 = vec3f(0.0, fy / clip.w, fy * t.y * dw) * V;
  let xx = dot(j0, Sw * j0); let b = dot(j0, Sw * j1); let yy = dot(j1, Sw * j1);
  // Convolve once per pixel at either sample count, preserving projected mass.
  let area2 = xx * yy - b * b;
  let a = xx + 0.3; let c = yy + 0.3;
  let det = a * c - b * b;
  if (!(area2 > 0.0 && det > 0.0)) { return o; }
  let opacity = centre.w * sqrt(area2 / det);
  if (!(opacity >= 1.0 / 255.0)) { return o; }
  let mid = 0.5 * (a + c);
  let r = ceil(3.0 * sqrt(mid + sqrt(max(0.0, mid * mid - det))));
  if (sx + r < 0.0 || sx - r > w || sy + r < 0.0 || sy - r > h) { return o; }
  // SplatProjection: the view direction in the splats' local frame (normalised model columns).
  let eye = -(transpose(V) * F.view[3].xyz);
  let placement = placements[sp.placement];
  var dir = vec3f(dot(placement.a0.xyz, centre.xyz - eye), dot(placement.a1.xyz, centre.xyz - eye), dot(placement.a2.xyz, centre.xyz - eye));
  dir = select(vec3f(0.0, 0.0, -1.0), normalize(dir), length(dir) > 0.0);
  let x = dir.x; let y = dir.y; let zz = dir.z;
  var basis = array<f32, 16>();
  basis[0] = 0.2820947917738781;
  let deg = u32(placement.a0.w);
  if (deg >= 1u) { basis[1] = -0.4886025119029199 * y; basis[2] = 0.4886025119029199 * zz; basis[3] = -0.4886025119029199 * x; }
  if (deg >= 2u) { basis[4] = 1.092548430592079 * x * y; basis[5] = -1.092548430592079 * y * zz;
    basis[6] = 0.3153915652525200 * (2.0 * zz * zz - x * x - y * y); basis[7] = -1.092548430592079 * x * zz;
    basis[8] = 0.5462742152960395 * (x * x - y * y); }
  if (deg >= 3u) { basis[9] = -0.5900435899266435 * y * (3.0 * x * x - y * y); basis[10] = 2.890611442640554 * x * y * zz;
    basis[11] = -0.4570457994644657 * y * (4.0 * zz * zz - x * x - y * y);
    basis[12] = 0.3731763325901154 * zz * (2.0 * zz * zz - 3.0 * x * x - 3.0 * y * y);
    basis[13] = -0.4570457994644657 * x * (4.0 * zz * zz - x * x - y * y); basis[14] = 1.445305721320277 * zz * (x * x - y * y);
    basis[15] = -0.5900435899266435 * x * (x * x - 3.0 * y * y); }
  var rgb = vec3f(0.5);
  for (var k = 0u; k < (deg + 1u) * (deg + 1u); k++) {
    let i = sp.sh + 3u * k;
    rgb += basis[k] * vec3f(sh[i], sh[i+1u], sh[i+2u]);
  }
  rgb = min(max(rgb, vec3f(0.0)), vec3f(1.0));
  if (placement.a1.w > 0.0) { rgb = vec3f(srgb(rgb.x), srgb(rgb.y), srgb(rgb.z)); }
  // The quad spans pixels floor(s - r) .. ceil(s + r) inclusive.
  let corner = vec2f(f32(vi & 1u), f32((vi >> 1u) & 1u));
  let lo = floor(vec2f(sx, sy) - r); let hi = ceil(vec2f(sx, sy) + r) + 1.0;
  let px = mix(lo, hi, corner);
  o.pos = vec4f(px.x / w * 2.0 - 1.0, px.y / h * 2.0 - 1.0, ndc.z, 1.0);
  o.centre = vec2f(sx, sy);
  o.conic = vec3f(c / det, -b / det, a / det);
  // Match the reference's byte source-over inputs (no half-byte ties).
  o.color = vec4f(floor(rgb * 255.0 + vec3f(0.5)) / 255.0, opacity);
  return o;
}
// SplatRender.hpp gaussian: native exp can disagree at byte boundaries.
fn gaussian(power : f32) -> f32 {
  const ln2 = 0.69314718056f;
  let k = u32(0.5 - power / ln2);
  let r = power + f32(k) * ln2;
  var p = 1.0f / 5040.0;
  p = p * r + 1.0 / 720.0;
  p = p * r + 1.0 / 120.0;
  p = p * r + 1.0 / 24.0;
  p = p * r + 1.0 / 6.0;
  p = p * r + 0.5;
  p = p * r + 1.0;
  return (p * r + 1.0) / f32(1u << k);
}
@fragment fn fs(v : VOut) -> @location(0) vec4f {
  // Use the pixel centre directly, independent of quad interpolation.
  let pixel = v.pos.xy - F.viewport.zw;
  let d = vec2f(pixel.x, F.viewport.y - pixel.y) - v.centre;
  let p = -0.5 * (v.conic.x * d.x * d.x + 2.0 * v.conic.y * d.x * d.y + v.conic.z * d.y * d.y);
  if (p > 0.0 || p < -4.5) { discard; }
  let a = min(0.99, v.color.a * gaussian(p));
  if (a < 1.0 / 255.0) { discard; }
  return vec4f(v.color.rgb, floor(a * 255.0 + 0.5) / 255.0);
}
`;

// ExtractTypes viewportRegion (truncating edges) and clipRegion (rounded edges), lower-left origin.
function viewportRegion(f, W, H, round = false) {
  const e = (x, n) => { const v = Math.min(1, Math.max(0, x)) * n; return round ? Math.round(v) : Math.trunc(v); };
  const l = e(f[0], W), r = e(f[1], W), b = e(f[2], H), t = e(f[3], H);
  return { x: l, y: b, width: Math.max(0, r - l), height: Math.max(0, t - b) };
}

// ---- small column-major mat4 helpers ----
const mul = (a, b) => { const o = new Float32Array(16);
  for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) {
    let s = 0; for (let k = 0; k < 4; k++) s += a[k * 4 + r] * b[c * 4 + k]; o[c * 4 + r] = s; }
  return o; };
function invert(m) {
  const a = Array.from(m), inv = new Float32Array(16);
  inv[0] = a[5]*a[10]*a[15]-a[5]*a[11]*a[14]-a[9]*a[6]*a[15]+a[9]*a[7]*a[14]+a[13]*a[6]*a[11]-a[13]*a[7]*a[10];
  inv[4] = -a[4]*a[10]*a[15]+a[4]*a[11]*a[14]+a[8]*a[6]*a[15]-a[8]*a[7]*a[14]-a[12]*a[6]*a[11]+a[12]*a[7]*a[10];
  inv[8] = a[4]*a[9]*a[15]-a[4]*a[11]*a[13]-a[8]*a[5]*a[15]+a[8]*a[7]*a[13]+a[12]*a[5]*a[11]-a[12]*a[7]*a[9];
  inv[12] = -a[4]*a[9]*a[14]+a[4]*a[10]*a[13]+a[8]*a[5]*a[14]-a[8]*a[6]*a[13]-a[12]*a[5]*a[10]+a[12]*a[6]*a[9];
  inv[1] = -a[1]*a[10]*a[15]+a[1]*a[11]*a[14]+a[9]*a[2]*a[15]-a[9]*a[3]*a[14]-a[13]*a[2]*a[11]+a[13]*a[3]*a[10];
  inv[5] = a[0]*a[10]*a[15]-a[0]*a[11]*a[14]-a[8]*a[2]*a[15]+a[8]*a[3]*a[14]+a[12]*a[2]*a[11]-a[12]*a[3]*a[10];
  inv[9] = -a[0]*a[9]*a[15]+a[0]*a[11]*a[13]+a[8]*a[1]*a[15]-a[8]*a[3]*a[13]-a[12]*a[1]*a[11]+a[12]*a[3]*a[9];
  inv[13] = a[0]*a[9]*a[14]-a[0]*a[10]*a[13]-a[8]*a[1]*a[14]+a[8]*a[2]*a[13]+a[12]*a[1]*a[10]-a[12]*a[2]*a[9];
  inv[2] = a[1]*a[6]*a[15]-a[1]*a[7]*a[14]-a[5]*a[2]*a[15]+a[5]*a[3]*a[14]+a[13]*a[2]*a[7]-a[13]*a[3]*a[6];
  inv[6] = -a[0]*a[6]*a[15]+a[0]*a[7]*a[14]+a[4]*a[2]*a[15]-a[4]*a[3]*a[14]-a[12]*a[2]*a[7]+a[12]*a[3]*a[6];
  inv[10] = a[0]*a[5]*a[15]-a[0]*a[7]*a[13]-a[4]*a[1]*a[15]+a[4]*a[3]*a[13]+a[12]*a[1]*a[7]-a[12]*a[3]*a[5];
  inv[14] = -a[0]*a[5]*a[14]+a[0]*a[6]*a[13]+a[4]*a[1]*a[14]-a[4]*a[2]*a[13]-a[12]*a[1]*a[6]+a[12]*a[2]*a[5];
  inv[3] = -a[1]*a[6]*a[11]+a[1]*a[7]*a[10]+a[5]*a[2]*a[11]-a[5]*a[3]*a[10]-a[9]*a[2]*a[7]+a[9]*a[3]*a[6];
  inv[7] = a[0]*a[6]*a[11]-a[0]*a[7]*a[10]-a[4]*a[2]*a[11]+a[4]*a[3]*a[10]+a[8]*a[2]*a[7]-a[8]*a[3]*a[6];
  inv[11] = -a[0]*a[5]*a[11]+a[0]*a[7]*a[9]+a[4]*a[1]*a[11]-a[4]*a[3]*a[9]-a[8]*a[1]*a[7]+a[8]*a[3]*a[5];
  inv[15] = a[0]*a[5]*a[10]-a[0]*a[6]*a[9]-a[4]*a[1]*a[10]+a[4]*a[2]*a[9]+a[8]*a[1]*a[6]-a[8]*a[2]*a[5];
  const det = a[0]*inv[0]+a[1]*inv[4]+a[2]*inv[8]+a[3]*inv[12];
  for (let i = 0; i < 16; i++) inv[i] /= det || 1;
  return inv;
}
const transpose = m => { const o = new Float32Array(16);
  for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) o[c * 4 + r] = m[r * 4 + c]; return o; };
const xformPoint = (m, p) => [0, 1, 2].map(r => m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r]);
const xformDir = (m, d) => [0, 1, 2].map(r => m[r] * d[0] + m[4 + r] * d[1] + m[8 + r] * d[2]);

// Rows of the world-to-eye rotations in CubeFace order (-Z, +Z, +X, -X, +Y, -Y).
function cubeFaceViews(origin) {
  return [
    [[1, 0, 0], [0, 1, 0], [0, 0, 1]], [[-1, 0, 0], [0, 1, 0], [0, 0, -1]],
    [[0, 0, 1], [0, 1, 0], [-1, 0, 0]], [[0, 0, -1], [0, 1, 0], [1, 0, 0]],
    [[1, 0, 0], [0, 0, 1], [0, -1, 0]], [[1, 0, 0], [0, 0, -1], [0, 1, 0]],
  ].map(rows => {
    const view = new Float32Array(16);
    rows.forEach((axis, r) => {
      for (let i = 0; i < 3; i++) view[4 * i + r] = axis[i];
      view[12 + r] = -axis.reduce((sum, v, i) => sum + v * origin[i], 0);
    });
    view[15] = 1;
    return view;
  });
}

// ShadowMap.hpp. Round each multiply and add to binary32: a last-bit change
// in a projected coordinate can select the neighbouring depth texel.
const f32 = Math.fround;
const shadowEnabled = l => l.shadows && l.shadow_intensity > 0;
function mul32(a, b) {
  const out = new Float32Array(16);
  for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) {
    for (let k = 0; k < 4; k++) out[c * 4 + r] += f32(a[k * 4 + r] * b[c * 4 + k]);
  }
  return out;
}
function rowDot3(m, r, v, i = 0) {
  const xy = f32(f32(m[r] * v[i]) + f32(m[4 + r] * v[i + 1]));
  return f32(xy + f32(m[8 + r] * v[i + 2]));
}
function shadowBounds({ model, mesh }) {
  const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
  const p = mesh.positions;
  const coord = (i, r) => f32(rowDot3(model, r, p, i) + model[12 + r]);
  for (let i = 0; i < p.length; i += 3) {
    const x = coord(i, 0), y = coord(i, 1), z = coord(i, 2);
    if (!Number.isFinite(x) || !Number.isFinite(y) || !Number.isFinite(z)) continue;
    lo[0] = Math.min(lo[0], x); lo[1] = Math.min(lo[1], y); lo[2] = Math.min(lo[2], z);
    hi[0] = Math.max(hi[0], x); hi[1] = Math.max(hi[1], y); hi[2] = Math.max(hi[2], z);
  }
  return { lo, hi };
}

function shadowRotation(axis) {
  const unit = v => {
    const n = f32(Math.sqrt(v.reduce((s, x) => f32(s + f32(x * x)), 0)));
    return n > 1e-12 ? v.map(x => f32(x / n)) : v;
  };
  const cross = (a, b) => [0, 1, 2].map(i => {
    const j = (i + 1) % 3, k = (i + 2) % 3;
    return f32(f32(a[j] * b[k]) - f32(a[k] * b[j]));
  });
  const d = unit(axis);
  const s = unit(cross(d, Math.abs(d[1]) > f32(0.99) ? [1, 0, 0] : [0, 1, 0]));
  const u = cross(s, d);
  return new Float32Array([s[0], u[0], -d[0], 0, s[1], u[1], -d[1], 0, s[2], u[2], -d[2], 0, 0, 0, 0, 1]);
}

function shadowFrusta(l, scoped) {
  const translate = p => new Float32Array([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -p[0], -p[1], -p[2], 1]);
  const proj = new Float32Array(16);
  if (l.type === C.X3D_LIGHT_DIRECTIONAL) {
    const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
    for (const draw of scoped) {
      const bounds = draw.bounds ??= shadowBounds(draw.it);
      for (let i = 0; i < 3; i++) {
        lo[i] = Math.min(lo[i], bounds.lo[i]); hi[i] = Math.max(hi[i], bounds.hi[i]);
      }
    }
    const r = f32(f32(Math.hypot(...hi.map((v, i) => f32(v - lo[i])))) * (0.5 * 65 / 64));
    if (!(r > 0 && Number.isFinite(r) && Number.isFinite(f32(1 / r)) && Math.hypot(...l.direction) > 0)) return [];
    const center = lo.map((v, i) => f32(v + hi[i]) * 0.5);
    proj[0] = proj[5] = 1 / r;
    proj[10] = -0.5 / r; proj[14] = 0.5; proj[15] = 1;
    return [{ view: mul32(shadowRotation(l.direction), translate(center)), proj }];
  }
  const near = f32(l.radius / 4096);
  if (!(near > 0 && Number.isFinite(near))) return [];
  const frame = mul32(l.world_to_falloff, translate(l.location));
  proj[0] = proj[5] = 1;
  proj[10] = -4096 / 4095; proj[11] = -1; proj[14] = near * proj[10];
  if (l.type === C.X3D_LIGHT_SPOT && l.cut_off_angle < f32(1.4)) {
    const axis = [0, 1, 2].map(r => rowDot3(frame, r, l.direction));
    if (!(l.cut_off_angle > 0 && Math.hypot(...axis) > 0)) return [];
    proj[0] = proj[5] = 1 / f32(Math.tan(l.cut_off_angle));
    if (!Number.isFinite(proj[0])) return [];
    return [{ view: mul32(shadowRotation(axis), frame), proj }];
  }
  return cubeFaceViews([0, 0, 0]).map(rotation => ({ view: mul32(rotation, frame), proj }));
}

// §18.2.2 whether a decoded image carries alpha, as the CPU decoders report it: a PNG by its colour
// type (grey+alpha, RGBA) or a tRNS chunk, a JPEG never; any other format by a pixel alpha below 255.
function imageAlpha(bytes, rgba) {
  const png = [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a];
  if (bytes.length > 33 && png.every((v, i) => bytes[i] === v)) {
    const type = bytes[25];
    if (type === 4 || type === 6) return true;
    for (let o = 8; o + 8 <= bytes.length;) {
      const len = (bytes[o] << 24 | bytes[o + 1] << 16 | bytes[o + 2] << 8 | bytes[o + 3]) >>> 0;
      const tag = String.fromCharCode(bytes[o + 4], bytes[o + 5], bytes[o + 6], bytes[o + 7]);
      if (tag === 'tRNS') return true;
      if (tag === 'IDAT' || tag === 'IEND') return false;
      o += 12 + len;
    }
    return false;
  }
  if (bytes[0] === 0xff && bytes[1] === 0xd8) return false;
  for (let i = 3; i < rgba.length; i += 4) if (rgba[i] !== 255) return true;
  return false;
}

// ImageBitmap cannot unpack a DDS cube. Match DdsDecode.hpp's top mip,
// including BC1/2/3 interpolation in integer space before sRGB conversion.
function ddsBlock(data, offset, bc, palette, alpha, pixels) {
  const color = offset + (bc === 1 ? 0 : 8);
  const a = data.getUint16(color, true), b = data.getUint16(color + 2, true);
  const four = bc !== 1 || a > b;
  for (let c = 0; c < 3; c++) {
    const shift = c === 0 ? 11 : c === 1 ? 5 : 0, mask = c === 1 ? 63 : 31;
    palette[c] = ((a >> shift) & mask) * 255 / mask;
    palette[4 + c] = ((b >> shift) & mask) * 255 / mask;
    const x = palette[c], y = palette[4 + c];
    palette[8 + c] = four ? (2 * x + y) / 3 : (x + y) / 2;
    palette[12 + c] = four ? (x + 2 * y) / 3 : 0;
  }
  if (bc === 3) {
    const x = data.getUint8(offset), y = data.getUint8(offset + 1);
    alpha[0] = x; alpha[1] = y; alpha[6] = 0; alpha[7] = 255;
    const n = x > y ? 7 : 5;
    for (let i = 1; i < n; i++) alpha[i + 1] = ((n - i) * x + i * y) / n;
  }
  const indices = data.getUint32(color + 4, true);
  for (let i = 0; i < 16; i++) {
    const k = (indices >>> (2 * i)) & 3;
    for (let c = 0; c < 3; c++) pixels[4 * i + c] = palette[4 * k + c];
    let opacity = !four && k === 3 ? 0 : 255;
    if (bc === 2) opacity = ((data.getUint8(offset + (i >> 1)) >> (4 * (i & 1))) & 15) * 17;
    if (bc === 3) {
      const bit = 3 * i;
      opacity = alpha[(data.getUint16(offset + 2 + (bit >> 3), true) >> (bit & 7)) & 7];
    }
    pixels[4 * i + 3] = opacity;
  }
}

function ddsCube(bytes, limit) {
  const data = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const word = i => data.getUint32(i, true);
  if (bytes.length < 128 || word(4) !== 124 || word(76) !== 32) return;
  const w = word(16), h = word(12), levels = Math.max(1, word(28)), flags = word(80), caps = word(112);
  if (!w || !h || w > limit || h > limit || levels > 32 - Math.clz32(Math.max(w, h))) return;
  let faces = caps & 0x200 ? caps & 0xfc00 : 0, offset = 128, bc = 0, stride = word(88) / 8;
  let masks = [word(92), word(96), word(100), flags & 1 ? word(104) : 0];
  if (flags & 4) {
    const code = String.fromCharCode(...bytes.subarray(84, 88));
    if (code === 'DX10') {
      if (bytes.length < 148 || word(132) !== 3 || word(140) !== 1) return;
      offset = 148;
      if (word(136) & 4) faces = 0xfc00;
      const format = word(128);
      stride = 4;
      if ([71, 72, 74, 75, 77, 78].includes(format)) bc = 1 + Math.floor((format - 71) / 3);
      else if ([28, 29].includes(format)) masks = [0xff, 0xff00, 0xff0000, 0xff000000];
      else if ([87, 91, 88, 93].includes(format)) masks = [0xff0000, 0xff00, 0xff, format === 88 || format === 93 ? 0 : 0xff000000];
      else return;
    } else {
      bc = { DXT1: 1, DXT2: 2, DXT3: 2, DXT4: 3, DXT5: 3 }[code];
      if (!bc) return;
    }
  } else if (!(flags & 0x20040) || ![1, 2, 3, 4].includes(stride)) return;
  if (bc) stride = bc === 1 ? 8 : 16;
  const size = (x, y) => stride * (bc ? Math.ceil(x / 4) * Math.ceil(y / 4) : x * y);
  const top = size(w, h);
  if (offset + top > bytes.length) return;
  if ((!faces && !(caps & 0x200)) || (caps & 0x200000)) return null; // A decoded flat image or volume.
  let chain = 0;
  for (let i = 0; i < levels; i++) chain += size(Math.max(1, w >> i), Math.max(1, h >> i));
  // DDS stores +X, -X, +Y, -Y, +Z, -Z. Mirror Z into CubeFace order
  // (front, back, right, left, top, bottom) and flip each face bottom-up.
  const order = [2, 3, 4, 5, 0, 1], present = order.filter((_, i) => faces & (0x400 << i));
  // Validate the last present top mip and bound all six RGBA8 layers before allocating.
  if (!present.length || offset + (present.length - 1) * chain + top > bytes.length || w * h * 6 * 4 > 2 ** 30) return;
  const rgba = new Array(6);
  if (present.length < 6) rgba.fill(new Uint8Array(w * h * 4).fill(255));
  const palette = new Uint8Array(16), alpha = new Uint8Array(8), pixels = new Uint8Array(64);
  if ((flags & 0x20000) && !(flags & 0x40)) masks[1] = masks[2] = masks[0];
  const shifts = masks.map(m => 31 - Math.clz32(m & -m)), max = masks.map((m, i) => m >>> shifts[i]);
  for (const face of present) {
    const out = rgba[face] = new Uint8Array(w * h * 4);
    if (bc) {
      let at = offset;
      for (let y = 0; y < h; y += 4) for (let x = 0; x < w; x += 4) {
        ddsBlock(data, at, bc, palette, alpha, pixels);
        at += stride;
        for (let r = 0; r < 4 && y + r < h; r++)
          out.set(pixels.subarray(16 * r, 16 * r + 4 * Math.min(4, w - x)), 4 * ((h - 1 - y - r) * w + x));
      }
    } else {
      let at = offset;
      for (let y = h - 1; y >= 0; y--) for (let x = 0; x < w; x++) {
        let pixel = 0;
        for (let i = 0; i < stride; i++) pixel |= bytes[at++] << (i * 8);
        for (let c = 0; c < 4; c++) {
          const value = (pixel & masks[c]) >>> shifts[c];
          out[4 * (y * w + x) + c] = max[c] ? Math.round(value * 255 / max[c]) : c === 3 ? 255 : 0;
        }
      }
    }
    offset += chain;
  }
  return { width: w, height: h, rgba };
}

// Stable LSD radix sort. Each lane owns a contiguous tile of pairs. A
// digit-major exclusive scan gives every tile a disjoint output interval
// for each digit, independent of workgroup execution order.
const SPLAT_SORT_WGSL = /* wgsl */`
struct Params { step : u32, tiles : u32, capacity : u32, depth : u32 };
@group(0) @binding(0) var<uniform> params : Params;
@group(0) @binding(1) var<uniform> eye : vec3f;
@group(0) @binding(2) var<storage, read> centres : array<vec4f>;
@group(0) @binding(3) var<storage, read_write> src : array<vec2u>;
@group(0) @binding(4) var<storage, read_write> dst : array<vec2u>;
@group(0) @binding(5) var<storage, read_write> offsets : array<u32>;
struct Stops { left : u32, right : u32 };
@group(0) @binding(6) var<storage, read_write> scratch : array<Stops>;

@compute @workgroup_size(256)
fn keys(@builtin(global_invocation_id) gid : vec3u) {
  let i = gid.x;
  if (i >= arrayLength(&src)) { return; }
  // Nonnegative binary32 distances are already monotone unsigned keys.
  // Preserve the separate rounded squares and additions of projectSplats.
  let d = centres[i].xyz - eye;
  let square = abs(d * d);
  let xy = abs(square.x + square.y);
  src[i] = vec2u(bitcast<u32>(xy + square.z), i);
}

const TILE = 128u;
fn digit(key : u32) -> u32 {
  return 15u - ((key >> (4u * params.step)) & 15u);
}

@compute @workgroup_size(64)
fn histogram(@builtin(global_invocation_id) gid : vec3u) {
  let tile = gid.x;
  if (tile >= params.tiles) { return; }
  let end = min((tile + 1u) * TILE, arrayLength(&src));
  var counts : array<u32, 16>;
  for (var i = tile * TILE; i < end; i++) { counts[digit(src[i].x)]++; }
  for (var d = 0u; d < 16u; d++) { offsets[d * params.tiles + tile] = counts[d]; }
}

// Inclusive scan of per-lane totals, also used by the tie partitions.
var<workgroup> sums : array<vec2u, 256>;
fn scan(lane : u32, value : vec2u) -> vec2u {
  var sum = value;
  for (var stride = 1u; stride < 256u; stride *= 2u) {
    sums[lane] = sum;
    workgroupBarrier();
    if (lane >= stride) { sum += sums[lane - stride]; }
    workgroupBarrier();
  }
  sums[lane] = sum;
  workgroupBarrier();
  return sum - value;
}

@compute @workgroup_size(256)
fn prefix(@builtin(local_invocation_index) lane : u32) {
  // Digit-major layout includes the bases of all preceding (larger) digits.
  let n = 16u * params.tiles;
  let begin = lane * n / 256u;
  let end = (lane + 1u) * n / 256u;
  var total = 0u;
  for (var i = begin; i < end; i++) { total += offsets[i]; }
  var pos = scan(lane, vec2u(total, 0u)).x;
  for (var i = begin; i < end; i++) {
    let count = offsets[i];
    offsets[i] = pos;
    pos += count;
  }
}

@compute @workgroup_size(64)
fn scatter(@builtin(global_invocation_id) gid : vec3u) {
  let tile = gid.x;
  if (tile >= params.tiles) { return; }
  var pos : array<u32, 16>;
  for (var d = 0u; d < 16u; d++) { pos[d] = offsets[d * params.tiles + tile]; }
  let end = min((tile + 1u) * TILE, arrayLength(&src));
  for (var i = tile * TILE; i < end; i++) {
    let pair = src[i];
    let d = digit(pair.x);
    dst[pos[d]] = pair;
    pos[d]++;
  }
}

// Equal keys have no index comparator in SplatProjection.hpp. Recover just
// their positions in libstdc++'s partition order. The radix result stays in
// src, and dst is reused for the permutation in original placement order.
const TIED = 0x80000000u;
const SMALL = 1024u;
struct Jobs { leaves : atomic<u32>, ranges : array<vec3u> };
@group(0) @binding(7) var<storage, read_write> jobs : Jobs;

// The next level's dispatch arguments are separate from the current
// indirect buffer. Only the x count is incremented, y and z stay at one.
@group(0) @binding(8) var<storage, read_write> nextLevel : array<atomic<u32>>;
fn enqueue(lo : u32, hi : u32, depth : u32) {
  var slot : u32;
  if (hi - lo <= SMALL || depth == params.depth) {
    slot = 2u * params.capacity + atomicAdd(&jobs.leaves, 1u);
  } else {
    slot = (depth % 2u) * params.capacity + atomicAdd(&nextLevel[3u * depth], 1u);
  }
  jobs.ranges[slot] = vec3u(lo, hi, depth);
}

@compute @workgroup_size(256)
fn ties(@builtin(global_invocation_id) gid : vec3u) {
  let i = gid.x;
  let n = arrayLength(&src);
  if (i >= n) { return; }
  let pair = src[i];
  let tied = (i > 0u && src[i-1u].x == pair.x) || (i+1u < n && src[i+1u].x == pair.x);
  dst[pair.y] = vec2u(pair.x, pair.y | select(0u, TIED, tied));
  if (i == 0u) { enqueue(0u, n, 0u); }
}

fn exchange(i : u32, j : u32) {
  let t = dst[i];
  dst[i] = dst[j];
  dst[j] = t;
}

fn movePivot(lo : u32, hi : u32) -> u32 {
  let a = lo+1u; let b = (lo+hi)/2u; let c = hi-1u;
  let x = dst[a].x; let y = dst[b].x; let z = dst[c].x;
  var p = b;
  if (x > y) {
    if (y <= z) { p = select(a, c, x > z); }
  } else if (x > z) { p = a; }
  else if (y > z) { p = c; }
  exchange(lo, p);
  return dst[lo].x;
}

// One workgroup per large range. List the positions at which each end's
// scan would stop. Pair them in opposite order up to the crossing. The cut
// is the first unmatched left stop or the last position swapped from the right.
var<workgroup> pivot : u32;
var<workgroup> cut : atomic<u32>;
var<workgroup> marked : atomic<u32>;
@compute @workgroup_size(256)
fn partitionRange(@builtin(workgroup_id) group : vec3u, @builtin(local_invocation_index) lane : u32) {
  let level = params.step;
  let bounds = jobs.ranges[(level % 2u) * params.capacity + group.x];
  let lo = bounds.x; let hi = bounds.y;
  if (lane == 0u) {
    pivot = movePivot(lo, hi);
    atomicStore(&cut, hi);
  }
  storageBarrier();
  workgroupBarrier();
  let width = (hi - lo - 1u + 255u) / 256u;
  let begin = lo + 1u + lane * width;
  let end = min(hi, begin + width);
  var counts = vec2u(0u);
  var flags = 0u;
  for (var i = begin; i < end; i++) {
    let pair = dst[i];
    counts += vec2u(u32(pair.x <= pivot), u32(pair.x >= pivot));
    flags |= pair.y;
  }
  if (lane == 0u) { flags |= dst[lo].y; }
  if ((flags & TIED) != 0u) { atomicOr(&marked, 1u); }
  let pos = scan(lane, counts);
  let total = sums[255];
  var left = lo + pos.x;
  var right = lo + total.y - pos.y;
  for (var i = begin; i < end; i++) {
    let key = dst[i].x;
    if (key <= pivot) { scratch[left].left = i; left++; }
    if (key >= pivot) { right--; scratch[right].right = i; }
  }
  storageBarrier();
  var first = hi;
  for (var j = lane; j < total.x; j += 256u) {
    let a = scratch[lo+j].left;
    var b = lo;
    if (j < total.y) { b = scratch[lo+j].right; }
    if (a < b) { exchange(a, b); }
    first = min(first, max(a, b));
  }
  atomicMin(&cut, first);
  workgroupBarrier();
  if (lane == 0u && atomicLoad(&marked) != 0u) {
    let mid = atomicLoad(&cut);
    enqueue(lo, mid, level+1u);
    enqueue(mid, hi, level+1u);
  }
}

// The depth guard of the reference introsort switches to a min-heap.
// Equal children select the right child, even when sifting an equal parent.
fn sift(lo : u32, top : u32, end : u32) {
  var i = top;
  while (2u*i + 1u < end) {
    var c = 2u*i + 1u;
    if (c+1u < end && dst[lo+c+1u].x <= dst[lo+c].x) { c++; }
    exchange(lo+i, lo+c);
    i = c;
  }
  while (i > top) {
    let p = (i-1u)/2u;
    if (dst[lo+p].x <= dst[lo+i].x) { break; }
    exchange(lo+p, lo+i);
    i = p;
  }
}

@compute @workgroup_size(64)
fn finishTies(@builtin(global_invocation_id) gid : vec3u) {
  if (gid.x >= atomicLoad(&jobs.leaves)) { return; }
  var current = jobs.ranges[2u * params.capacity + gid.x];
  // Process the smaller half first, so 1024 / 2^6 reaches the 16-key leaf.
  var stack : array<vec3u, 6>;
  var size = 0u;
  loop {
    let lo = current.x; let hi = current.y; let depth = current.z;
    var i = lo;
    while (i < hi && (dst[i].y & TIED) == 0u) { i++; }
    if (i < hi) {
      if (hi - lo <= 16u) {
        // Stable insertion within a leaf: count predecessors of each tie.
        for (var a = i; a < hi; a++) {
          let pair = dst[a];
          if ((pair.y & TIED) == 0u) { continue; }
          var rank = lo;
          for (var b = lo; b < hi; b++) {
            let key = dst[b].x;
            rank += u32(key > pair.x || (key == pair.x && b < a));
          }
          src[rank].y = pair.y & ~TIED;
        }
      } else if (depth == params.depth) {
        let n = hi - lo;
        for (var p = n/2u; p > 0u; p--) { sift(lo, p-1u, n); }
        for (var p = n-1u; p > 0u; p--) { exchange(lo, lo+p); sift(lo, 0u, p); }
        for (var p = lo; p < hi; p++) { src[p].y = dst[p].y & ~TIED; }
      } else {
        let key = movePivot(lo, hi);
        var a = lo+1u; var b = hi-1u;
        loop {
          while (dst[a].x > key) { a++; }
          while (dst[b].x < key) { b--; }
          if (a >= b) { break; }
          exchange(a, b);
          a++; b--;
        }
        let l = vec3u(lo, a, depth+1u); let r = vec3u(a, hi, depth+1u);
        let smaller = a-lo < hi-a;
        stack[size] = select(l, r, smaller);
        size++;
        current = select(r, l, smaller);
        continue;
      }
    }
    if (size == 0u) { break; }
    size--;
    current = stack[size];
  }
}
`;

function splatSortPipelines(device) {
  const module = device.createShaderModule({ label: 'splat-sort', code: SPLAT_SORT_WGSL });
  const group = device.createBindGroupLayout({ entries:
    ['uniform', 'uniform', 'read-only-storage', 'storage', 'storage', 'storage', 'storage', 'storage', 'storage'].map((type, binding) =>
      ({ binding, visibility: GPUShaderStage.COMPUTE, buffer: { type, hasDynamicOffset: binding === 0 } })) });
  const layout = device.createPipelineLayout({ bindGroupLayouts: [group] });
  const pipelines = { group };
  for (const entryPoint of ['keys', 'histogram', 'prefix', 'scatter', 'ties', 'partitionRange', 'finishTies'])
    pipelines[entryPoint] = device.createComputePipeline({ layout, compute: { module, entryPoint } });
  return pipelines;
}

function gpuSplatSort(device, pipelines, count, buffers, storage) {
  const tiles = Math.ceil(count / 128), capacity = Math.ceil(count / 1024), depth = 2 * (31 - Math.clz32(count));
  // At most capacity disjoint large ranges at any depth, each producing
  // at most two terminal jobs. Only adjacent levels need separate queues.
  const leaves = Math.min(count, 1 + 2 * capacity * depth);
  const [order, centres] = buffers;
  const tmp = storage(8 * count), offsets = storage(16 * tiles * 4), scratch = storage(8 * count);
  const jobs = storage((1 + 2 * capacity + leaves) * 16);
  const init = new Uint32Array(3 * Math.max(1, depth));
  for (let i = 0; i < depth; i++) init.set([0, 1, 1], 3 * i);
  const dispatch = [0, 1].map(() => device.createBuffer({ size: init.byteLength,
    usage: GPUBufferUsage.INDIRECT | GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST }));
  buffers.push(...dispatch);
  const stride = Math.max(16, device.limits.minUniformBufferOffsetAlignment);
  const params = device.createBuffer({ size: Math.max(8, depth) * stride, usage: GPUBufferUsage.UNIFORM, mappedAtCreation: true });
  const u = new Uint32Array(params.getMappedRange());
  for (let i = 0; i < Math.max(8, depth); i++) u.set([i, tiles, capacity, depth], i * stride / 4);
  params.unmap();
  const camera = device.createBuffer({ size: 16, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
  buffers.push(params, camera);
  const groups = [[order, tmp, 0], [tmp, order, 0], [order, tmp, 1]].map(([a, b, out]) => device.createBindGroup({ layout: pipelines.group,
    entries: [params, camera, centres, a, b, offsets, scratch, jobs, dispatch[out]].map((buffer, binding) =>
      ({ binding, resource: { buffer, size: binding === 0 ? 16 : buffer.size } })) }));
  return (encoder, eye) => {
    device.queue.writeBuffer(camera, 0, eye);
    encoder.clearBuffer(jobs, 0, 4);
    for (const buf of dispatch) device.queue.writeBuffer(buf, 0, init);
    const pass = encoder.beginComputePass();
    const run = (pipeline, n) => { pass.setPipeline(pipeline); pass.dispatchWorkgroups(n); };
    pass.setBindGroup(0, groups[0], [0]);
    run(pipelines.keys, Math.ceil(count / 256));
    for (let i = 0; i < 8; i++) {
      pass.setBindGroup(0, groups[i % 2], [i * stride]);
      run(pipelines.histogram, Math.ceil(tiles / 64));
      run(pipelines.prefix, 1);
      run(pipelines.scatter, Math.ceil(tiles / 64));
    }
    if (count > 16) {
      pass.setBindGroup(0, groups[0], [0]);
      run(pipelines.ties, Math.ceil(count / 256));
      if (count > 1024) for (let i = 0; i < depth; i++) {
        pass.setBindGroup(0, groups[i % 2 ? 0 : 2], [i * stride]);
        pass.setPipeline(pipelines.partitionRange);
        pass.dispatchWorkgroupsIndirect(dispatch[i % 2], 12 * i);
      }
      run(pipelines.finishTies, Math.ceil(leaves / 64));
    }
    pass.end();
  };
}

// Mat4::inverse for an affine view. Keep the binary32 rounding of the cofactor
// expansion, including the reciprocal: a last-bit change can break a tie.
function splatEye(m) {
  const term = (i, j, k) => f32(f32(m[i] * m[j]) * m[k]);
  const minor = (a, b, c, d) => f32(f32(m[a] * m[b]) - f32(m[c] * m[d]));
  const det = f32(f32(f32(m[0] * minor(5, 10, 9, 6)) + f32(m[1] * minor(8, 6, 4, 10))) +
    f32(m[2] * minor(4, 9, 8, 5)));
  const eye = new Float32Array(3);
  if (det) for (let i = 0; i < 3; i++) {
    const a = i === 0 ? 4 : 0, b = i === 2 ? 4 : 8;
    let v = f32(term(a, b + 2, 13) - term(a, b + 1, 14));
    v = f32(v + term(b, a + 1, 14));
    v = f32(v - term(b, a + 2, 13));
    v = f32(v - term(12, a + 1, b + 2));
    v = f32(v + term(12, a + 2, b + 1));
    eye[i] = v * f32((i === 1 ? -1 : 1) / det);
  }
  return eye;
}

// SplatProjection.hpp compares squared camera distances with std::sort.
// libstdc++ partitions before the final stable insertion sort, so ties do
// not in general follow mesh order. Mirror its pivot and heap tie choices.
function cpuSplatOrder(centres, eye, pairs) {
  const n = pairs.length / 2;
  const distances = new Float32Array(pairs.buffer);
  for (let i = 0; i < n; i++) {
    const x = f32(centres[4*i] - eye[0]), y = f32(centres[4*i+1] - eye[1]), z = f32(centres[4*i+2] - eye[2]);
    distances[2*i] = f32(f32(x*x) + f32(y*y)) + f32(z*z);
    pairs[2*i+1] = i;
  }
  const key = i => pairs[2*i];
  const swap = (i, j) => {
    const k = pairs[2*i], v = pairs[2*i+1];
    pairs[2*i] = pairs[2*j]; pairs[2*i+1] = pairs[2*j+1];
    pairs[2*j] = k; pairs[2*j+1] = v;
  };
  function heap(lo, len) {
    function sift(top, end) {
      let i = top;
      while (2*i + 1 < end) {
        let c = 2*i + 1;
        if (c + 1 < end && key(lo+c+1) <= key(lo+c)) c++;
        swap(lo+i, lo+c); i = c;
      }
      while (i > top) {
        const p = (i - 1) >> 1;
        if (key(lo+p) <= key(lo+i)) break;
        swap(lo+p, lo+i); i = p;
      }
    }
    for (let i = len >> 1; i > 0; i--) sift(i-1, len);
    while (--len) { swap(lo, lo+len); sift(0, len); }
  }
  function sort(lo, hi, depth) {
    while (hi - lo > 16) {
      if (!depth--) return heap(lo, hi-lo);
      const a = lo+1, b = (lo+hi) >> 1, c = hi-1;
      const x = key(a), y = key(b), z = key(c);
      swap(lo, x > y ? (y > z ? b : x > z ? c : a) : (x > z ? a : y > z ? c : b));
      const pivot = key(lo);
      let i = a, j = c;
      for (;;) {
        while (key(i) > pivot) i++;
        while (key(j) < pivot) j--;
        if (i >= j) break;
        swap(i++, j--);
      }
      sort(i, hi, depth);
      hi = i;
    }
    for (let i = lo+1; i < hi; i++)
      for (let j = i; j > lo && key(j) > key(j-1); j--) swap(j, j-1);
  }
  sort(0, n, 2 * (31 - Math.clz32(n)));
}

export async function requestDevice() {
  if (!navigator.gpu) throw new Error('WebGPU is not available');
  const adapter = await navigator.gpu.requestAdapter();
  if (!adapter) throw new Error('no WebGPU adapter');
  // Large SH streams can exceed WebGPU's default 128 MiB per binding.
  const size = Math.min(adapter.limits.maxStorageBufferBindingSize, adapter.limits.maxBufferSize);
  return adapter.requestDevice({ requiredLimits: { maxStorageBufferBindingSize: size, maxBufferSize: adapter.limits.maxBufferSize } });
}

export class X3DWebGPUView {
  /** Draws `browser` into colour targets of `format`; `render(view)` encodes one frame. */
  // options.clearColor: the colour without a Background (cpu_raster's 0.10 0.12 0.18).
  // options.fitCamera: frame the scene as cpu_raster does when no Viewpoint is bound.
  constructor(device, browser, format = 'rgba8unorm', options = {}) {
    this.device = device; this.browser = browser; this.format = format;
    this.options = { clearColor: [0.10, 0.12, 0.18], fitCamera: true, ...options };
    // options.samples 4: 4x MSAA at the standard sample positions, as cpu_raster --samples 4.
    this.samples = this.options.samples === 4 ? 4 : 1;
    // Shader module, layouts and pipelines are shared by every view on a device.
    let shared = SHARED.get(device);
    if (!shared) {
      const frameLayout = device.createBindGroupLayout({ entries: [{ binding: 0, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: {} },
        { binding: 1, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'unfilterable-float' } },
        { binding: 2, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'unfilterable-float' } },
        { binding: 3, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'read-only-storage' } },
        { binding: 4, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'read-only-storage' } },
        { binding: 5, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'unfilterable-float', viewDimension: '2d-array' } },
        { binding: 6, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'depth', viewDimension: '2d-array' } },
        { binding: 7, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'read-only-storage' } },
        { binding: 8, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'read-only-storage' } }] });
      const itemLayout = device.createBindGroupLayout({ entries: [{ binding: 0, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: { hasDynamicOffset: true, minBindingSize: ITEM_BYTES } }] });
      const texLayout = device.createBindGroupLayout({ entries: [
        { binding: 0, visibility: GPUShaderStage.FRAGMENT, buffer: {} },
        ...Array.from({ length: SLOTS }, (_, i) => ({ binding: i + 1, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'unfilterable-float', viewDimension: '2d-array' } }))] });
      const primLayout = device.createBindGroupLayout({ entries: [0, 1, 2].map(binding => ({ binding,
        visibility: GPUShaderStage.VERTEX | (binding === 0 ? GPUShaderStage.FRAGMENT : 0), buffer: { type: 'read-only-storage' } })) });
      shared = { module: device.createShaderModule({ label: 'surface', code: WGSL }), frameLayout, itemLayout, texLayout, primLayout,
        primPipelineLayout: device.createPipelineLayout({ bindGroupLayouts: [frameLayout, itemLayout, texLayout, primLayout] }),
        layout: device.createPipelineLayout({ bindGroupLayouts: [frameLayout, itemLayout, texLayout] }), pipelines: new Map() };
      const bgModule = device.createShaderModule({ label: 'background', code: BG_WGSL });
      shared.bgLayout = device.createBindGroupLayout({ entries: [{ binding: 0, visibility: GPUShaderStage.FRAGMENT, buffer: {} },
        { binding: 1, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'unfilterable-float' } }] });
      shared.bgPipelines = new Map();
      const clearModule = device.createShaderModule({ label: 'clear', code: CLEAR_WGSL });
      shared.clearPipelines = new Map();
      shared.clearPipeline = (fmt, n) => {
        let p = shared.clearPipelines.get(`${fmt}:${n}`);
        if (!p) shared.clearPipelines.set(`${fmt}:${n}`, p = device.createRenderPipeline({ multisample: { count: n }, layout: 'auto',
          vertex: { module: clearModule, entryPoint: 'vs' },
          fragment: { module: clearModule, entryPoint: 'fs', targets: [{ format: fmt, writeMask: 0 }] },
          primitive: { topology: 'triangle-list' },
          depthStencil: { format: 'depth32float', depthWriteEnabled: true, depthCompare: 'always' } }));
        return p;
      };
      shared.bgPipeline = (fmt, n) => {
        let p = shared.bgPipelines.get(`${fmt}:${n}`);
        if (!p) shared.bgPipelines.set(`${fmt}:${n}`, p = device.createRenderPipeline({ multisample: { count: n },
          layout: device.createPipelineLayout({ bindGroupLayouts: [shared.bgLayout] }),
          vertex: { module: bgModule, entryPoint: 'vs' },
          fragment: { module: bgModule, entryPoint: 'fs', targets: [{ format: fmt, blend: {
            color: { srcFactor: 'one', dstFactor: 'one-minus-src-alpha' }, alpha: { srcFactor: 'one', dstFactor: 'one-minus-src-alpha' } } }] },
          primitive: { topology: 'triangle-list' },
          depthStencil: { format: 'depth32float', depthWriteEnabled: false, depthCompare: 'always' } }));
        return p;
      };
      const splatModule = device.createShaderModule({ label: 'splat', code: SPLAT_WGSL });
      shared.splatLayout = device.createBindGroupLayout({ entries: [0, 1, 2, 3, 4].map(binding =>
        ({ binding, visibility: GPUShaderStage.VERTEX, buffer: { type: 'read-only-storage' } })) });
      shared.splatPipelines = new Map();
      shared.splatPipeline = (fmt, n) => {
        let p = shared.splatPipelines.get(`${fmt}:${n}`);
        if (!p) shared.splatPipelines.set(`${fmt}:${n}`, p = device.createRenderPipeline({ multisample: { count: n },
          layout: device.createPipelineLayout({ bindGroupLayouts: [frameLayout, shared.splatLayout] }),
          vertex: { module: splatModule, entryPoint: 'vs' },
          fragment: { module: splatModule, entryPoint: 'fs', targets: [{ format: fmt, blend: {
            color: { srcFactor: 'src-alpha', dstFactor: 'one-minus-src-alpha' }, alpha: { srcFactor: 'one', dstFactor: 'one-minus-src-alpha' } } }] },
          primitive: { topology: 'triangle-list' },
          depthStencil: { format: 'depth32float', depthWriteEnabled: false, depthCompare: 'less' } }));
        return p;
      };
      // Volumes read the depth buffer; with MSAA they read sample 0 of the multisampled depth.
      const volModule = { 1: device.createShaderModule({ label: 'volume', code: VOL_WGSL }),
        4: device.createShaderModule({ label: 'volume-msaa', code: VOL_WGSL.replace('texture_depth_2d', 'texture_depth_multisampled_2d') }) };
      const volLayout = multisampled => device.createBindGroupLayout({ entries: [
        { binding: 0, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'read-only-storage' } },
        { binding: 1, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'float', viewDimension: '2d-array' } },
        { binding: 2, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'depth', multisampled } },
        ...[3, 4, 5, 6].map(binding => ({ binding, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'read-only-storage' } }))] });
      shared.volLayout = { 1: volLayout(false), 4: volLayout(true) };
      shared.volPipelines = new Map();
      shared.volPipeline = (fmt, n) => {
        let p = shared.volPipelines.get(`${fmt}:${n}`);
        if (!p) shared.volPipelines.set(`${fmt}:${n}`, p = device.createRenderPipeline({ multisample: { count: n },
          layout: device.createPipelineLayout({ bindGroupLayouts: [shared.volLayout[n]] }),
          vertex: { module: volModule[n], entryPoint: 'vs' },
          fragment: { module: volModule[n], entryPoint: 'fs', constants: { byteTarget: fmt === 'rgba8unorm' || fmt === 'bgra8unorm' },
            targets: [{ format: fmt, blend: {
            color: { srcFactor: 'src-alpha', dstFactor: 'one-minus-src-alpha' }, alpha: { srcFactor: 'one', dstFactor: 'one-minus-src-alpha' } } }] },
          primitive: { topology: 'triangle-list' },
          depthStencil: { format: 'depth32float', depthWriteEnabled: false, depthCompare: 'always' } }));
        return p;
      };
      SHARED.set(device, shared);
    }
    this.shared = shared;
    this.rendered = []; this.cubes = []; this.images = new Map(); this.captureTargets = new Map();
    this.capturePool = []; this.captureParams = []; this.volumePool = []; this.retiredCaptures = [];
    // Capture targets whose one-shot draw a sync has seen but no render() has drawn yet.
    this.pendingCaptures = new Set();
    this.layers = []; this.framePool = []; this.bgPool = []; this.splatPool = new Map(); this.dashPool = [];
    Object.assign(this, { module: shared.module, frameLayout: shared.frameLayout, itemLayout: shared.itemLayout,
      texLayout: shared.texLayout, layout: shared.layout, pipelines: shared.pipelines });
    this.white = this._uploadTexture({ width: 1, height: 1, rgba: new Uint8Array([255, 255, 255, 255]) }, false);
    this.solidDash = device.createBuffer({ size: 16, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
    device.queue.writeBuffer(this.solidDash, 0, new Float32Array([1, 1, 0, 0]));
    this.emptyEnvironment = device.createBuffer({ size: ENV_BYTES, usage: GPUBufferUsage.STORAGE });
    this.emptyDepth = device.createTexture({ size: [1, 1], format: 'depth32float', usage: GPUTextureUsage.TEXTURE_BINDING });
    this.lightPool = [];
    this.environmentLights = []; this.envImages = new Map(); this.frameResources = [];
    this.pending = new Set(); this.decoded = new Map();
    this.projectors = []; this.projectorAtlas = this.white;
    // options.glyphAtlas {width, height, rgba}: the atlas the browser's glyph handler indexes.
    this.glyphAtlas = this.options.glyphAtlas ? this._uploadTexture(this.options.glyphAtlas, false) : this.white;
    this.meshes = new Map(); this.items = new Map(); this.particleMeshes = [];
    this.attached = new Map();
    this.itemCap = 0; this._ensureItemBuffer(64);
  }

  /** Also draw `view`'s items (another X3DWebGPUView on this device, synced by its owner), once per
   *  column-major model-to-world matrix in `placements`. They take this world's global lights, fog,
   *  layers and camera; `view`'s own environment is not drawn. Attach again to move them. */
  attach(view, placements) { this.attached.set(view, { placements: placements.map(m => Float32Array.from(m)), placed: new Map() }); }
  detach(view) { this.attached.delete(view); }
  _attachedItems() {
    const out = [];
    if (!this.attached.size) return out;
    const lights = (this.lights || []).flatMap((L, i) => L.global ? [i] : []);
    const layer = this.layers[0]?.ordinal ?? 0;
    for (const [view, { placements, placed }] of this.attached) {
      if (view.destroyed) continue;
      for (const it of view.items.values()) {
        if (it.volume || it.particles) continue;   // both are read from their own view's session each frame
        placements.forEach((p, k) => {
          const key = `${it.id}:${k}`;
          let c = placed.get(key);
          if (!c || c.model !== it.model) placed.set(key, c = { model: it.model, matrix: mul(p, it.model) });
          if (this.fitShadows && !it.splats) it.mesh.positions ??= view.browser.itemMesh(it.id, true).positions;
          out.push({ ...it, model: c.matrix, lights, localFog: -1, projectorMask: 0, layer, envStart: 0, envCount: 0 });
        });
      }
    }
    return out;
  }

  _frameGroup(buf, lighting) {
    return this.device.createBindGroup({ layout: this.frameLayout, entries: [{ binding: 0, resource: { buffer: buf } },
      { binding: 1, resource: this.projectorAtlas.createView() }, { binding: 2, resource: this.glyphAtlas.createView() },
      { binding: 3, resource: { buffer: this.envData || this.emptyEnvironment } },
      { binding: 4, resource: { buffer: this.envIndices || this.emptyEnvironment } },
      { binding: 5, resource: (this.specularAtlas || this.white).createView({ dimension: '2d-array' }) },
      { binding: 6, resource: (lighting?.depth || this.emptyDepth).createView({ dimension: '2d-array' }) },
      { binding: 7, resource: { buffer: lighting?.buffer || this.emptyEnvironment } },
      { binding: 8, resource: { buffer: this.lightIndices || this.emptyEnvironment } }] });
  }
  _pooled(pool, i, size, usage = GPUBufferUsage.UNIFORM) {
    if (!pool[i] || pool[i].size < size) {
      pool[i]?.destroy();
      pool[i] = this.device.createBuffer({ size, usage: usage | GPUBufferUsage.COPY_DST });
    }
    return pool[i];
  }

  destroy() {
    this.destroyed = true;
    this.emptyEnvironment.destroy(); this.envIndices?.destroy();
    this.splatQuads?.destroy();
    for (const r of this.splatPool.values()) r.destroy();
    this.emptyDepth.destroy(); this.shadowDepth?.destroy();
    for (const b of this.lightPool) b.destroy();
    for (const r of [...this.envImages.values(), ...this.frameResources]) r.destroy();
    if (this.projectorAtlas !== this.white) this.projectorAtlas.destroy();
    if (this.glyphAtlas !== this.white) this.glyphAtlas.destroy();
    for (const target of [...this.retiredCaptures, ...this.captureTargets.values()]) this._releaseCapture(target);
    for (const L of [...this.layers, ...this.rendered]) if (L.bgAtlas && L.bgAtlas !== this.white) L.bgAtlas.destroy();
    for (const b of [...this.framePool, ...this.bgPool, ...this.capturePool, ...this.volumePool, ...this.captureParams]) b.destroy();
    for (const it of this.items.values()) this._releaseTextures(it.tex);
    for (const g of [...this.meshes.values(), ...this.particleMeshes]) { g.vb.destroy(); g.ib?.destroy(); }
    this.meshes.clear(); this.items.clear(); this.itemBuf.destroy(); this.white.destroy(); this.solidDash.destroy();
    for (const b of this.dashPool) b.destroy();
  }

  _ensureItemBuffer(n) {
    if (n <= this.itemCap) return;
    this.itemCap = Math.max(n, this.itemCap * 2);
    this.itemBuf?.destroy();
    this.itemBuf = this.device.createBuffer({ size: this.itemCap * ITEM_BYTES, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
    this.itemGroup = this.device.createBindGroup({ layout: this.itemLayout, entries: [{ binding: 0, resource: { buffer: this.itemBuf, size: ITEM_BYTES } }] });
  }

  _pipeline(topology, solid, ccw, blend, wideLine, format, samples, captureCoordinates, environmentLighting) {
    const key = `${topology}:${solid}:${ccw}:${blend}:${wideLine}:${format}:${samples}:${captureCoordinates}:${environmentLighting}`;
    let p = this.pipelines.get(key);
    if (p) return p;
    const tris = topology === C.X3D_TRIANGLES;
    const blendState = blend ? { color: { srcFactor: 'src-alpha', dstFactor: 'one-minus-src-alpha' },
      alpha: { srcFactor: 'one', dstFactor: 'one-minus-src-alpha' } } : undefined;
    if (!tris) {
      p = this.device.createRenderPipeline({ layout: this.shared.primPipelineLayout, multisample: { count: samples },
        vertex: { module: this.module, entryPoint: topology === C.X3D_LINES ? 'vsLine' : 'vsPoint', constants: { wideLine, environmentLighting } },
        fragment: { module: this.module, entryPoint: 'fsStamp', constants: { environmentLighting }, targets: [{ format, blend: blendState }] },
        primitive: { topology: topology === C.X3D_POINTS ? 'triangle-strip' : wideLine ? 'triangle-list' : 'point-list' },
        depthStencil: { format: 'depth32float', depthWriteEnabled: !blend, depthCompare: 'less' } });
      this.pipelines.set(key, p);
      return p;
    }
    const shadowPass = format === 'depth32float';
    p = this.device.createRenderPipeline({
      layout: captureCoordinates ? this.shared.primPipelineLayout : this.layout, multisample: { count: samples },
      vertex: captureCoordinates ? { module: this.module, entryPoint: 'vsCapture', constants: { environmentLighting } } :
        { module: this.module, entryPoint: 'vs', constants: { environmentLighting, shadowPass }, buffers: [{ arrayStride: STRIDE * 4, attributes: [
        { shaderLocation: 0, offset: 0, format: 'float32x3' }, { shaderLocation: 1, offset: 12, format: 'float32x3' },
        { shaderLocation: 2, offset: 24, format: 'float32x4' }, { shaderLocation: 3, offset: 40, format: 'float32' },
        { shaderLocation: 4, offset: 44, format: 'float32x4' }, { shaderLocation: 5, offset: 60, format: 'float32x4' },
        { shaderLocation: 6, offset: 76, format: 'float32x3' }] }] },
      fragment: { module: this.module, entryPoint: shadowPass ? 'fsShadow' : captureCoordinates ? 'fsCapture' : 'fs',
        constants: { environmentLighting, shadowPass, msaa: samples === 4, byteTarget: format === 'rgba8unorm' || format === 'bgra8unorm' },
        targets: shadowPass ? [] : [{ format, blend: blendState }] },
      primitive: { topology: tris ? 'triangle-list' : topology === C.X3D_LINES ? 'line-list' : 'point-list',
        cullMode: tris && solid ? 'back' : 'none', frontFace: ccw ? 'ccw' : 'cw' },
      depthStencil: { format: 'depth32float', depthWriteEnabled: !blend, depthCompare: 'less', depthBiasSlopeScale: shadowPass ? 1 : 0 },
    });
    this.pipelines.set(key, p);
    return p;
  }

  // ---- feed ----
  _readMesh(id, cameraToWorld, base, shared) {
    const br = this.browser, b = br.b, M = br.M;
    return b.scoped(a => {
      const out = a.out();
      if (cameraToWorld) {
        const right = a.bytes(12), up = a.bytes(12);
        M.HEAPF32.set(cameraToWorld.subarray(0, 3), right >> 2);
        M.HEAPF32.set(cameraToWorld.subarray(4, 7), up >> 2);
        br._check(b.fn.x3d_session_item_particle_mesh(br.session, id, right, up, out));
      } else br._check(b.fn.x3d_session_item_deformed_mesh(br.session, id, out));
      const mp = b.u32(out), view = a.struct('x3d_mesh_data');
      try {
        br._check(b.fn.x3d_mesh_view(mp, view));
        const m = b.read('x3d_mesh_data', view), n = m.vertex_count;
        const f32 = (p, k) => p ? M.HEAPF32.subarray(p >> 2, (p >> 2) + n * k) : null;
        const P = f32(m.positions, 3), N = f32(m.normals, 3), Cc = f32(m.colors, 4), FD = f32(m.fog_depths, 1);
        // The feed has no skin flag on additions. Only share a USE's upload
        // when the placement draws the base positions and normals.
        const matches = (a, b) => {
          if (!a || !b) return a === b;
          if (a.length !== b.length) return false;
          for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return false;
          return true;
        };
        const atRest = base && matches(P, base.positions) && matches(N, base.normals);
        if (atRest && shared) return null;
        const S = STRIDE, v = new Float32Array(n * S);
        const sets = [];
        for (let k = 0; k < Math.min(4, m.texcoord_set_count); k++) {
          const o = a.out();
          sets.push(b.fn.x3d_mesh_texcoord_set(mp, k, o) === C.X3D_OK && b.u32(o) ? M.HEAPF32.subarray(b.u32(o) >> 2, (b.u32(o) >> 2) + n * 2) : null);
        }
        const atlasUv = m.glyph_mesh && m.texcoords ? f32(m.texcoords, 2) : null;
        if (!sets.length && m.texcoords) sets.push(f32(m.texcoords, 2));
        const o3 = a.out();
        let T3 = b.fn.x3d_mesh_texcoord_set3(mp, 0, o3) === C.X3D_OK && b.u32(o3) ? b.u32(o3) : 0;
        if (!T3 && b.fn.x3d_mesh_texcoords3(mp, o3) === C.X3D_OK) T3 = b.u32(o3);
        const tc3 = T3 ? M.HEAPF32.subarray(T3 >> 2, (T3 >> 2) + n * 3) : null;
        // §33.2.4 default over the bounding box (Texture3D.hpp texCoords3Of), used when a 3D texture asks for it.
        const blo = [Infinity, Infinity, Infinity], bhi = [-Infinity, -Infinity, -Infinity];
        for (let i = 0; i < n * 3; i++) { blo[i % 3] = Math.min(blo[i % 3], P[i]); bhi[i % 3] = Math.max(bhi[i % 3], P[i]); }
        const binv = blo.map((l, k) => bhi[k] - l > 0 ? 1 / (bhi[k] - l) : 0);
        for (let i = 0; i < n; i++) {
          v.set(P.subarray(i * 3, i * 3 + 3), i * S);
          if (N) v.set(N.subarray(i * 3, i * 3 + 3), i * S + 3);
          if (Cc) v.set(Cc.subarray(i * 4, i * 4 + 4), i * S + 6); else v.fill(1, i * S + 6, i * S + 10);
          v[i * S + 10] = FD ? FD[i] : -1;
          for (let k = 0; k < 4; k++) {
            const set = sets[Math.min(k, sets.length - 1)];
            if (set) { v[i * S + 11 + 2 * k] = set[2 * i]; v[i * S + 12 + 2 * k] = set[2 * i + 1]; }
          }
          // A glyph quad's atlas coordinates (x3d_mesh_data.texcoords) ride in set 3; its sets are the surface's.
          if (atlasUv) { v[i * S + 17] = atlasUv[2 * i]; v[i * S + 18] = atlasUv[2 * i + 1]; }
          if (tc3) v.set(tc3.subarray(i * 3, i * 3 + 3), i * S + 19);
          else { v[i * S + 19] = (P[i * 3] - blo[0]) * binv[0]; v[i * S + 20] = (P[i * 3 + 1] - blo[1]) * binv[1]; v[i * S + 21] = (bhi[2] - P[i * 3 + 2]) * binv[2]; }
        }
        const idx = m.index_count ? M.HEAPU32.slice(m.indices >> 2, (m.indices >> 2) + m.index_count) : null;
        return { vertices: v, atRest, positions: this.fitShadows ? P?.slice() : null,
          indices: idx, count: idx ? idx.length : n, topology: m.topology,
          ccw: !!m.ccw, solid: !!m.solid && !m.glyph_mesh, glyph: !!m.glyph_mesh, hasNormals: !!N, hasTc3: !!tc3, hasColors: Cc ? (m.color_alpha ? 2 : 1) : 0 };
      } finally { b.fn.x3d_mesh_free(mp); }
    });
  }
  // A GaussianSplats item in mesh order, before placement and projection.
  _readSplats(id, info) {
    const br = this.browser, b = br.b, M = br.M;
    const centres = br.itemMesh(id).positions;
    const sp = b.scoped(a => {
      const out = a.out();
      br._check(b.fn.x3d_session_item_splats(br.session, id, out));
      const h = b.u32(out), s = a.struct('x3d_splat_data');
      try {
        br._check(b.fn.x3d_splats_view(h, s));
        const d = b.read('x3d_splat_data', s), n = d.count, per = (d.sh_degree + 1) ** 2;
        const f = (p, k) => p ? M.HEAPF32.slice(p >> 2, (p >> 2) + n * k) : new Float32Array(n * k);
        return { count: n, scales: f(d.scales, 3), rotations: f(d.rotations, 4), opacities: f(d.opacities, 1),
          degree: d.sh_degree, per, sh: f(d.sh, 3 * per), linear: !!d.linear_color };
      } finally { b.fn.x3d_splats_free(h); }
    });
    const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
    for (let i = 0; i < centres.length; i++) { lo[i % 3] = Math.min(lo[i % 3], centres[i]); hi[i % 3] = Math.max(hi[i % 3], centres[i]); }
    return { id, splats: { ...sp, centres }, mesh: { lo, hi }, model: br.itemTransform(id), layer: info.layer, target: info.target,
      viewport: Array.from(info.viewport), tex: { texSlots: [] } };
  }

  // A §41 volume item: its data, styles and textures (x3d_session_item_volume), with the iso
  // values and styles VolumeDesc::isoValues / isoStyleFor resolve.
  _readVolume(id, info) {
    const br = this.browser, b = br.b, M = br.M;
    const images = [];
    const vol = b.scoped(a => {
      const out = a.out();
      br._check(b.fn.x3d_session_item_volume(br.session, id, out));
      const h = b.u32(out);
      try {
        const s = a.struct('x3d_volume_data'); br._check(b.fn.x3d_volume_view(h, s));
        const d = b.read('x3d_volume_data', s), ts = a.struct('x3d_texture_data'), ss = a.struct('x3d_volume_style_data');
        const limit = this.device.limits.maxStorageBufferBindingSize;
        if (d.texture_count * VOL_TEX_WORDS * 4 > limit || d.total_style_count * VOL_STYLE_FLOATS * 4 > limit || d.surface_value_count * 8 > limit)
          throw new RangeError('volume data exceeds storage binding limit');
        const textures = [], styles = [], transfers = new Set();
        for (let k = 0; k < d.total_style_count; k++) {
          br._check(b.fn.x3d_volume_style(h, k, ss));
          const style = b.read('x3d_volume_style_data', ss);
          styles.push(style);
          transfers.add(style.transfer_function);
          transfers.add(style.weight_transfer_function1);
          transfers.add(style.weight_transfer_function2);
        }
        for (let k = 0; k < d.texture_count; k++) {
          br._check(b.fn.x3d_volume_texture(h, k, ts));
          const t = b.read('x3d_texture_data', ts), depth = Math.max(1, t.depth), n = t.width * t.height * depth;
          if (!t.rgba && t.url_count && transfers.has(k)) {
            const urls = Array.from({ length: t.url_count }, (_, j) => b.xstr(b.read('x3d_string', t.urls + j * 8)));
            images.push({ k, urls, base: b.str(t.base_url) });
          }
          textures.push(t.rgba && n ? { w: t.width, h: t.height, d: depth, comps: t.components || 4, rgba: M.HEAPU8.slice(t.rgba, t.rgba + n * 4) } : null);
        }
        const surface = d.surface_values ? Array.from(M.HEAPF32.subarray(d.surface_values >> 2, (d.surface_values >> 2) + d.surface_value_count)) : [];
        const disabled = new Uint32Array(8);
        for (let i = 0; i < Math.min(256, d.segment_enabled_count); i++)
          if (!M.HEAPU8[d.segment_enabled + i]) disabled[i >> 5] |= 1 << (i & 31);
        return { kind: d.kind, dims: Array.from(d.dimensions), voxels: d.voxels, gradients: d.gradients, segIds: d.segment_identifiers,
          styleCount: d.style_count, contour: d.contour_step_size, tolerance: d.surface_tolerance, surface, disabled, textures, styles };
      } finally { b.fn.x3d_volume_free(h); }
    });
    // Volume.hpp isoValues and isoStyleFor.
    const f = Math.fround, sv = vol.surface, indices = new Map();
    let values = [];
    if (sv.length === 1 && vol.contour !== 0) {
      const base = sv[0], step = Math.abs(vol.contour), kLo = Math.ceil((0 - base) / step), kHi = Math.floor((1 - base) / step);
      if (Number.isFinite(base) && Number.isFinite(step) && kHi >= kLo && kHi - kLo < 256) {
        for (let i = 0; i <= kHi - kLo; i++) { const k = kLo + i, v = k === 0 ? base : f(base + k * step); if (v >= 0 && v <= 1) values.push(v); }
      } else if (base >= 0 && base <= 1) values.push(base);
      if (base > 1) values.push(base);
      indices.set(base, 0);
      for (const v of values) if (!indices.has(v)) indices.set(v, indices.size);
    } else {
      sv.forEach((v, i) => { if (!indices.has(v)) indices.set(v, i); });
      values = sv.sort((x, y) => x - y);
    }
    vol.surfaces = new Float32Array(values.length * 2);
    values.forEach((v, i) => vol.surfaces.set([v, Math.min(indices.get(v), vol.styleCount - 1)], 2 * i));
    const half = vol.dims.map(x => x / 2);
    const it = { id, volume: vol, mesh: { lo: half.map(x => -x), hi: half }, model: br.itemTransform(id), layer: info.layer, target: info.target,
      viewport: Array.from(info.viewport), lights: this._itemLights(id), tex: { texSlots: [], gpu: [] } };
    // Opacity and blend weight tables use the same URL list, base and bottom-up pixels as materials.
    for (const { k, urls, base } of images) {
      const install = img => {
        if (!img || this.destroyed || it.tex.released) return;
        vol.textures[k] = { w: img.width, h: img.height, d: 1, comps: 4, rgba: img.rgba };
        // A frame may have drawn with the default ramp while this image was loading.
        if (it.vres) {
          for (const resource of it.tex.gpu) resource.destroy();
          it.tex.gpu.length = 0;
          it.vres = undefined;
        }
      };
      this._whenDecoded(this._decodeURL(urls, base), install);
    }
    return it;
  }

  // Pack x-fastest RGBA8 data consecutively. Array layers are pages, so a large
  // voxel grid and small transfer tables need neither equal dimensions nor a layer per slice.
  _volumeAtlas(it, records) {
    const d = this.device, { maxTextureDimension2D: max, maxTextureArrayLayers } = d.limits;
    let count = 0, slices = 0;
    it.volume.textures.forEach((t, k) => {
      if (!t) return;
      records.set([t.w, t.h, t.d, count, t.comps], k * VOL_TEX_WORDS);
      count += t.w * t.h * t.d;
      slices += t.d;
    });
    const layers = Math.min(maxTextureArrayLayers, Math.max(slices, Math.ceil(count / (max * max))));
    const w = Math.ceil(Math.sqrt(count / layers)), h = Math.ceil(count / (w * layers));
    if (w > max || h > max || count > 0x100000000) throw new RangeError('volume exceeds texture array limits');
    const atlas = d.createTexture({ size: [w, h, layers], format: 'rgba8unorm', usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST });
    it.tex.gpu.push(atlas);
    const page = new Uint8Array(w * h * 4);
    let layer = 0, used = 0;
    const flush = () => {
      d.queue.writeTexture({ texture: atlas, origin: [0, 0, layer++] }, page, { bytesPerRow: w * 4 }, [w, h]);
      used = 0;
    };
    for (const t of it.volume.textures) if (t) {
      for (let i = 0; i < t.rgba.length;) {
        const n = Math.min(page.length - used, t.rgba.length - i);
        page.set(t.rgba.subarray(i, i + n), used);
        i += n; used += n;
        if (used === page.length) flush();
      }
    }
    if (used) flush();
    return atlas.createView({ dimension: '2d-array' });
  }

  _volumeResources(it) {
    if (it.vres !== undefined) return it.vres;
    const v = it.volume, d = this.device;
    if (!v.textures[v.voxels]) return it.vres = null;
    const textures = new Uint32Array(v.textures.length * VOL_TEX_WORDS);
    const atlas = this._volumeAtlas(it, textures);
    // Each style emits at most two ops, so the op buffer fits whenever the styles do.
    // Flatten each top-level program once. Only composed children contribute
    // to the first opacity map used for shadows (VolumeTrace densityStyle).
    const ops = [];
    const emit = i => {
      const S = v.styles[i];
      if (!S?.enabled) return -1;
      if (S.kind === C.X3D_VOLUME_STYLE_COMPOSED) {
        let density = -1;
        for (let k = 0; k < S.child_count; k++) {
          const child = emit(S.first_child + k);
          if (density < 0) density = child;
        }
        return density;
      }
      if (S.kind === C.X3D_VOLUME_STYLE_BLENDED) {
        if (!v.textures[S.voxels]) return -1;
        const on = S.child_count && v.styles[S.first_child].enabled;
        ops.push(1, i, S.voxels, on ? 1 : 0);
        if (on) emit(S.first_child);
        ops.push(2, i, 0, 0);
      } else if (S.kind !== C.X3D_VOLUME_STYLE_PROJECTION) ops.push(0, i, 0, 0);
      return S.kind === C.X3D_VOLUME_STYLE_OPACITY_MAP ? i : -1;
    };
    // A storage binding needs room for at least one record, even for empty lists.
    const f = new Float32Array(Math.max(1, v.styles.length) * VOL_STYLE_FLOATS), meta = new Int32Array(f.buffer);
    v.styles.forEach((S, i) => {
      const off = i * VOL_STYLE_FLOATS;
      f.set([S.kind, S.enabled, S.surface_normals, S.transfer_function, S.retained_opacity, S.boundary_opacity, S.opacity_factor, S.color_steps,
        ...S.orthogonal_color, ...S.parallel_color, ...S.edge_color,
        S.gradient_threshold, S.projection_type, S.intensity_threshold, S.silhouette_boundary_opacity,
        S.silhouette_retained_opacity, S.silhouette_sharpness, S.lighting, S.shadows,
        S.has_material, S.ambient_intensity, S.shininess, S.transparency,
        ...S.diffuse, S.voxels, ...S.specular, S.weight_constant1, ...S.emissive, S.weight_constant2,
        ...S.cool_color, ...S.warm_color, S.weight_function1, S.weight_function2, S.weight_transfer_function1, S.weight_transfer_function2], off);
      if (i < v.styleCount) {
        const first = ops.length / 4, density = emit(i);
        meta.set([density, first, ops.length / 4 - first], off + 56);
      }
    });
    const commands = ops.length ? new Int32Array(ops) : new Int32Array(4);
    const tables = [textures, f, commands, v.surfaces.length ? v.surfaces : new Float32Array(2)].map(data => {
      const buffer = d.createBuffer({ size: data.byteLength, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
      it.tex.gpu.push(buffer);
      d.queue.writeBuffer(buffer, 0, data);
      return buffer;
    });
    return it.vres = { atlas, tables };
  }

  // Per-frame volume record (VOL_WGSL Vol): camera, frame, region, lights in the volume's frame.
  _writeVolume(it, slot, view, proj, regionFb, headlight) {
    const v = it.volume, m = it.model, inv = invert(m);
    const lights = [];
    for (const li of it.lights) { const L = this.lights[li]; if (L) lights.push(L); }
    if (headlight) lights.push({ type: C.X3D_LIGHT_DIRECTIONAL, color: [1, 1, 1], intensity: 1, ambient_intensity: 0,
      direction: xformDir(invert(view), [0, 0, -1]), location: [0, 0, 0], attenuation: [1, 0, 0], radius: 100, beam_width: 1.5708, cut_off_angle: 0.7854 });
    const size = 4 * (VOL_FRAME_FLOATS + Math.max(1, lights.length) * VOL_LIGHT_FLOATS);
    if (size > this.device.limits.maxStorageBufferBindingSize) throw new RangeError('volume lights exceed storage binding limit');
    const f = new Float32Array(size / 4);
    f.set(invert(mul(proj, view)), 0); f.set(inv, 16); f.set(m, 32); f.set(regionFb, 48);
    f.set([...v.dims, v.kind], 52);
    f.set([v.voxels, v.gradients, v.segIds, lights.length], 56);
    f.set([v.tolerance, v.surfaces.length / 2, v.styleCount], 60);
    new Uint32Array(f.buffer).set(v.disabled, 64);
    const norm = x => { const l = Math.hypot(...x); return l > 0 ? x.map(c => c / l) : [0, 0, 0]; };
    lights.forEach((L, i) => {
      const o = VOL_FRAME_FLOATS + i * VOL_LIGHT_FLOATS, kind = L.type === C.X3D_LIGHT_DIRECTIONAL ? 0 : L.type === C.X3D_LIGHT_POINT ? 1 : 2;
      f.set([kind, L.intensity, L.ambient_intensity, L.radius], o);
      f.set([...L.color, L.beam_width], o + 4);
      f.set([...norm(xformDir(inv, L.direction.map(c => -c))), L.cut_off_angle], o + 8);
      f.set(xformPoint(inv, L.location), o + 12); f.set(L.location, o + 16); f.set(L.direction, o + 20); f.set(L.attenuation, o + 24);
      if (kind) f.set(L.world_to_falloff.slice(0, 12), o + 28);
    });
    const buffer = this._pooled(this.volumePool, slot, size, GPUBufferUsage.STORAGE);
    this.device.queue.writeBuffer(buffer, 0, f);
    return buffer;
  }

  // VolumeRender.hpp: the screen rectangle of the box (the whole region when a corner is behind the eye).
  _volumeRect(it, viewProj, region) {
    const d = it.volume.dims, lo = [1e9, 1e9], hi = [-1e9, -1e9];
    for (let c = 0; c < 8; c++) {
      const w = xformPoint(it.model, [(c & 1 ? 0.5 : -0.5) * d[0], (c & 2 ? 0.5 : -0.5) * d[1], (c & 4 ? 0.5 : -0.5) * d[2]]);
      const m = viewProj, cw = m[3] * w[0] + m[7] * w[1] + m[11] * w[2] + m[15];
      if (cw <= 1e-6) return region;
      const ndc = xformPoint(m, w);
      for (let k = 0; k < 2; k++) {
        let x = ndc[k] / cw;
        x = Number.isFinite(x) ? Math.min(2, Math.max(-2, x)) : x > 0 ? 2 : -2;
        lo[k] = Math.min(lo[k], x); hi[k] = Math.max(hi[k], x);
      }
    }
    const x0 = Math.max(region.x, region.x + Math.floor((lo[0] * 0.5 + 0.5) * region.width));
    const x1 = Math.min(region.x + region.width, region.x + Math.ceil((hi[0] * 0.5 + 0.5) * region.width) + 1);
    const y0 = Math.max(region.y, region.y + Math.floor((lo[1] * 0.5 + 0.5) * region.height));
    const y1 = Math.min(region.y + region.height, region.y + Math.ceil((hi[1] * 0.5 + 0.5) * region.height) + 1);
    return { x: x0, y: y0, width: Math.max(0, x1 - x0), height: Math.max(0, y1 - y0) };
  }

  // Flatten one layer in placement and mesh order, including invisible splats.
  // Only the order buffer changes as the eye moves.
  _splatResources(encoder, items, count) {
    const device = this.device, buffers = [];
    const storage = (size, mappedAtCreation = false) => {
      const buf = device.createBuffer({ size, mappedAtCreation, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
      buffers.push(buf);
      return buf;
    };
    const coefficients = items.reduce((n, it) => n + it.splats.sh.length, 0);
    const sizes = [count * 16, count * 32, items.length * 48, coefficients * 4];
    if (sizes.some(n => n > device.limits.maxStorageBufferBindingSize)) throw new RangeError('splat data exceeds storage binding limit');
    const order = storage(count * 8);
    const [centres, shapes, placements, sh] = sizes.map(size => new Float32Array(storage(size, true).getMappedRange()));
    const ids = new Uint32Array(shapes.buffer);
    let k = 0, offset = 0;
    items.forEach(({ splats: s, model: m }, j) => {
      for (let c = 0; c < 3; c++) {
        const a = 4 * c, len = Math.hypot(m[a], m[a+1], m[a+2]);
        for (let r = 0; r < 3; r++) placements[12*j + a+r] = len > 0 ? m[a+r] / len : 0;
      }
      placements[12*j+3] = s.degree;
      placements[12*j+7] = s.linear ? 1 : 0;
      sh.set(s.sh, offset);
      for (let i = 0; i < s.count; i++, k++) {
        for (let r = 0; r < 3; r++) centres[k*4+r] = rowDot3(m, r, s.centres, 3*i) + m[12+r];
        // Smooth in the capture frame before placement. Store the volume
        // compensation with opacity so camera motion only changes the 2D filter.
        const ax = s.scales[3*i], ay = s.scales[3*i+1], az = s.scales[3*i+2];
        const pitch = Math.min(ax, ay, az), variance = f32(f32(f32(0.2) * pitch) * pitch);
        const smooth = a => f32(Math.sqrt(f32(f32(a * a) + variance)));
        const sx = smooth(ax), sy = smooth(ay), sz = smooth(az);
        const volume = pitch > 0 ? f32(f32(f32(ax/sx) * f32(ay/sy)) * f32(az/sz)) : 1;
        centres[k*4+3] = s.opacities[i] * volume;
        // World covariance M R S' S'^T R^T M^T.
        const x = s.rotations[4*i], y = s.rotations[4*i+1], z = s.rotations[4*i+2], q = s.rotations[4*i+3];
        const R = [[sx * (1 - 2 * (y * y + z * z)), sy * 2 * (x * y - q * z), sz * 2 * (x * z + q * y)],
          [sx * 2 * (x * y + q * z), sy * (1 - 2 * (x * x + z * z)), sz * 2 * (y * z - q * x)],
          [sx * 2 * (x * z - q * y), sy * 2 * (y * z + q * x), sz * (1 - 2 * (x * x + y * y))]];
        const MR = [0, 1, 2].map(r => [0, 1, 2].map(c => m[r] * R[0][c] + m[4+r] * R[1][c] + m[8+r] * R[2][c]));
        const dt = (a, b) => MR[a][0] * MR[b][0] + MR[a][1] * MR[b][1] + MR[a][2] * MR[b][2];
        shapes.set([dt(0, 0), dt(0, 1), dt(0, 2), dt(1, 1), dt(1, 2), dt(2, 2)], k*8);
        ids[k*8+6] = j; ids[k*8+7] = offset + i * 3 * s.per;
      }
      offset += s.sh.length;
    });
    const group = device.createBindGroup({ layout: this.shared.splatLayout,
      entries: buffers.map((buffer, binding) => ({ binding, resource: { buffer } })) });
    const limits = device.limits;
    const compute = this.options.splatSort !== 'cpu' && device.createComputePipeline && encoder.beginComputePass &&
      limits.maxComputeInvocationsPerWorkgroup >= 256 && limits.maxComputeWorkgroupSizeX >= 256 &&
      limits.maxComputeWorkgroupStorageSize >= 4096 && limits.maxStorageBuffersPerShaderStage >= 7 &&
      limits.maxComputeWorkgroupsPerDimension >= Math.ceil(count / 256);
    const cpu = compute ? null : centres.slice();
    for (const b of buffers.slice(1)) b.unmap();
    let sort;
    if (compute) {
      this.shared.splatSort ??= splatSortPipelines(device);
      sort = gpuSplatSort(device, this.shared.splatSort, count, buffers, storage);
    } else {
      const pairs = new Uint32Array(count * 2);
      sort = (encoder, eye) => {
        cpuSplatOrder(cpu, eye, pairs);
        device.queue.writeBuffer(order, 0, pairs);
      };
    }
    return { group, sort, items: items.map(({ splats, model }) => ({ splats, model })),
      destroy() { for (const b of buffers) b.destroy(); } };
  }

  _splatGroup(encoder, slot, items, count, view) {
    if (!this.splatQuads) {
      // Batch consecutive quads, keeping the same diagonal and primitive order.
      this.splatQuads = this.device.createBuffer({ size: SPLAT_BATCH * 12, usage: GPUBufferUsage.INDEX, mappedAtCreation: true });
      const indices = new Uint16Array(this.splatQuads.getMappedRange());
      for (let i = 0; i < SPLAT_BATCH; i++) indices.set([4*i, 4*i+1, 4*i+2, 4*i+2, 4*i+1, 4*i+3], i*6);
      this.splatQuads.unmap();
    }
    let r = this.splatPool.get(slot);
    if (!r || r.items.length !== items.length || items.some((it, i) =>
        it.splats !== r.items[i].splats || it.model !== r.items[i].model)) {
      r?.destroy();
      this.splatPool.delete(slot);
      r = this._splatResources(encoder, items, count);
      this.splatPool.set(slot, r);
    }
    const eye = splatEye(view);
    if (!r.eye || eye.some((x, i) => x !== r.eye[i])) {
      r.sort(encoder, eye);
      r.eye = eye;
    }
    return r.group;
  }

  _itemLights(id) {
    const br = this.browser, b = br.b, M = br.M;
    return b.scoped(a => {
      const cnt = a.out();
      let buf = a.bytes(4 * 64);
      br._check(b.fn.x3d_session_item_lights(br.session, id, buf, 64, cnt));
      const n = b.u32(cnt);
      if (n > 64) {
        buf = a.bytes(4 * n);
        br._check(b.fn.x3d_session_item_lights(br.session, id, buf, n, cnt));
      }
      return Array.from(M.HEAPU32.subarray(buf >> 2, (buf >> 2) + n));
    });
  }
  _mesh(id, previousPose) {
    // sceneWorldBounds and transparent sorting use the base mesh. Pose
    // deltas only change the vertices drawn in the colour and depth passes.
    const base = previousPose ? null : this.browser.itemMesh(id);
    const source = base && this.browser.itemMeshKey(id);
    const shared = base && this.meshes.get(source);
    const m = this._readMesh(id, null, base, shared);
    if (!m) return shared;
    const key = m.atRest ? source : `pose:${id}`;
    const g = this._uploadMesh(m, this.meshes.get(key));
    if (previousPose || shared) {
      const { lo, hi, centroid } = previousPose || shared;
      Object.assign(g, { lo, hi, centroid });
    } else {
      const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity], centroid = [0, 0, 0];
      const p = base.positions || [], n = p.length / 3;
      for (let i = 0; i < p.length; i += 3) for (let k = 0; k < 3; k++) {
        lo[k] = Math.min(lo[k], p[i + k]); hi[k] = Math.max(hi[k], p[i + k]); centroid[k] += p[i + k] / n;
      }
      Object.assign(g, { lo, hi, centroid });
    }
    this.meshes.set(key, g);
    return g;
  }

  _uploadMesh(m, previous) {
    const d = this.device;
    const upload = (data, usage, buf) => {
      if (!buf || buf.size < data.byteLength) {
        buf?.destroy();
        buf = d.createBuffer({ size: Math.max(16, data.byteLength), usage: usage | GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
      }
      d.queue.writeBuffer(buf, 0, data);
      return buf;
    };
    const vb = upload(m.vertices, GPUBufferUsage.VERTEX, previous?.vb);
    if (!m.indices) previous?.ib?.destroy();
    const ib = m.indices ? upload(m.indices, GPUBufferUsage.INDEX, previous?.ib) : null;
    const primGroup = m.topology !== C.X3D_TRIANGLES && ib ? this._primGroup(vb, ib) : null;
    const lines = m.topology === C.X3D_LINES;
    return { ...m, vertices: lines ? m.vertices : null, indices: lines ? m.indices : null, vb, ib, primGroup };
  }

  _primGroup(vb, ib, dash = this.solidDash) {
    return this.device.createBindGroup({ layout: this.shared.primLayout, entries: [
      { binding: 0, resource: { buffer: vb } }, { binding: 1, resource: { buffer: ib || this.solidDash } },
      { binding: 2, resource: { buffer: dash } }] });
  }

  // ---- textures ----
  static MODES = ['MODULATE', 'OFF', 'REPLACE', 'SELECTARG2', 'MODULATE2X', 'MODULATE4X', 'ADD', 'ADDSIGNED',
    'ADDSIGNED2X', 'SUBTRACT', 'ADDSMOOTH', 'BLENDDIFFUSEALPHA', 'BLENDTEXTUREALPHA', 'BLENDFACTORALPHA',
    'BLENDCURRENTALPHA', 'MODULATEALPHA_ADDCOLOR', 'MODULATEINVALPHA_ADDCOLOR', 'MODULATEINVCOLOR_ADDALPHA', 'DOTPRODUCT3'];
  static modeId(name) {
    const n = (name || '').trim();
    if (n === 'SELECTARG1') return 2;
    const i = X3DWebGPUView.MODES.indexOf(n);
    return i < 0 ? 0 : i;
  }

  // RGBA8 rows from the bottom; levels 1.. are the 2 x 2 box averages Texture.hpp builds.
  _uploadTexture(img, mipmaps) {
    const levels = [img.rgba];
    let w = img.width, h = img.height;
    if (mipmaps) {
      let prev = img.rgba, pw = w, ph = h;
      while (pw > 1 || ph > 1) {
        const lw = Math.max(1, pw >> 1), lh = Math.max(1, ph >> 1), out = new Uint8Array(lw * lh * 4);
        for (let y = 0; y < lh; y++) for (let x = 0; x < lw; x++) for (let c = 0; c < 4; c++) {
          let sum = 0;
          for (let j = 0; j < 2; j++) for (let i = 0; i < 2; i++)
            sum += prev[(Math.min(ph - 1, 2 * y + j) * pw + Math.min(pw - 1, 2 * x + i)) * 4 + c];
          out[(y * lw + x) * 4 + c] = (sum + 2) >> 2;
        }
        levels.push(out); prev = out; pw = lw; ph = lh;
      }
    }
    const t = this.device.createTexture({ size: [w, h], format: 'rgba8unorm', mipLevelCount: levels.length,
      usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST });
    levels.forEach((data, level) => {
      const lw = Math.max(1, w >> level), lh = Math.max(1, h >> level);
      this.device.queue.writeTexture({ texture: t, mipLevel: level }, data, { bytesPerRow: lw * 4 }, [lw, lh]);
    });
    t.levels = levels.length;
    return t;
  }

  // Six faces (CubeFace order, null when unresolved) stacked bottom to top in one atlas.
  _uploadCube(faces) {
    const ok = faces.map(fc => fc && fc.rgba && fc.width && fc.height ? fc : null);
    if (!ok.some(Boolean)) return this.white;
    const W = Math.max(...ok.map(fc => fc ? fc.width : 1)), H = ok.reduce((s, fc) => s + (fc ? fc.height : 0), 0);
    const t = this.device.createTexture({ size: [W, H], format: 'rgba8unorm', usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST });
    let y = 0;
    t.faces = ok.map(fc => {
      if (!fc) return [0, 0, 0, 0];
      this.device.queue.writeTexture({ texture: t, origin: [0, y] }, fc.rgba, { bytesPerRow: fc.width * 4 }, [fc.width, fc.height]);
      const r = [y, fc.width, fc.height, 1]; y += fc.height; return r;
    });
    t.levels = 1;
    return t;
  }

  // An image cube has equally sized faces. Use one array layer per face,
  // as for a generated cube, so the six rows of faces need not fit an atlas.
  _uploadImageCube({ width, height, rgba }) {
    const t = this.device.createTexture({ size: [width, height, 6], format: 'rgba8unorm',
      usage: GPUTextureUsage.COPY_SRC | GPUTextureUsage.COPY_DST | GPUTextureUsage.TEXTURE_BINDING });
    t.faces = rgba.map((face, i) => {
      this.device.queue.writeTexture({ texture: t, origin: [0, 0, i] }, face, { bytesPerRow: width * 4 }, [width, height]);
      return [0, width, height, i + 1];
    });
    return t;
  }

  // A volume (RGBA8, x fastest, then y, then z) as its slices stacked bottom to top. A
  // ComposedTexture3D takes the first slice's size; others are sampled to it (nearest).
  _uploadVolume(vol) {
    let { width: w, height: h, depth: d, rgba } = vol;
    if (vol.slices) {
      const sl = vol.slices;
      if (!sl.length || sl.some(x => !x || !x.rgba || !x.width || !x.height)) return this.white;
      w = sl[0].width; h = sl[0].height; d = sl.length; rgba = new Uint8Array(w * h * d * 4);
      sl.forEach((p, z) => { for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
        const sx = Math.floor(x * p.width / w), sy = Math.floor(y * p.height / h);
        rgba.set(p.rgba.subarray((sy * p.width + sx) * 4, (sy * p.width + sx) * 4 + 4), ((z * h + y) * w + x) * 4); } });
    }
    if (!w || !h || !d || !rgba) return this.white;
    const t = this.device.createTexture({ size: [w, h * d], format: 'rgba8unorm', usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST });
    this.device.queue.writeTexture({ texture: t }, rgba, { bytesPerRow: w * 4 }, [w, h * d]);
    t.levels = 1; t.volume = [w, h, d, 1];
    return t;
  }

  // Decode an ImageTexture url the SDK has no pixels for: RGBA8, bottom row first, no colour conversion.
  // Decoded images by url list and base, shared by every item and rebuild that names them.
  _decodeURL(urls, base, cubeGeneration) {
    const cube = cubeGeneration !== undefined;
    const key = JSON.stringify([urls, base || '', cube]);
    let p = this.decoded.get(key);
    if (!p || p.generation !== cubeGeneration) {
      this.decoded.set(key, p = this._fetchImage(urls, base, cube));
      p.generation = cubeGeneration;
      p.then(img => { p.image = img; });
    }
    return p;
  }
  _whenDecoded(decoded, install) {
    if (decoded.image !== undefined) { install(decoded.image); return; }
    const p = decoded.then(install).finally(() => this.pending.delete(p));
    this.pending.add(p);
  }
  async _fetchImage(urls, base, cube) {
    for (const u of urls) {
      try {
        const res = await fetch(new URL(u, base || document.baseURI));
        if (!res.ok) continue;
        const blob = await res.blob(), head = new Uint8Array(await blob.arrayBuffer());
        if (cube && String.fromCharCode(...head.subarray(0, 4)) === 'DDS ') {
          const image = ddsCube(head, this.device.limits.maxTextureDimension2D);
          if (image === undefined) continue; // Malformed or unsupported DDS.
          return image;
        }
        const bmp = await createImageBitmap(blob, { colorSpaceConversion: 'none', premultiplyAlpha: 'none', imageOrientation: 'flipY' });
        // A successfully resolved 2D image stops URL fallback but has no cube layers.
        if (cube) { bmp.close(); return null; }
        const d = this.device, t = d.createTexture({ size: [bmp.width, bmp.height], format: 'rgba8unorm',
          usage: GPUTextureUsage.COPY_DST | GPUTextureUsage.COPY_SRC | GPUTextureUsage.RENDER_ATTACHMENT });
        d.queue.copyExternalImageToTexture({ source: bmp, flipY: false }, { texture: t, premultipliedAlpha: false }, [bmp.width, bmp.height]);
        const row = Math.ceil(bmp.width * 4 / 256) * 256, buf = d.createBuffer({ size: row * bmp.height, usage: GPUBufferUsage.COPY_DST | GPUBufferUsage.MAP_READ });
        const enc = d.createCommandEncoder();
        enc.copyTextureToBuffer({ texture: t }, { buffer: buf, bytesPerRow: row }, [bmp.width, bmp.height]);
        d.queue.submit([enc.finish()]);
        await buf.mapAsync(GPUMapMode.READ);
        const src = new Uint8Array(buf.getMappedRange()), rgba = new Uint8Array(bmp.width * bmp.height * 4);
        for (let y = 0; y < bmp.height; y++) rgba.set(src.subarray(y * row, y * row + bmp.width * 4), y * bmp.width * 4);
        buf.unmap(); buf.destroy(); t.destroy();
        return { width: bmp.width, height: bmp.height, rgba, alpha: imageAlpha(head, rgba) };
      } catch { /* next url */ }
    }
    return null;
  }

  _readMaterial(id, includeBack) {
    const br = this.browser, b = br.b, M = br.M;
    return b.scoped(a => {
      const out = a.out();
      br._check(b.fn.x3d_session_item_material(br.session, id, out));
      const mp = b.u32(out);
      try {
        const md = a.struct('x3d_material_data'); br._check(b.fn.x3d_material_view(mp, md));
        const m = b.read('x3d_material_data', md), td = a.struct('x3d_texture_data'), list = [];
        const image = t => {
          const n = t.width * t.height * 4;
          return { urls: Array.from({ length: t.url_count }, (_, k) => b.xstr(b.read('x3d_string', t.urls + k * 8))),
            base: b.str(t.base_url), width: t.width, height: t.height,
            rgba: t.rgba && n && t.depth <= 1 ? M.HEAPU8.slice(t.rgba, t.rgba + n) : null };
        };
        for (let i = 0; i < m.texture_count; i++) {
          br._check(b.fn.x3d_material_texture(mp, i, td));
          const t = b.read('x3d_texture_data', td), n = t.width * t.height * 4;
          // §34.4: cube faces arrive front, back, left, right, top, bottom; kept in Texture.hpp CubeFace order.
          let faces = null;
          if (t.source === C.X3D_TEXTURE_CUBE && (t.rgba || t.stage_count)) {
            faces = new Array(6).fill(null);
            const order = [0, 1, 3, 2, 4, 5];
            if (t.depth === 6 && t.rgba && n) {
              for (let k = 0; k < 6; k++) faces[order[k]] = { width: t.width, height: t.height, rgba: M.HEAPU8.slice(t.rgba + n * k, t.rgba + n * (k + 1)) };
            } else {
              const sd = a.struct('x3d_texture_data');
              for (let k = 0; k < Math.min(6, t.stage_count); k++)
                if (b.fn.x3d_material_texture_stage(mp, i, k, sd) === C.X3D_OK) faces[order[k]] = image(b.read('x3d_texture_data', sd));
            }
          }
          let volume = null;
          if (t.source === C.X3D_TEXTURE_3D) {
            if (t.rgba && n && t.depth >= 1) volume = { width: t.width, height: t.height, depth: t.depth, rgba: M.HEAPU8.slice(t.rgba, t.rgba + n * t.depth) };
            else {
              const sd = a.struct('x3d_texture_data'), slices = [];
              for (let k = 0; k < t.stage_count; k++)
                slices.push(b.fn.x3d_material_texture_stage(mp, i, k, sd) === C.X3D_OK ? image(b.read('x3d_texture_data', sd)) : null);
              if (slices.length) volume = { slices };
            }
            if (volume) volume.repeat = [t.repeat_s, t.repeat_t, t.repeat_r];
          }
          const P = t.tex_coord_gen_parameter ? Array.from(M.HEAPF32.subarray(t.tex_coord_gen_parameter >> 2, (t.tex_coord_gen_parameter >> 2) + t.tex_coord_gen_parameter_count)) : [];
          list.push({ slot: t.slot, source: t.source, target: t.target, channel: t.texcoord_set, ...image(t), components: t.components, faces, volume,
            refresh: t.refresh_generation,
            genMode: t.has_tex_coord_gen ? (t.tex_coord_gen_mode || 1) : 0, genParams: P,
            genXform: Array.from(t.generated_transform), m3d: Array.from(t.texture3d_matrix),
            wrap: [t.boundary_mode[0] || (t.repeat_s ? 1 : 3), t.boundary_mode[1] || (t.repeat_t ? 1 : 3)],
            border: t.border_color, mag: t.mag_filter, min: t.min_filter, mipmaps: !!t.generate_mipmaps,
            aniso: t.anisotropic_degree || 1, mode: b.str(t.multi_mode), sourceArg: b.str(t.multi_source),
            func: b.str(t.multi_function), factor: [...t.multi_color, t.multi_alpha] });
        }
        const box = a.bytes(4); b.fn.x3d_material_volume_box_default(mp, box);
        let backMaterial = null;
        if (includeBack && m.has_back_material && m.back_material_constraint_met) {
          // Compatible materials share the same effective texture inputs.
          br._check(b.fn.x3d_material_back(mp, out));
          br._check(b.fn.x3d_material_view(b.u32(out), md));
          backMaterial = b.read('x3d_material_data', md);
        }
        return { material: m, backMaterial, list, boxDefault: !!M.HEAPU8[box] };
      } finally { b.fn.x3d_material_free(mp); }
    });
  }

  // Material textures into slots: base stages first (BASE_COLOR, DIFFUSE, or EMISSIVE on an
  // unlit material, in authored order), then one texture per other slot (MaterialShader buildTextures).
  _itemTextures({ list, boxDefault }, model) {
    const unlit = model === C.X3D_MATERIAL_UNLIT;
    const isBase = t => t.slot === C.X3D_TEXTURE_BASE_COLOR || t.slot === C.X3D_TEXTURE_DIFFUSE || (unlit && t.slot === C.X3D_TEXTURE_EMISSIVE);
    const slots = new Array(SLOTS).fill(null);
    const stages = list.filter(isBase).slice(0, 4);
    stages.forEach((t, k) => { slots[k] = t; });
    const phys = model === C.X3D_MATERIAL_PHYSICAL;
    const other = { [C.X3D_TEXTURE_NORMAL]: 4, [C.X3D_TEXTURE_EMISSIVE]: 5,
      [phys ? C.X3D_TEXTURE_METALLIC_ROUGHNESS : C.X3D_TEXTURE_SPECULAR]: 6,
      [C.X3D_TEXTURE_OCCLUSION]: 7, [C.X3D_TEXTURE_AMBIENT]: 8, [C.X3D_TEXTURE_SHININESS]: 9 };
    for (const t of list) { const k = other[t.slot]; if (k !== undefined && !slots[k] && !(unlit && t.slot === C.X3D_TEXTURE_EMISSIVE)) slots[k] = t; }
    const buf = this.device.createBuffer({ size: TEXS_BYTES, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
    const entry = { texBuffer: buf, texGroup: null, texViews: new Array(SLOTS).fill(this.white), texSlots: slots, stageCount: stages.length, boxDefault, alpha: false };
    // MaterialDesc::alphaTexture(): a colour stage with 2 or 4 components (or, unreported, a pixel alpha below 255).
    for (const t of stages) {
      if (t.faces || t.volume || !t.rgba) continue;
      if (t.components >= 1 && t.components <= 4) entry.alpha ||= t.components === 2 || t.components === 4;
      else for (let i = 3; i < t.rgba.length && !entry.alpha; i += 4) entry.alpha = t.rgba[i] !== 255;
    }
    const isStage = k => k < stages.length;
    const bind = (buffer, views) => {
      const data = new ArrayBuffer(TEXS_BYTES), f = new Float32Array(data), u = new Uint32Array(data);
      slots.forEach((t, k) => {
        const o = k * TEX_BYTES / 4, tex = views[k];
        if (!t) return;
        const bound = tex !== this.white;
        f[o] = tex.width; f[o + 1] = tex.height; u[o + 2] = t.mipmaps ? tex.levels || 1 : 1; u[o + 3] = bound ? 1 : 0;
        u[o + 4] = t.wrap[0]; u[o + 5] = t.wrap[1]; u[o + 6] = t.mag; u[o + 7] = t.min;
        f.set(t.border, o + 8);
        u[o + 12] = t.channel; f[o + 13] = t.aniso;
        const [mr, ma] = (t.mode || 'MODULATE').split(',');
        u[o + 14] = X3DWebGPUView.modeId(mr); u[o + 15] = X3DWebGPUView.modeId(ma ?? mr);
        u[o + 16] = { DIFFUSE: 1, SPECULAR: 2, FACTOR: 3 }[t.sourceArg] || 0;
        u[o + 17] = { COMPLEMENT: 1, ALPHAREPLICATE: 2 }[t.func] || 0;
        u[o + 84] = phys && (k < 4 || k === 5) ? 1 : 0;   // colour textures decode from sRGB (buildTextures)
        u[o + 18] = t.genMode; u[o + 19] = t.source === C.X3D_TEXTURE_CUBE || t.source === C.X3D_TEXTURE_GENERATED_CUBE ? 1 : t.volume ? 2 : 0;
        f.set(t.factor, o + 20);
        const g = (i, fb) => i < t.genParams.length ? t.genParams[i] : fb;
        if (t.genMode === 8 || t.genMode === 9) { f.set([g(0, 1), g(1, 1), g(2, 1), g(3, 0), g(4, 0), g(5, 0)], o + 24); }
        else if (t.genMode === 10 || t.genMode === 11) { f.set([g(0, 1), g(1, 0), g(2, 0), g(3, 0)], o + 24); }
        for (let r = 0; r < 3; r++) f.set(t.genXform.slice(r * 3, r * 3 + 3), o + 32 + r * 4);
        for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) f[o + 44 + c * 4 + r] = t.m3d[r * 4 + c];
        if (tex.faces) tex.faces.forEach((fc, i) => f.set(fc, o + 60 + i * 4));
        if (tex.volume) { f.set(tex.volume, o + 60); f.set([...t.volume.repeat.map(Number), t.mag === 3 || t.mag === 4 ? 1 : 0], o + 64); }
      });
      u[SLOTS * TEX_BYTES / 4] = stages.length;
      this.device.queue.writeBuffer(buffer, 0, data);
      return this.device.createBindGroup({ layout: this.texLayout, entries: [{ binding: 0, resource: { buffer } },
        ...views.map((t, k) => ({ binding: k + 1, resource: t.createView({ dimension: '2d-array' }) }))] });
    };
    const write = () => { entry.texGroup = bind(buf, entry.texViews); };
    if (slots.some(t => t?.target)) entry.bindCaptures = buffer =>
      bind(buffer, slots.map((t, k) => this.images.get(t?.target) || entry.texViews[k]));
    slots.forEach((t, k) => {
      if (!t) return;
      const mip = t.mipmaps && [3, 4, 6, 7].includes(t.min);
      if (t.volume) {
        const sl = t.volume.slices;
        if (!sl || !sl.some(x => x && !x.rgba && x.urls.length)) { entry.texViews[k] = this._uploadVolume(t.volume); return; }
        const p = Promise.all(sl.map(x => x && !x.rgba && x.urls.length ? this._decodeURL(x.urls, x.base) : x)).then(imgs => {
          if (!this.destroyed && !entry.released) { entry.texViews[k] = this._uploadVolume({ ...t.volume, slices: imgs }); write(); }
        }).finally(() => this.pending.delete(p));
        this.pending.add(p);
        return;
      }
      if (t.faces) {
        const need = t.faces.map(fc => fc && !fc.rgba && fc.urls.length ? this._decodeURL(fc.urls, fc.base) : null);
        if (!need.some(Boolean)) { entry.texViews[k] = this._uploadCube(t.faces); return; }
        const p = Promise.all(need).then(imgs => {
          const faces = t.faces.map((fc, i) => imgs[i] || (fc && fc.rgba ? fc : null));
          if (!this.destroyed && !entry.released) { entry.texViews[k] = this._uploadCube(faces); write(); }
        }).finally(() => this.pending.delete(p));
        this.pending.add(p);
        return;
      }
      if (t.rgba && t.width && t.height) entry.texViews[k] = this._uploadTexture(t, mip);
      else if ((t.source === C.X3D_TEXTURE_URL || t.source === C.X3D_TEXTURE_CUBE) && t.urls.length) {
        const cube = t.source === C.X3D_TEXTURE_CUBE;
        this._whenDecoded(this._decodeURL(t.urls, t.base, cube ? t.refresh : undefined), img => {
          if (!img || this.destroyed || entry.released) return;
          entry.texViews[k] = cube ? this._uploadImageCube(img) : this._uploadTexture(img, mip);
          if (cube) entry.imageCube = true;
          if (isStage(k) && img.alpha) entry.alpha = true;
          if (entry.texGroup) write();
        });
      }
    });
    write();
    return entry;
  }
  _releaseTextures(entry) {
    if (entry.gpu) for (const g of entry.gpu) g.destroy();
    entry.released = true;
    if (!entry.texBuffer) return;                 // splat and volume items own no material textures
    entry.texBuffer.destroy();
    for (const t of entry.texViews) if (t !== this.white) t.destroy();
  }
  /** Resolves when every texture image started so far has been decoded. */
  async texturesReady() { while (this.pending.size) await Promise.all([...this.pending]); }

  // The light list and per-placement indices belong to one C feed snapshot.
  // EnvironmentLight field edits can leave the ordinary light delta unchanged.
  _readEnvironmentLights() {
    const br = this.browser, b = br.b, d = this.device;
    // A light snapshot is rebuilt every tick. Reuse the upload while the
    // same decoded image supplies any diffuse or specular cube.
    const previous = this.envImages, images = new Map();
    this.envImages = images;
    this.envIndices?.destroy(); this.envIndices = null;
    this.environmentLights = [];
    b.scoped(a => {
      const out = a.out(); br._check(b.fn.x3d_session_environment_lights(br.session, out));
      const lights = b.u32(out);
      try {
        br._check(b.fn.x3d_environment_lights_count(lights, out));
        const n = b.u32(out), ld = a.struct('x3d_environment_light_data'), td = a.struct('x3d_texture_data');
        const texture = (i, which) => {
          br._check(b.fn.x3d_environment_lights_texture(lights, i, which, td));
          const t = b.read('x3d_texture_data', td), nearest = t.mag_filter === 3 || t.mag_filter === 4;
          if (t.source === C.X3D_TEXTURE_GENERATED_CUBE) return { target: t.target, nearest };
          if (t.source === C.X3D_TEXTURE_CUBE && !t.rgba && t.url_count) {
            const urls = Array.from({ length: t.url_count }, (_, j) => b.xstr(b.read('x3d_string', t.urls + j * 8)));
            const ref = { nearest };
            this._whenDecoded(this._decodeURL(urls, b.str(t.base_url), t.refresh_generation), img => {
              if (!img || this.destroyed || images !== this.envImages) return;
              ref.image = images.get(img) || previous.get(img) || this._uploadImageCube(img);
              images.set(img, ref.image);
            });
            return ref;
          }
          if (!t.rgba || t.depth !== 6 || !t.width || !t.height) return null;
          const bytes = t.width * t.height * 4;
          const rgba = [0, 1, 3, 2, 4, 5].map(f => {
            const p = t.rgba + f * bytes;
            return br.M.HEAPU8.subarray(p, p + bytes);
          });
          const image = this._uploadImageCube({ width: t.width, height: t.height, rgba });
          images.set(t, image);
          return { image, nearest };
        };
        for (let i = 0; i < n; i++) {
          br._check(b.fn.x3d_environment_lights_get(lights, i, ld));
          const light = b.read('x3d_environment_light_data', ld), p = light.diffuse_coefficients >> 2;
          this.environmentLights.push({ ...light, sh: p ? br.M.HEAPF32.slice(p, p + 27) : null,
            diffuse: light.has_diffuse_texture ? texture(i, 0) : null, specular: light.has_specular_texture ? texture(i, 1) : null });
        }
        const ids = a.bytes(n * 4), indices = [];
        for (const [id, it] of this.items) {
          it.envStart = indices.length;
          if (n) {
            br._check(b.fn.x3d_environment_lights_for_item(lights, br.session, id, ids, n, out));
            for (const i of br.M.HEAPU32.subarray(ids >> 2, (ids >> 2) + b.u32(out))) {
              // planLayers scopes even global lights to their own pass.
              const light = this.environmentLights[i];
              if (light.target === it.target && (it.target || light.layer === it.layer)) indices.push(i);
            }
          }
          it.envCount = indices.length - it.envStart;
        }
        if (indices.length) {
          this.envIndices = d.createBuffer({ size: indices.length * 4, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
          d.queue.writeBuffer(this.envIndices, 0, new Uint32Array(indices));
        }
      } finally { b.fn.x3d_environment_lights_free(lights); }
    });
    for (const [key, image] of previous) if (!images.has(key)) image.destroy();
  }

  _envBuffer(size, usage) {
    const buf = this.device.createBuffer({ size, usage });
    this.frameResources.push(buf);
    return buf;
  }

  _projectIrradiance(encoder, image) {
    const d = this.device;
    if (!this.shared.irradiance) {
      const module = d.createShaderModule({ label: 'irradiance', code: IRRADIANCE_WGSL });
      const pipeline = entryPoint => d.createComputePipeline({ layout: 'auto', compute: { module, entryPoint } });
      this.shared.irradiance = { project: pipeline('project'), convolve: pipeline('convolve') };
    }
    const { project, convolve } = this.shared.irradiance;
    const columns = this._envBuffer(6 * image.width * SH_BYTES, GPUBufferUsage.STORAGE);
    const sh = this._envBuffer(SH_BYTES, GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_SRC);
    const dispatch = (pipeline, entries, x, y) => {
      const pass = encoder.beginComputePass();
      pass.setPipeline(pipeline);
      pass.setBindGroup(0, d.createBindGroup({ layout: pipeline.getBindGroupLayout(0), entries }));
      pass.dispatchWorkgroups(x, y); pass.end();
    };
    const sums = { binding: 1, resource: { buffer: columns } };
    dispatch(project, [{ binding: 0, resource: image.createView({ dimension: '2d-array' }) }, sums], Math.ceil(image.width / 64), 6);
    dispatch(convolve, [sums, { binding: 2, resource: { buffer: sh } }], 1, 1);
    return sh;
  }

  // Every scoped light can have a different specular map. Pack their six-layer
  // images in strips so the shader uses one texture binding for the whole list.
  _specularRegions(encoder, images) {
    const d = this.device, regions = new Map();
    this.specularAtlas = null;
    if (!images.size) return regions;
    if (images.size === 1) {
      const [image] = images;
      this.specularAtlas = image;
      return regions.set(image, [0, 0, image.width, image.height]);
    }
    let y = 0, layer = 0, width = 0, height = 0;
    for (const image of images) {
      if (y + image.height > d.limits.maxTextureDimension2D) { y = 0; layer += 6; }
      regions.set(image, [y, layer, image.width, image.height]);
      y += image.height;
      width = Math.max(width, image.width); height = Math.max(height, y);
    }
    this.specularAtlas = d.createTexture({ size: [width, height, layer + 6], format: 'rgba8unorm',
      usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST });
    this.frameResources.push(this.specularAtlas);
    for (const [image, [row, firstLayer]] of regions)
      encoder.copyTextureToTexture({ texture: image }, { texture: this.specularAtlas, origin: [0, row, firstLayer] },
        [image.width, image.height, 6]);
    return regions;
  }

  _prepareEnvironment(encoder) {
    this.envData = null; this.specularAtlas = null;
    if (!this.envIndices) return;
    const lights = this.environmentLights;
    const imageOf = t => t?.image || this.images.get(t?.target);
    const regions = this._specularRegions(encoder, new Set(lights.map(e => imageOf(e.specular)).filter(Boolean)));
    const data = new ArrayBuffer(lights.length * ENV_BYTES), f = new Float32Array(data), u = new Uint32Array(data);
    this.envData = this._envBuffer(data.byteLength, GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST);
    const projected = new Map();
    lights.forEach((e, i) => {
      const o = i * ENV_BYTES / 4;
      for (let k = 0; k < 3; k++) f.set(e.environment_to_world.slice(k * 4, k * 4 + 3), o + k * 4);
      f.set(e.color.map(c => c * e.intensity), o + 12);
      u[o + 15] = !e.sh && e.diffuse?.target ? 1 : 0;
      f.set(e.color.map(c => c * e.ambient_intensity), o + 16);
      u[o + 19] = (e.specular?.target ? 1 : 0) | (e.specular?.nearest ? 2 : 0);
      const region = regions.get(imageOf(e.specular));
      if (region) u.set(region, o + 20);
      if (e.sh) {
        for (let k = 0; k < 9; k++) f.set(e.sh.subarray(k * 3, k * 3 + 3), o + 24 + k * 4);
      } else {
        const img = imageOf(e.diffuse);
        if (img) {
          if (!projected.has(img)) projected.set(img, this._projectIrradiance(encoder, img));
          encoder.copyBufferToBuffer(projected.get(img), 0, this.envData, (o + 24) * 4, SH_BYTES);
        }
      }
    });
    this.device.queue.writeBuffer(this.envData, 0, data);
  }

  // §42 projectors, the images they project (one atlas) and the items each reaches.
  _readProjectors() {
    const br = this.browser, b = br.b, M = br.M;
    const gen = (this.projectorGen = (this.projectorGen || 0) + 1);
    const read = b.scoped(a => {
      const out = a.out(); br._check(b.fn.x3d_session_projectors(br.session, out));
      const pp = b.u32(out);
      try {
        const cnt = a.out(); br._check(b.fn.x3d_projectors_count(pp, cnt));
        const n = Math.min(MAX_PROJECTORS, b.u32(cnt)), pd = a.struct('x3d_projector_data'), td = a.struct('x3d_texture_data'), list = [];
        for (let i = 0; i < n; i++) {
          br._check(b.fn.x3d_projectors_get(pp, i, pd));
          const P = b.read('x3d_projector_data', pd);
          let img = null;
          if (b.fn.x3d_projectors_texture(pp, i, td) === C.X3D_OK) {
            const t = b.read('x3d_texture_data', td), bytes = t.width * t.height * 4;
            img = { urls: Array.from({ length: t.url_count }, (_, k) => b.xstr(b.read('x3d_string', t.urls + k * 8))), base: b.str(t.base_url),
              width: t.width, height: t.height, rgba: t.rgba && bytes && t.depth <= 1 ? M.HEAPU8.slice(t.rgba, t.rgba + bytes) : null,
              wrap: [t.boundary_mode[0] || (t.repeat_s ? 1 : 3), t.boundary_mode[1] || (t.repeat_t ? 1 : 3)], mag: t.mag_filter, border: t.border_color };
          }
          list.push({ ...P, img });
        }
        const masks = new Map(), buf = a.bytes(4 * 64), got = a.out();
        for (const id of this.items.keys()) {
          let mask = 0;
          if (n && b.fn.x3d_projectors_for_item(pp, br.session, id, buf, 64, got) === C.X3D_OK)
            for (const k of M.HEAPU32.subarray(buf >> 2, (buf >> 2) + Math.min(64, b.u32(got)))) if (k < n) mask |= 1 << k;
          masks.set(id, mask);
        }
        return { list, masks };
      } finally { b.fn.x3d_projectors_free(pp); }
    });
    this.projectors = read.list;
    for (const [id, mask] of read.masks) this.items.get(id).projectorMask = mask;
    const build = imgs => {
      if (gen !== this.projectorGen || this.destroyed) return;
      const ok = imgs.map(im => im && im.rgba && im.width && im.height ? im : null);
      if (this.projectorAtlas !== this.white) this.projectorAtlas.destroy();
      this.projectorAtlas = this.white;
      this.projectors.forEach(P => { P.region = [0, 1, 1, 0]; });
      if (ok.some(Boolean)) {
        const W = Math.max(...ok.map(im => im ? im.width : 1)), H = ok.reduce((h, im) => h + (im ? im.height : 0), 0);
        const t = this.device.createTexture({ size: [W, H], format: 'rgba8unorm', usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST });
        let y = 0;
        ok.forEach((im, i) => {
          if (!im) return;
          this.device.queue.writeTexture({ texture: t, origin: [0, y] }, im.rgba, { bytesPerRow: im.width * 4 }, [im.width, im.height]);
          this.projectors[i].region = [y, im.width, im.height, 1]; y += im.height;
        });
        this.projectorAtlas = t;
      }
    };
    const imgs = this.projectors.map(P => P.img);
    build(imgs);
    if (imgs.some(im => im && !im.rgba && im.urls.length)) {
      const p = Promise.all(imgs.map(im => im && !im.rgba && im.urls.length ? this._decodeURL(im.urls, im.base) : im))
        .then(dec => build(dec)).finally(() => this.pending.delete(p));
      this.pending.add(p);
    }
  }

  // Background panorama faces (front, back, left, right, top, bottom) into one atlas, CubeFace order.
  _backgroundFaces(L) {
    const gen = (L.bgGen = (L.bgGen || 0) + 1);
    const order = [0, 1, 3, 2, 4, 5], src = new Array(6).fill(null);
    L.env.faces.forEach((fc, k) => { src[order[k]] = fc; });
    const build = imgs => {
      if (gen !== L.bgGen || this.destroyed || L.dropped) return;
      if (L.bgAtlas && L.bgAtlas !== this.white) L.bgAtlas.destroy();
      const ok = imgs.map(im => im && im.rgba && im.width && im.height ? im : null);
      L.bgFaces = src.map(() => [0, 1, 1, 0]);
      L.bgAtlas = this.white;
      if (ok.some(Boolean)) {
        const W = Math.max(...ok.map(im => im ? im.width : 1)), H = ok.reduce((h, im) => h + (im ? im.height : 0), 0);
        const t = this.device.createTexture({ size: [W, H], format: 'rgba8unorm', usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST });
        let y = 0;
        ok.forEach((im, i) => {
          if (!im) return;
          this.device.queue.writeTexture({ texture: t, origin: [0, y] }, im.rgba.subarray(0, im.width * im.height * 4), { bytesPerRow: im.width * 4 }, [im.width, im.height]);
          L.bgFaces[i] = [y, im.width, im.height, 1]; y += im.height;
        });
        L.bgAtlas = t;
      }
    };
    build(src);
    if (src.some(fc => fc && !fc.rgba && fc.urls.length)) {
      const p = Promise.all(src.map(fc => fc && !fc.rgba && fc.urls.length ? this._decodeURL(fc.urls, fc.baseURL) : fc))
        .then(build).finally(() => this.pending.delete(p));
      this.pending.add(p);
    }
  }

  _writeBackground(L, view, proj, target, capture) {
    const e = L.env, buf = new ArrayBuffer(BG_BYTES), f = new Float32Array(buf), u = new Uint32Array(buf);
    f.set(mul(invert(Float32Array.from(e.orientation)), invert(view)), 0);
    f[16] = proj[0]; f[17] = proj[5]; u[18] = proj[11] === 0 ? 1 : 0; f[19] = 1 - e.transparency;
    const ramp = (cols, angs, o) => {
      const nc = Math.min(16, cols.length / 3), na = Math.min(15, angs.length);
      for (let i = 0; i < nc; i++) { f.set(cols.slice(i * 3, i * 3 + 3), o + i * 4); if (i >= 1 && i - 1 < na) f[o + i * 4 + 3] = angs[i - 1]; }
      return [nc, na];
    };
    [u[20], u[21]] = ramp(e.skyColor, e.skyAngle, 24);
    [u[22], u[23]] = ramp(e.groundColor, e.groundAngle, 88);
    // a ground angle past the last colour still bounds the ground (CPU: groundAngle.back())
    if (e.groundAngle.length && e.groundColor.length / 3 <= e.groundAngle.length) f[88 + Math.min(15, e.groundAngle.length) * 4 + 3] = e.groundAngle[e.groundAngle.length - 1];
    const order = [0, 1, 3, 2, 4, 5];
    u[200] = capture ? 1 : 0;
    // A panorama composites over the clear colour and leaves an opaque pixel.
    u[201] = L.target && L.bgAtlas !== this.white ? 1 : 0;
    L.bgFaces.forEach((r, i) => f.set(r, 152 + i * 4));
    e.faces.forEach((fc, k) => { if (!fc) return; const o = 176 + order[k] * 4; u[o] = fc.repeatS ? 1 : 3; u[o + 1] = fc.repeatT ? 1 : 3; u[o + 2] = 1; });
    this.device.queue.writeBuffer(target, 0, buf);
    return this.device.createBindGroup({ layout: this.shared.bgLayout, entries: [{ binding: 0, resource: { buffer: target } },
      { binding: 1, resource: L.bgAtlas.createView() }] });
  }

  _captureEnvironment(index) {
    const br = this.browser, b = br.b, M = br.M;
    return b.scoped(a => {
      const out = a.out();
      br._check(b.fn.x3d_session_rendered_texture_environment(br.session, index, out));
      const ep = b.u32(out);
      try {
        const d = a.struct('x3d_environment_data'), fd = a.struct('x3d_texture_data');
        br._check(b.fn.x3d_environment_view(ep, d));
        const e = b.read('x3d_environment_data', d);
        const floats = (p, n) => M.HEAPF32.slice(p >> 2, (p >> 2) + n);
        const faces = Array.from({ length: 6 }, (_, i) => {
          if (b.fn.x3d_environment_face(ep, i, fd) !== C.X3D_OK) return null;
          const t = b.read('x3d_texture_data', fd);
          return { width: t.width, height: t.height, repeatS: t.repeat_s, repeatT: t.repeat_t,
            urls: Array.from({ length: t.url_count }, (_, k) => b.xstr(b.read('x3d_string', t.urls + k * 8))),
            baseURL: b.str(t.base_url), rgba: t.rgba ? M.HEAPU8.slice(t.rgba, t.rgba + t.width * t.height * 4) : null };
        });
        return { hasBackground: !!e.has_background, orientation: e.background_orientation, transparency: e.background_transparency,
          skyColor: floats(e.sky_color, 3 * e.sky_color_count), skyAngle: floats(e.sky_angle, e.sky_angle_count),
          groundColor: floats(e.ground_color, 3 * e.ground_color_count), groundAngle: floats(e.ground_angle, e.ground_angle_count),
          fogColor: e.fog_color, fogType: e.fog_type, fogVisibilityRange: e.fog_visibility_range, faces };
      } finally { b.fn.x3d_environment_free(ep); }
    });
  }

  _readCaptures() {
    const br = this.browser, b = br.b;
    for (const L of this.rendered) {
      L.dropped = true;
      if (L.bgAtlas && L.bgAtlas !== this.white) L.bgAtlas.destroy();
    }
    this.rendered = []; this.cubes = [];
    // A one-shot capture (RenderedTexture update NEXT_FRAME_ONLY, GeneratedCubeMapTexture
    // NEXT_FRAME_ONLY) asks for a draw during one tick only. A host that ticks and syncs twice
    // before drawing still draws it: the request stays pending until render() consumes it.
    const pending = br.session === this.captureSession ? this.pendingCaptures : new Set();
    this.pendingCaptures = new Set();
    const keep = t => {
      if (!t.render && pending.has(t.target)) t.render = 1;
      if (t.render) this.pendingCaptures.add(t.target);
    };
    b.scoped(a => {
      const count = a.out(), td = a.struct('x3d_rendered_texture_data');
      br._check(b.fn.x3d_session_rendered_texture_count(br.session, count));
      for (let i = 0; i < b.u32(count); i++) {
        br._check(b.fn.x3d_session_rendered_texture(br.session, i, td));
        const t = b.read('x3d_rendered_texture_data', td);
        keep(t);
        if (t.render) {
          t.env = this._captureEnvironment(i);
          this._backgroundFaces(t);
        }
        this.rendered.push(t);
      }
      const out = a.out();
      br._check(b.fn.x3d_session_generated_cube_maps(br.session, out));
      const maps = b.u32(out);
      try {
        br._check(b.fn.x3d_generated_cube_maps_count(maps, count));
        const cd = a.struct('x3d_generated_cube_map_data'), got = a.out();
        for (let i = 0; i < b.u32(count); i++) {
          br._check(b.fn.x3d_generated_cube_maps_get(maps, i, cd));
          const cube = b.read('x3d_generated_cube_map_data', cd);
          const ids = a.bytes(cube.user_count * 4);
          br._check(b.fn.x3d_generated_cube_maps_users(maps, i, ids, cube.user_count, got));
          cube.users = new Set(br.M.HEAPU32.subarray(ids >> 2, (ids >> 2) + b.u32(got)));
          keep(cube);
          this.cubes.push(cube);
        }
      } finally { b.fn.x3d_generated_cube_maps_free(maps); }
    });
    const live = new Set([...this.rendered, ...this.cubes].map(t => t.target));
    for (const [key, target] of this.captureTargets) if (!live.has(key) || br.session !== this.captureSession) {
      this._releaseCapture(target);
      this.captureTargets.delete(key); this.images.delete(key);
    }
    this.captureSession = br.session;
  }

  _releaseCapture(t) {
    t.color.destroy(); t.depth.destroy(); t.output.destroy(); t.spare?.destroy();
  }

  _captureTarget(desc, w, h, layers, mipmaps) {
    const levels = mipmaps ? 1 + Math.floor(Math.log2(Math.max(w, h))) : 1;
    let t = this.captureTargets.get(desc.target);
    if (t && t.color.width === w && t.color.height === h && t.output.levels === levels) return t;
    // Earlier passes encoded this frame may still sample the previous size.
    if (t) this.retiredCaptures.push(t);
    const usage = GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING;
    const image = () => {
      const texture = this.device.createTexture({ size: [w, h, layers], format: 'rgba8unorm', mipLevelCount: levels, usage: usage | GPUTextureUsage.COPY_SRC });
      texture.levels = levels;
      if (layers === 6) texture.faces = Array.from({ length: 6 }, (_, i) => [0, w, h, i + 1]);
      return texture;
    };
    t = { color: this.device.createTexture({ size: [w, h], format: 'rgba8unorm', usage }),
      depth: this.device.createTexture({ size: [w, h], format: 'depth32float', usage }),
      output: image(), spare: layers === 6 ? image() : null };
    this.captureTargets.set(desc.target, t);
    return t;
  }

  /** Pull the whole feed (snapshot) or the changes since the last call. */
  sync(full = false) {
    const br = this.browser, d = br.delta(full);
    if (d.lights || full) {
      this.lights = br.lights();
      this.fitShadows = this.lights.some(l => l.type === C.X3D_LIGHT_DIRECTIONAL && shadowEnabled(l));
    }
    if (full) { for (const it of this.items.values()) this._releaseTextures(it.tex); this.items.clear(); }
    for (const id of d.removed) { const it = this.items.get(id); if (it) this._releaseTextures(it.tex); this.items.delete(id); }
    const changedMeshes = new Set([...d.added, ...d.geometry]);
    const touched = new Set([...changedMeshes, ...d.material]);
    for (const id of d.skin) {
      const it = this.items.get(id);
      if (it && !changedMeshes.has(id)) it.mesh = this._mesh(id, it.mesh);
    }
    if (d.lights) for (const [id, it] of this.items) if (!it.splats) touched.add(id);
    // A moved mesh keeps its mesh, material and textures: re-read only its placement.
    for (const id of d.transform) {
      const it = this.items.get(id);
      if (touched.has(id)) continue;
      if (it?.splats) { it.model = br.itemTransform(id); continue; }
      if (!it || it.volume || it.clipCount) { touched.add(id); continue; }
      it.model = br.itemTransform(id);
      it.clip = br.b.scoped(a => { const c = a.bytes(16); br._check(br.b.fn.x3d_session_item_clip(br.session, id, c)); return Array.from(br.M.HEAPF32.subarray(c >> 2, (c >> 2) + 4)); });
    }
    for (const id of touched) {
      const info = br.b.scoped(a => { const s = a.struct('x3d_item_info');
        br._check(br.b.fn.x3d_session_item_info(br.session, id, s));
        const t = a.out(); br._check(br.b.fn.x3d_session_item_render_target(br.session, id, t));
        return { ...br.b.read('x3d_item_info', s), target: BigInt(br.b.u32(t)) }; });
      if (info.role !== C.X3D_ITEM_VISUAL) continue;
      if (info.kind === C.X3D_ITEM_SPLATS || info.kind === C.X3D_ITEM_VOLUME) {
        const old = this.items.get(id);
        if (old) this._releaseTextures(old.tex);
        this.items.set(id, info.kind === C.X3D_ITEM_SPLATS ? this._readSplats(id, info) : this._readVolume(id, info));
        continue;
      }
      const particles = info.kind === C.X3D_ITEM_PARTICLES;
      if (!particles && info.kind !== C.X3D_ITEM_MESH) continue;
      const old = this.items.get(id);
      if (old) this._releaseTextures(old.tex);
      const lights = this._itemLights(id);
      const mesh = !old || changedMeshes.has(id) ? this._mesh(id) : old.mesh;
      if (this.fitShadows && !particles) mesh.positions ??= br.itemMesh(id, true).positions;
      const surface = this._readMaterial(id, particles || mesh.topology === C.X3D_TRIANGLES && !mesh.solid);
      const m = surface.material;
      const pointSprite = !!m.point_sprite;
      this.items.set(id, { id, mesh, particles, pointSprite, model: br.itemTransform(id), material: m, backMaterial: surface.backMaterial,
        tex: this._itemTextures(surface, pointSprite && !mesh.hasNormals ? C.X3D_MATERIAL_UNLIT : m.model),
        lights, castShadow: !!info.cast_shadow, localFog: info.local_fog, layer: info.layer, target: info.target, viewport: Array.from(info.viewport),
        clip: br.b.scoped(a => { const c = a.bytes(16); br._check(br.b.fn.x3d_session_item_clip(br.session, id, c)); return Array.from(br.M.HEAPF32.subarray(c >> 2, (c >> 2) + 4)); }),
        clipCount: Math.min(6, info.clip_plane_count), clipPlanes: Float32Array.from(info.clip_planes) });
    }
    // A morph can publish a new geometry version every tick.
    if (full || d.removed.length || d.geometry.length || d.skin.length) {
      const live = new Set(Array.from(this.items.values(), it => it.mesh));
      for (const [key, g] of this.meshes) if (!live.has(g)) {
        g.vb.destroy(); g.ib?.destroy(); this.meshes.delete(key);
      }
    }
    if (d.camera || full) this.unbound = !br.viewpoints().some(v => v.bound);
    // §35 layers: re-read each sync (cameras follow navigation); environments when they change.
    const layers = br.layers(), envChanged = d.background || d.fog || full || layers.length !== this.layers.length;
    if (envChanged) for (const L of this.layers) { L.dropped = true; if (L.bgAtlas && L.bgAtlas !== this.white) L.bgAtlas.destroy(); }
    this.layers = layers.map((ld, i) => {
      const L = envChanged ? { env: br.environment(i) } : this.layers[i];
      Object.assign(L, { ordinal: ld.ordinal, viewport: Array.from(ld.viewport), headlight: !!ld.headlight, camera: ld.camera });
      if (envChanged) this._backgroundFaces(L);
      return L;
    });
    this._readCaptures();
    this._readEnvironmentLights();
    if (d.lights || full || touched.size) this._readProjectors();
    if (d.background || d.fog || full) {
      this.localFogs = br.b.scoped(a => {
        const n = a.out(); br._check(br.b.fn.x3d_session_local_fog_count(br.session, n));
        const s = a.struct('x3d_local_fog_data'), list = [];
        for (let i = 0; i < br.b.u32(n); i++) { br._check(br.b.fn.x3d_session_local_fog(br.session, i, s)); list.push(br.b.read('x3d_local_fog_data', s)); }
        return list;
      });
    }
  }

  _projection(aspect, splatDepth = false) {
    const c = this.camera;
    let near = c.near_plane > 0 ? c.near_plane : 0.1, far = c.far_plane > near ? c.far_plane : 1000;
    const p = new Float32Array(16);
    if (c.ortho) {
      let [l, b, r, t] = c.ortho_extent;
      const cx = (l + r) / 2, cy = (b + t) / 2; let hw = (r - l) / 2, hh = (t - b) / 2;
      if (aspect > hw / hh) hw = hh * aspect; else hh = hw / aspect;
      p[0] = 1 / hw; p[5] = 1 / hh; p[12] = -cx / hw; p[13] = -cy / hh;
      p[10] = 1 / (near - far); p[14] = near / (near - far); p[15] = 1;
    } else {
      const f = 1 / Math.tan((c.field_of_view > 0 ? c.field_of_view : Math.PI / 4) / 2);
      p[0] = aspect >= 1 ? f / aspect : f; p[5] = aspect >= 1 ? f : f * aspect;
      p[10] = far / (near - far); p[11] = -1; p[14] = near * far / (near - far);
    }
    // Mixed MSAA layers compare a constant splat depth to each covered
    // triangle sample. Interpolate in cpu_raster's [-1, 1] depth range
    // before mapping both to WebGPU depth, preserving near-equal depths.
    if (splatDepth) {
      p[10] = (c.ortho ? 2 : far + near) / (near - far);
      p[14] = (c.ortho ? far + near : 2 * near * far) / (near - far);
    }
    return p;
  }

  // World bounds of the placements in this scene, excluding other capture targets.
  _bounds(items) {
    const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
    for (const it of items) {
      const { lo: a, hi: b } = it.mesh; if (!(a[0] <= b[0])) continue;
      for (let c = 0; c < 8; c++) {
        const p = xformPoint(it.model, [c & 1 ? b[0] : a[0], c & 2 ? b[1] : a[1], c & 4 ? b[2] : a[2]]);
        for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], p[k]); hi[k] = Math.max(hi[k], p[k]); }
      }
    }
    const center = lo.map((v, k) => (v + hi[k]) / 2);
    return { center, diag: lo[0] <= hi[0] ? Math.hypot(...lo.map((v, k) => hi[k] - v)) : -1 };
  }

  _fitClip(camera, { center, diag }) {
    if (!(diag > 0)) return camera;
    return { ...camera, far_plane: Math.max(diag * 100, Math.hypot(...xformPoint(camera.view, center)) + diag),
      near_plane: Math.max(1.17549435e-38, diag * 0.001) };
  }

  // SceneRender fits an unbound main camera along (0.45, 0.35, 1) with a 1.25 margin.
  _fittedCamera(camera, bounds) {
    const { center, diag } = bounds;
    if (diag < 0) return camera;
    const fov = camera.field_of_view > 0 && camera.field_of_view < Math.PI ? camera.field_of_view : 0.7854;
    const radius = diag > 0 ? diag / 2 : 1;
    const distance = radius / Math.sin(Math.max(0.1, fov) / 2) * 1.25;
    const n = Math.hypot(0.45, 0.35, 1), dir = [0.45 / n, 0.35 / n, 1 / n];
    // lookAt takes SFVec3f positions. If the eye and centre coincide on an
    // axis at that precision, its direction component must be zero as well.
    const eye = center.map((c, k) => {
      const e = c + dir[k] * distance;
      return Math.fround(e) === Math.fround(c) ? c : e;
    });
    const norm = v => { const l = Math.hypot(...v); return v.map(x => x / l); };
    const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
    const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    const f = norm(center.map((c, k) => c - eye[k])), sv = norm(cross(f, [0, 1, 0])), u = cross(sv, f);
    const view = new Float32Array([sv[0], u[0], -f[0], 0, sv[1], u[1], -f[1], 0, sv[2], u[2], -f[2], 0,
      -dot(sv, eye), -dot(u, eye), dot(f, eye), 1]);
    return this._fitClip({ ...camera, view, field_of_view: fov }, bounds);
  }

  // Store each placement's full list: a light that cannot fit in the
  // depth array still contributes, even after eight point lights.
  _writeLightIndices(items) {
    const indices = [];
    for (const it of items) {
      if (it.splats || it.volume) continue;
      it.lightStart = indices.length;
      indices.push(it.lights.length);
      for (const i of it.lights) indices.push(i);
    }
    this.lightIndices = this._pooled(this.lightPool, 0, Math.max(4, 4 * indices.length), GPUBufferUsage.STORAGE);
    if (indices.length) this.device.queue.writeBuffer(this.lightIndices, 0, new Uint32Array(indices));
  }

  _lighting(draws, view, cameraToWorld, used) {
    const lights = this.lights, faces = [];
    const data = new ArrayBuffer((lights.length + 1) * LIGHT_BYTES);
    const f = new Float32Array(data), u = new Uint32Array(data);
    const put = (slot, kind, dir, pos, color, ambient, radius, beam, cutoff, atten) => {
      const o = slot * (LIGHT_BYTES / 4);
      f.set(dir, o); f[o + 3] = kind; f.set(pos, o + 4); f[o + 7] = radius;
      f.set(color, o + 8); f[o + 11] = beam; f.set(ambient, o + 12); f[o + 15] = cutoff; f.set(atten, o + 16);
      return o;
    };
    lights.forEach((l, i) => {
      const kind = l.type === C.X3D_LIGHT_DIRECTIONAL ? 0 : l.type === C.X3D_LIGHT_POINT ? 1 : 2;
      const o = put(i, kind, xformDir(view, l.direction), xformPoint(view, l.location),
        l.color.map(c => c * l.intensity), l.color.map(c => c * l.ambient_intensity),
        l.radius, l.beam_width, l.cut_off_angle, l.attenuation);
      if (kind) {
        const falloff = mul32(l.world_to_falloff, cameraToWorld);
        for (let c = 0; c < 3; c++) f.set(falloff.subarray(4 * c, 4 * c + 3), o + 20 + 4 * c);
      }
      if (!shadowEnabled(l) || faces.length === MAX_SHADOW_FACES) return;
      const scoped = draws.filter(d => d.it.mesh.ib && d.it.mesh.count && d.it.lights.includes(i));
      const casters = scoped.filter(d => !d.blend && d.it.castShadow && d.it.mesh.topology === C.X3D_TRIANGLES);
      if (!casters.length) return;
      const views = shadowFrusta(l, scoped);
      if (!views.length || faces.length + views.length > MAX_SHADOW_FACES) return;
      f[o + 19] = Math.min(1, l.shadow_intensity);
      u[o + 32] = faces.length; u[o + 33] = views.length;
      for (const { view, proj } of views)
        faces.push({ view, proj, casters, eyeToClip: mul32(proj, mul32(view, cameraToWorld)) });
    });
    put(lights.length, 0, [0, 0, -1], [0, 0, 0], [1, 1, 1], [0, 0, 0], 0, 0, 0, [1, 0, 0]);   // §23.4.4 headlight
    const buffer = this._pooled(this.lightPool, used.lights++, data.byteLength, GPUBufferUsage.STORAGE);
    this.device.queue.writeBuffer(buffer, 0, data);
    if (faces.length > (this.shadowDepth?.depthOrArrayLayers || 0)) {
      if (this.shadowDepth) this.frameResources.push(this.shadowDepth);
      this.shadowDepth = this.device.createTexture({ size: [SHADOW_SIDE, SHADOW_SIDE, faces.length],
        format: 'depth32float', usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING });
    }
    return { faces, buffer, depth: this.shadowDepth };
  }

  _drawShadowMaps(encoder, lighting, used) {
    if (!lighting.faces.length) return;
    const depthOnly = this.shared.depthOnly ??= this.device.createRenderPipeline({
      layout: this.device.createPipelineLayout({ bindGroupLayouts: [this.frameLayout, this.itemLayout] }),
      vertex: { module: this.module, entryPoint: 'vsDepth', buffers: [{ arrayStride: STRIDE * 4,
        attributes: [{ shaderLocation: 0, offset: 0, format: 'float32x3' }] }] },
      depthStencil: { format: 'depth32float', depthWriteEnabled: true, depthCompare: 'less', depthBiasSlopeScale: 1 },
    });
    for (const [layer, face] of lighting.faces.entries()) {
      const target = this._pooled(this.framePool, used.frames++, FRAME_BYTES);
      const f = new Float32Array(FRAME_BYTES / 4);
      f.set(face.view); f.set(face.proj, 16);
      const inverse = invert(face.view);
      for (let c = 0; c < 3; c++) f.set(inverse.subarray(4 * c, 4 * c + 3), EYE_TO_WORLD_OFF / 4 + 4 * c);
      this.device.queue.writeBuffer(target, 0, f);
      const pass = encoder.beginRenderPass({ colorAttachments: [], depthStencilAttachment: {
        view: lighting.depth.createView({ dimension: '2d', baseArrayLayer: layer, arrayLayerCount: 1 }),
        depthLoadOp: 'clear', depthClearValue: 1, depthStoreOp: 'store' } });
      pass.setBindGroup(0, this._frameGroup(target)); // never sample the active depth attachment
      for (const { it, slot, texGroup } of face.casters) {
        const g = it.mesh;
        const discard = it.clipCount || g.glyph || !it.material.filled || it.material.alpha_mode === C.X3D_ALPHA_MASK;
        if (discard) {
          pass.setPipeline(this._pipeline(g.topology, false, g.ccw, false, false, 'depth32float', 1, false, false));
          pass.setBindGroup(2, texGroup);
        } else pass.setPipeline(depthOnly);
        pass.setBindGroup(1, this.itemGroup, [slot * ITEM_BYTES]);
        pass.setVertexBuffer(0, g.vb);
        pass.setIndexBuffer(g.ib, 'uint32'); pass.drawIndexed(g.count);
      }
      pass.end();
    }
  }

  _writeFrame(region, target, headlight, lighting, splatDepth = false) {
    const view = new Float32Array(this.camera.view), buf = new ArrayBuffer(FRAME_BYTES);
    const f = new Float32Array(buf), u = new Uint32Array(buf);
    f.set(view, 0); f.set(this._projection(region.width / region.height, splatDepth), 16);
    u[35] = splatDepth ? 1 : 0;
    u[32] = this.lights.length; u[33] = headlight ? 1 : 0; u[34] = this.projectors.length; f.set([region.width, region.height, region.x, region.y], 36);
    lighting?.faces.forEach((face, i) => f.set(face.eyeToClip, SHADOW_OFF / 4 + i * 16));
    this.projectors.forEach((P, i) => {
      const o = PROJ_OFF / 4 + i * (PROJ_BYTES / 4), parallel = P.type === C.X3D_PROJECTOR_PARALLEL, im = P.img;
      f.set(P.view, o); f.set(P.projection, o + 16); f.set(P.region || [0, 1, 1, 0], o + 32);
      u[o + 36] = im ? im.wrap[0] : 1; u[o + 37] = im ? im.wrap[1] : 1; u[o + 38] = im ? im.mag : 1; u[o + 39] = parallel ? 1 : 0;
      if (im) f.set(im.border, o + 40);
      f[o + 44] = P.near_distance; f[o + 45] = P.far_distance;
      f.set(parallel ? xformDir(view, P.direction) : xformPoint(view, P.location), o + 48);
      f.set(P.color.map(c => c * P.intensity), o + 52); f.set(P.color.map(c => c * P.ambient_intensity), o + 56);
    });
    if (this.envIndices) {
      const inverse = invert(view);
      for (let c = 0; c < 3; c++) f.set(inverse.subarray(4 * c, 4 * c + 3), EYE_TO_WORLD_OFF / 4 + 4 * c);
    }
    this.device.queue.writeBuffer(target, 0, buf);
    return view;
  }

  _writeItem(slot, it, height, blend) {
    const buf = new ArrayBuffer(ITEM_BYTES), f = new Float32Array(buf), u = new Uint32Array(buf), m = it.material;
    f.set(it.model, 0); f.set(transpose(invert(it.model)), 16);
    const unlit = m.model === C.X3D_MATERIAL_UNLIT, phys = m.model === C.X3D_MATERIAL_PHYSICAL;
    const putMaterial = (o, mat) => {
      f.set(phys ? mat.base_color : mat.diffuse, o); f[o + 3] = 1 - mat.transparency;
      f.set(mat.emissive, o + 4); f[o + 7] = phys ? 0 : mat.ambient_intensity;
      f.set(phys ? [0, 0, 0] : mat.specular, o + 8); f[o + 11] = mat.shininess;
      f[o + 12] = mat.metallic; f[o + 13] = mat.roughness;
      f[o + 14] = mat.normal_scale; f[o + 15] = mat.occlusion_strength;
    };
    putMaterial(32, m);
    if (it.backMaterial) putMaterial(48, it.backMaterial);
    const triangles = it.mesh.topology === C.X3D_TRIANGLES;
    // §11.2.2.5: authored normals light lines and points; without them they take the unlit colour.
    u[64] = unlit || (!triangles && !it.mesh.hasNormals) ? 1 : phys ? 2 : 0;
    u[65] = it.mesh.hasColors;
    u[66] = it.lightStart; u[67] = it.mesh.hasNormals ? 1 : 0;
    const fog = it.localFog >= 0 ? this.localFogs[it.localFog]
      : { color: this.env.fogColor, fog_type: this.env.fogType, visibility_range: this.env.fogVisibilityRange };
    if (fog && fog.visibility_range > 0) { f.set(fog.color, 68); f[71] = fog.fog_type === C.X3D_FOG_EXPONENTIAL ? 2 : 1; f[72] = fog.visibility_range; }
    u[73] = triangles ? it.clipCount : 0;
    u[74] = m.alpha_mode === C.X3D_ALPHA_MASK ? 2 : 0; f[75] = m.alpha_cutoff;
    u[76] = it.mesh.hasTc3 ? 1 : it.tex.boxDefault ? 2 : 0; u[77] = it.projectorMask || 0;
    u[78] = it.mesh.glyph ? 1 : 0; u[79] = it.tex.texSlots.some(Boolean) ? 1 : 0;
    f.set(it.clipPlanes.subarray(0, 4 * it.clipCount), 80);
    f.set([...(unlit ? m.emissive : phys ? m.base_color : m.diffuse), 1 - m.transparency], 104);
    f.set(m.hatch_color, 108); u[111] = m.hatch_style;
    u[112] = triangles ? m.filled : 1; u[113] = triangles ? m.hatched : 0;
    u[114] = it.backMaterial && !it.mesh.solid ? 1 : 0; u[115] = height;
    f.set(m.point_attenuation, 116); f[119] = m.line_applied ? m.linewidth_scale : 1;
    f[120] = m.point_size_scale; f[121] = m.point_size_min; f[122] = m.point_size_max;
    u[123] = it.pointSprite ? 1 : 0;
    u[124] = blend ? 1 : 0; u[125] = it.envStart; u[126] = it.envCount; u[127] = it.mesh.ib ? 1 : 0;
    this.device.queue.writeBuffer(this.itemBuf, slot * ITEM_BYTES, buf);
  }

  // §12.4.4 a dashed line (LineProperties applied, linetype 2-5): each segment's pattern offset, as Rasterizer
  // drawLines accumulates it: the clipped screen length of the segments before it in its chain, a chain
  // restarting where a segment does not begin at the previous one's end. Null for anything drawn solid.
  _dashGroup(it, view, region, n) {
    const g = it.mesh, m = it.material;
    if (g.topology !== C.X3D_LINES || !g.primGroup || !g.indices || !m.line_applied || !(m.line_type >= 2 && m.line_type <= 5)) return null;
    const mvp = mul(this._projection(region.width / region.height), mul(view, it.model));
    const V = g.vertices, I = g.indices, segs = Math.floor(I.length / 2), data = new Float32Array(2 + segs);
    data[0] = m.line_type; data[1] = Math.max(1, m.linewidth_scale > 0 ? m.linewidth_scale : 1);
    const clipOf = i => { const o = i * STRIDE, x = V[o], y = V[o + 1], z = V[o + 2];
      return [0, 1, 2, 3].map(r => mvp[r] * x + mvp[4 + r] * y + mvp[8 + r] * z + mvp[12 + r]); };
    let along = 0;
    for (let s = 0; s < segs; s++) {
      if (s === 0 || I[2 * s] !== I[2 * s - 1]) along = 0;
      data[2 + s] = along;
      const a = clipOf(I[2 * s]), b = clipOf(I[2 * s + 1]);
      let enter = 0, leave = 1;
      for (let k = 0; k < 6; k++) {                 // vsLine: x, y against w; z against [0, w]
        const axis = k >> 1, sg = k & 1 ? 1 : -1;
        const da = axis < 2 ? a[3] + sg * a[axis] : sg < 0 ? a[2] : a[3] - a[2];
        const db = axis < 2 ? b[3] + sg * b[axis] : sg < 0 ? b[2] : b[3] - b[2];
        if (da < 0 && db < 0) leave = -1;
        else if (da < 0) enter = Math.max(enter, da / (da - db));
        else if (db < 0) leave = Math.min(leave, da / (da - db));
      }
      if (enter > leave) continue;
      const pa = a.map((v, k) => v + (b[k] - v) * enter), pb = a.map((v, k) => v + (b[k] - v) * leave);
      if (!(pa[3] > 0 && pb[3] > 0)) continue;
      const sx = c => (c[0] / c[3] * 0.5 + 0.5) * region.width, sy = c => (c[1] / c[3] * 0.5 + 0.5) * region.height;
      along += Math.hypot(sx(pb) - sx(pa), sy(pb) - sy(pa));
    }
    let buf = this.dashPool[n];
    if (!buf || buf.size < data.byteLength) {
      buf?.destroy();
      buf = this.dashPool[n] = this.device.createBuffer({ size: Math.max(16, data.byteLength), usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
    }
    this.device.queue.writeBuffer(buf, 0, data);
    return this._primGroup(g.vb, g.ib, buf);
  }

  // Convert the top-down framebuffer to bottom-up texture pixels. Each material
  // samples the result through its ordinary sampler, including its mip levels.
  _storeCapture(encoder, image, face, color, depth, camera, channels, used) {
    const d = this.device;
    if (!this.shared.capturePipelines) {
      const module = d.createShaderModule({ label: 'capture', code: CAPTURE_WGSL });
      const pipeline = entryPoint => d.createRenderPipeline({ layout: 'auto', vertex: { module, entryPoint: 'vs' },
        fragment: { module, entryPoint, targets: [{ format: 'rgba8unorm' }] } });
      this.shared.capturePipelines = { store: pipeline('store'), mip: pipeline('mip') };
    }
    const { store, mip } = this.shared.capturePipelines;
    const level = i => image.createView({ dimension: '2d', baseArrayLayer: face, arrayLayerCount: 1, baseMipLevel: i, mipLevelCount: 1 });
    const draw = (pipeline, target, entries) => {
      const pass = encoder.beginRenderPass({ colorAttachments: [{ view: target, loadOp: 'clear', storeOp: 'store' }] });
      pass.setPipeline(pipeline);
      pass.setBindGroup(0, d.createBindGroup({ layout: pipeline.getBindGroupLayout(0), entries }));
      pass.draw(3); pass.end();
    };
    const buffer = this._pooled(this.captureParams, used.params++, 16);
    d.queue.writeBuffer(buffer, 0, new Float32Array([camera.near_plane, camera.far_plane, channels, +camera.ortho]));
    draw(store, level(0), [{ binding: 0, resource: color }, { binding: 1, resource: depth }, { binding: 2, resource: { buffer } }]);
    for (let i = 1; i < image.levels; i++) draw(mip, level(i), [{ binding: 0, resource: level(i - 1) }]);
  }

  // MaterialDesc::blended(): BLEND, or AUTO with transparency, RGBA vertex colours or a colour texture with alpha.
  _blended(it) {
    const m = it.material;
    if (m.alpha_mode === C.X3D_ALPHA_BLEND) return true;
    return m.alpha_mode === C.X3D_ALPHA_AUTO && (m.transparency > 0 || it.mesh.hasColors === 2 || !!it.tex.alpha);
  }

  /** Encode one frame into `colorView` (and a matching depth view) of size w x h. With samples 4,
   * both views are 4x multisampled and the frame resolves into `resolveView`. */
  render(encoder, colorView, depthView, w, h, resolveView) {
    for (const target of this.retiredCaptures) this._releaseCapture(target);
    this.retiredCaptures.length = 0;
    for (const r of this.frameResources) r.destroy();
    this.frameResources.length = 0;
    const used = { items: 0, lights: 1, frames: 0, backgrounds: 0, splats: new Set(), volumes: 0, particles: 0, dashes: 0, textures: 0, params: 0 };
    const items = [...this.items.values(), ...this._attachedItems()], main = items.filter(it => !it.target);
    this._writeLightIndices(items);
    const layers = [];
    for (const L of this.layers) {
      const region = viewportRegion(L.viewport, w, h);
      if (!region.width || !region.height) continue;
      const mine = main.filter(it => it.layer === L.ordinal);
      let camera = L.camera;
      if (this.layers.length === 1 && !L.ordinal && this.options.fitCamera && this.unbound)
        camera = this._fittedCamera(camera, this._bounds(main));
      layers.push({ ...L, camera, region, items: mine });
    }

    const side = v => Math.min(4096, Math.max(1, v));
    const captures = [];
    for (const t of this.rendered) {
      if (!t.render) continue;
      const mine = items.filter(it => it.target === t.target);
      captures.push({ desc: t, layer: t, items: mine, cameras: [this._fitClip(t.camera, this._bounds(mine))],
        w: side(t.width), h: side(t.height) });
    }
    for (const cube of this.cubes) {
      if (!cube.render || !layers.length) continue;
      const first = cube.users.values().next().value;
      // generatedCubePass searches in draw order, including background-only layers.
      const layer = layers.find(L => this.environmentLights.some(e => !e.target && e.layer === L.ordinal &&
        (e.diffuse?.target === cube.target || e.specular?.target === cube.target))) ||
        layers.find(L => L.items.some(it => it.id === first)) || layers[0];
      const cameras = cubeFaceViews(cube.origin).map(view => ({ ...layer.camera, view, ortho: false, field_of_view: Math.PI / 2 }));
      captures.push({ desc: cube, layer, items: layer.items.filter(it => !cube.users.has(it.id)), cameras,
        w: side(cube.size), h: side(cube.size) });
    }
    this._ensureItemBuffer(layers.reduce((n, L) => n + L.items.length, 0) +
      captures.reduce((n, c) => n + c.items.length * c.cameras.length, 0));

    const mipmaps = new Set();
    if (captures.length) for (const it of items) for (const t of it.tex.texSlots)
      if (t?.target && t.mipmaps && [3, 4, 6, 7].includes(t.min)) mipmaps.add(t.target);
    const sky = [...this.options.clearColor, 1], cubes = [];
    this._prepareEnvironment(encoder);
    for (const c of captures) {
      const { desc, cameras } = c, cube = cameras.length === 6;
      const target = this._captureTarget(desc, c.w, c.h, cameras.length, !cube && mipmaps.has(desc.target));
      const color = target.color.createView(), depth = target.depth.createView();
      const region = { x: 0, y: 0, width: c.w, height: c.h };
      for (const [face, camera] of cameras.entries()) {
        // All six faces of a generated cube share one eye and splat order.
        const layer = { ...c.layer, items: c.items, camera, region, splatTarget: desc.target };
        this._drawLayers(encoder, [layer], color, depth, c.w, c.h, undefined, used, true, cube ? sky : [0, 0, 0, 0]);
        this._storeCapture(encoder, target.output, face, color, depth, camera, cube ? 3 : desc.depth_map ? 0 : desc.color_depth, used);
      }
      // Nested RenderedTextures appear first. Other cubes sample last frame's faces.
      if (cube) cubes.push([desc.target, target]);
      else this.images.set(desc.target, target.output);
      this.pendingCaptures.delete(desc.target);
    }
    for (const [key, t] of cubes) {
      this.images.set(key, t.output);
      [t.output, t.spare] = [t.spare, t.output];
    }
    if (cubes.length && this.environmentLights.some(e => e.diffuse?.target || e.specular?.target))
      this._prepareEnvironment(encoder);
    this._drawLayers(encoder, layers, colorView, depthView, w, h, resolveView, used, false, sky);
    for (const [key, r] of this.splatPool) if (!used.splats.has(key)) {
      r.destroy();
      this.splatPool.delete(key);
    }
  }

  _drawLayers(encoder, layers, colorView, depthView, w, h, resolveView, used, capture, sky) {
    const n = capture ? 1 : this.samples, format = capture ? 'rgba8unorm' : this.format;
    const flip = r => [r.x, h - r.y - r.height, r.width, r.height];   // lower-left regions to WebGPU's top-left
    // Per layer (back to front): clear its depth, draw its Background, then its opaque and blended
    // items, each projected into its own viewport and scissored by its Layout clip.
    const plan = [];
    for (const L of layers) {
      const region = L.region;
      this.env = L.env; this.camera = L.camera;
      const view = new Float32Array(this.camera.view);
      const cameraToWorld = invert(view);
      const step = { region, bg: null, draws: [] };
      if (L.env.hasBackground && L.bgAtlas)
        step.bg = this._writeBackground(L, view, this._projection(region.width / region.height), this._pooled(this.bgPool, used.backgrounds++, BG_BYTES), capture);
      const mine = L.items;
      const opaque = [], blended = [], splats = [], volumes = [];
      for (const it of mine) (it.splats ? splats : it.volume ? volumes : this._blended(it) ? blended : opaque).push(it);
      // VolumeRender.hpp: back to front by eye depth of the placement origin; a disabled VolumeData style draws nothing.
      step.volumes = [];
      const proj = this._projection(region.width / region.height), viewProj = mul(proj, view);
      volumes.sort((a, b) => xformPoint(view, xformPoint(a.model, [0, 0, 0]))[2] - xformPoint(view, xformPoint(b.model, [0, 0, 0]))[2]);
      for (const it of volumes) {
        const v = it.volume;
        if (v.kind === C.X3D_VOLUME_DATA && v.styles[0] && !v.styles[0].enabled) continue;
        const resources = this._volumeResources(it);
        if (!resources) continue;
        const rect = this._volumeRect(it, viewProj, region);
        if (!rect.width || !rect.height) continue;
        const buf = this._writeVolume(it, used.volumes++, view, proj, [region.x, h - region.y - region.height, region.width, region.height], L.headlight);
        step.volumes.push({ ...resources, buf, rect });
      }
      if (splats.length) {
        const count = splats.reduce((sum, it) => sum + it.splats.count, 0);
        if (count) {
          const key = capture ? L.splatTarget : L.ordinal; // bigint target or numeric layer ordinal
          used.splats.add(key);
          const group = this._splatGroup(encoder, key, splats, count, view);
          const fb = this._pooled(this.framePool, used.frames++, FRAME_BYTES);
          // Fragment positions are relative to the target's top left.
          const viewport = { ...region, y: h - region.y - region.height };
          this._writeFrame(viewport, fb, L.headlight, null, n === 4 && opaque.some(it => it.mesh.topology === C.X3D_TRIANGLES));
          step.splats = { count, frame: this._frameGroup(fb), group };
        }
      }
      const depthOf = it => xformPoint(view, xformPoint(it.model, it.particles ? [0, 0, 0] : it.mesh.centroid))[2];
      blended.sort((a, b) => depthOf(a) - depthOf(b));            // far (more negative z) first
      // Prepare both passes before camera viewport and Layout clipping.
      // Expand sprites once, with the colour camera's right and up axes.
      const draws = [];
      for (let it of [...opaque, ...blended]) {
        const blend = this._blended(it);  // partition on the template, before expanding particles
        if (it.particles) {
          const m = this._readMesh(it.id, cameraToWorld);
          if (!m.indices?.length) continue;
          const mesh = this.particleMeshes[used.particles] = this._uploadMesh(m, this.particleMeshes[used.particles]);
          used.particles++;
          it = { ...it, mesh };
        }
        const samplesCapture = !!it.tex.bindCaptures && it.tex.texSlots.some(t => this.images.has(t?.target));
        const texGroup = samplesCapture ? it.tex.bindCaptures(this._pooled(this.capturePool, used.textures++, TEXS_BYTES)) : it.tex.texGroup;
        const slot = used.items++;
        this._writeItem(slot, it, h, blend);
        // Interpolate image cube directions, specular highlights and fog
        // from unsnapped vertices, as Rasterizer::rasterTriangle does.
        const preciseSurface = (it.backMaterial || it.material.hatched) &&
          (it.material.model === C.X3D_MATERIAL_PHYSICAL || it.localFog >= 0 || L.env.fogVisibilityRange > 0);
        draws.push({ it, blend, slot, texGroup, preciseCoordinates: samplesCapture || it.tex.imageCube || !!preciseSurface });
      }
      step.lighting = this._lighting(draws, view, cameraToWorld, used);
      const groups = new Map();
      for (const draw of draws) {
        const it = draw.it;
        const r = capture ? region : viewportRegion(it.viewport, w, h);
        if (!r.width || !r.height) continue;
        const splatDepth = n === 4 && !!step.splats && !draw.blend && it.mesh.topology === C.X3D_TRIANGLES;
        const key = `${r.x},${r.y},${r.width},${r.height},${splatDepth}`;
        let g = groups.get(key);
        if (!g) {
          const buf = this._pooled(this.framePool, used.frames++, FRAME_BYTES);
          this._writeFrame(r, buf, L.headlight, step.lighting, splatDepth);
          groups.set(key, g = { region: r, group: this._frameGroup(buf, step.lighting), splatDepth });
        }
        const c = capture ? region : viewportRegion(it.clip, w, h, true);
        const x0 = Math.max(r.x, c.x), y0 = Math.max(r.y, c.y), x1 = Math.min(r.x + r.width, c.x + c.width), y1 = Math.min(r.y + r.height, c.y + c.height);
        if (x1 <= x0 || y1 <= y0) continue;
        const prim = this._dashGroup(it, view, r, used.dashes++);
        step.draws.push({ ...draw, frame: g, prim, scissor: { x: x0, y: y0, width: x1 - x0, height: y1 - y0 } });
      }
      plan.push(step);
    }
    // Volumes read the layer's depth: they draw in a pass whose depth attachment is read-only.
    const begin = (first, readOnly) => encoder.beginRenderPass({
      colorAttachments: [{ view: colorView, resolveTarget: n > 1 ? resolveView : undefined,
        loadOp: first ? 'clear' : 'load', storeOp: 'store', clearValue: { r: sky[0], g: sky[1], b: sky[2], a: sky[3] } }],
      depthStencilAttachment: readOnly ? { view: depthView, depthReadOnly: true }
        : { view: depthView, depthLoadOp: first ? 'clear' : 'load', depthStoreOp: 'store', depthClearValue: 1 } });
    // Reuse the depth array only after the preceding view has sampled it.
    if (!plan.length) begin(true, false).end();
    for (const [index, step] of plan.entries()) {
      this._drawShadowMaps(encoder, step.lighting, used);
      let pass = begin(index === 0, false);
      pass.setViewport(...flip(step.region), 0, 1); pass.setScissorRect(...flip(step.region));
      pass.setPipeline(this.shared.clearPipeline(format, n)); pass.draw(3);
      if (step.bg) { pass.setPipeline(this.shared.bgPipeline(format, n)); pass.setBindGroup(0, step.bg); pass.draw(3); }
      for (const { it, blend, slot: i, texGroup, preciseCoordinates, frame, scissor, prim } of step.draws) {
        const g = it.mesh, r = frame.region;
        pass.setViewport(...flip(r), 0, 1); pass.setScissorRect(...flip(scissor));
        pass.setBindGroup(0, frame.group);
        const wide = g.topology === C.X3D_LINES && !!it.material.line_applied && it.material.linewidth_scale >= 1.5;
        const captureCoordinates = frame.splatDepth || capture || preciseCoordinates || it.envCount > 0 || step.lighting.faces.length > 0;
        pass.setPipeline(this._pipeline(g.topology, g.solid, g.ccw, blend, wide, format, n, captureCoordinates, it.envCount > 0));
        pass.setBindGroup(1, this.itemGroup, [i * ITEM_BYTES]);
        pass.setBindGroup(2, texGroup);
        if (g.topology !== C.X3D_TRIANGLES) {
          if (!g.primGroup) continue;                 // cpu_raster draws only indexed lines and points
          pass.setBindGroup(3, prim || g.primGroup);
          // Each line instance walks one segment. Each point instance draws one square.
          if (g.topology === C.X3D_LINES) pass.draw((Math.max(r.width, r.height) + 2) * (wide ? 6 : 1), Math.floor(g.count / 2));
          else pass.draw(4, g.count);
          continue;
        }
        if (captureCoordinates) {
          // One masked instance per depth sample. Using sample_index here
          // makes SwiftShader unroll the full material shader four times.
          g.primGroup ??= this._primGroup(g.vb, g.ib);
          pass.setBindGroup(3, g.primGroup);
          pass.draw(g.count, n);
          continue;
        }
        pass.setVertexBuffer(0, g.vb);
        if (g.ib) { pass.setIndexBuffer(g.ib, 'uint32'); pass.drawIndexed(g.count); } else pass.draw(g.count);
      }
      if (step.volumes.length) {
        pass.end(); pass = begin(false, true);
        pass.setViewport(...flip(step.region), 0, 1);
        pass.setPipeline(this.shared.volPipeline(format, n));
        for (const { atlas, tables, buf, rect } of step.volumes) {
          pass.setScissorRect(...flip(rect));
          pass.setBindGroup(0, this.device.createBindGroup({ layout: this.shared.volLayout[n], entries: [
            { binding: 0, resource: { buffer: buf } }, { binding: 1, resource: atlas }, { binding: 2, resource: depthView },
            ...tables.map((buffer, i) => ({ binding: 3 + i, resource: { buffer } }))] }));
          pass.draw(3);
        }
      }
      if (step.splats) {
        pass.setViewport(...flip(step.region), 0, 1); pass.setScissorRect(...flip(step.region));
        pass.setPipeline(this.shared.splatPipeline(format, n));
        pass.setBindGroup(0, step.splats.frame); pass.setBindGroup(1, step.splats.group);
        pass.setIndexBuffer(this.splatQuads, 'uint16');
        const batches = Math.floor(step.splats.count / SPLAT_BATCH), tail = step.splats.count % SPLAT_BATCH;
        if (batches) pass.drawIndexed(6 * SPLAT_BATCH, batches);
        if (tail) pass.drawIndexed(6 * tail, 1, 0, 0, batches);
      }
      pass.end();
    }
  }

}

// Framebuffer::resolve4 averages stored bytes and rounds half steps up. A native
// MSAA resolve may round ties differently, including at a particle silhouette.
function resolveBytes(view, encoder, source, target) {
  const d = view.device;
  const pipelines = view.shared.byteResolves ??= new Map();
  let pipeline = pipelines.get(view.format);
  if (!pipeline) {
    const module = d.createShaderModule({ label: 'resolve', code: `
      @group(0) @binding(0) var samples : texture_multisampled_2d<f32>;
      @vertex fn vs(@builtin(vertex_index) i : u32) -> @builtin(position) vec4f {
        return vec4f(vec2f(f32((i << 1u) & 2u), f32(i & 2u)) * 2.0 - 1.0, 0.0, 1.0);
      }
      @fragment fn fs(@builtin(position) p : vec4f) -> @location(0) vec4f {
        var sum = vec4f(0.0);
        for (var i = 0; i < 4; i++) { sum += round(textureLoad(samples, vec2i(p.xy), i) * 255.0); }
        return floor((sum + 2.0) * 0.25) / 255.0;
      }` });
    pipeline = d.createRenderPipeline({ layout: 'auto', vertex: { module, entryPoint: 'vs' },
      fragment: { module, entryPoint: 'fs', targets: [{ format: view.format }] } });
    pipelines.set(view.format, pipeline);
  }
  const pass = encoder.beginRenderPass({ colorAttachments: [{ view: target, loadOp: 'clear', storeOp: 'store' }] });
  pass.setPipeline(pipeline);
  pass.setBindGroup(0, d.createBindGroup({ layout: pipeline.getBindGroupLayout(0), entries: [{ binding: 0, resource: source }] }));
  pass.draw(3); pass.end();
}

/** Render the current feed into an offscreen w x h image; resolves to RGBA bytes, top row first. */
export async function renderToPixels(view, w, h) {
  const d = view.device;
  const n = view.samples;
  const color = d.createTexture({ size: [w, h], format: view.format, usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC });
  const byteResolve = n === 4 && (view.format === 'rgba8unorm' || view.format === 'bgra8unorm');
  const msaa = n > 1 ? d.createTexture({ size: [w, h], format: view.format, sampleCount: n,
    usage: GPUTextureUsage.RENDER_ATTACHMENT | (byteResolve ? GPUTextureUsage.TEXTURE_BINDING : 0) }) : null;
  // Volumes sample the depth buffer, so it is also a texture.
  const depth = d.createTexture({ size: [w, h], format: 'depth32float', sampleCount: n, usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.TEXTURE_BINDING });
  const row = Math.ceil(w * 4 / 256) * 256;
  const out = d.createBuffer({ size: row * h, usage: GPUBufferUsage.COPY_DST | GPUBufferUsage.MAP_READ });
  const enc = d.createCommandEncoder();
  const target = color.createView(), drawTarget = msaa ? msaa.createView() : target;
  view.render(enc, drawTarget, depth.createView(), w, h, byteResolve ? undefined : target);
  if (byteResolve) resolveBytes(view, enc, drawTarget, target);
  enc.copyTextureToBuffer({ texture: color }, { buffer: out, bytesPerRow: row }, [w, h]);
  d.queue.submit([enc.finish()]);
  await out.mapAsync(GPUMapMode.READ);
  const src = new Uint8Array(out.getMappedRange()), px = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; y++) px.set(src.subarray(y * row, y * row + w * 4), y * w * 4);
  out.unmap(); out.destroy(); color.destroy(); depth.destroy(); msaa?.destroy();
  return px;
}
