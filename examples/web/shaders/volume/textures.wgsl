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
