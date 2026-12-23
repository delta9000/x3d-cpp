implementing volume;
// The voxels, styles and lights of one volume, and the lookups in them.
struct VLight { float4 a; float4 color; float4 ldir; float4 lpos; float4 wpos; float4 wdir; float4 atten; float3x3 worldToFalloff; };
struct VTex { uint3 dims; uint base; uint components; };
struct VStyle { float4 v[14]; int density; uint first; uint count; };
struct Vol {
  float4x4 invVP; float4x4 invWorld; float4x4 world;
  float4 region;  // framebuffer x, top y, width, height
  float4 dims;  // box size, kind
  float4 ids;  // voxels, gradients, segment identifiers, light count
  float4 iso;  // surface tolerance, iso value count, top-level style count
  uint4 disabled[2];  // one bit per 8-bit segment identifier
  float4 fog;  // colour, type (0 none, 1 LINEAR, 2 EXPONENTIAL)
  float4 eye;  // world position, fog visibilityRange
};
[[vk::binding(0, 0)]] ConstantBuffer<Vol> V;
[[vk::binding(1, 0)]] Texture2DArray<float4> atlas;
#ifdef MULTISAMPLED
[[vk::binding(2, 0)]] DepthTexture2DMS depthTex;
#else
[[vk::binding(2, 0)]] DepthTexture2D depthTex;
#endif
[[vk::binding(3, 0)]] StructuredBuffer<VTex> textures;
[[vk::binding(4, 0)]] StructuredBuffer<VStyle> styles;
// (0, style) applies a leaf, (1, style, voxels2, child on) opens a blend, (2, style) closes it.
[[vk::binding(5, 0)]] StructuredBuffer<int4> ops;
[[vk::binding(6, 0)]] StructuredBuffer<float2> surfaces;  // sorted (iso value, style)
[[vk::binding(7, 0)]] StructuredBuffer<VLight> lights;

static float3 gOrigin;
static float3 gDir;
static float3 gView;
static int gDensity;
static float3 gSpacing;
static float gRefStep;
static float gStep;

float4 sv(int s, uint k) { return styles[s].v[k]; }
bool texOk(int i) { return i >= 0 && uint(i) < elements(textures) && textures[i].dims.x != 0u; }
bool vecTexOk(int i) { return texOk(i) && textures[i].components >= 3u; }
// Texture3D.hpp sampleVolume without repeat. Clamp before mapping the linear texel
// index into the array so interpolation never crosses into another volume.
float4 texel(VTex t, int3 i) {
  let j = uint3(clamp(i, int3(0), int3(t.dims) - 1));
  let index = t.base + j.x + t.dims.x * (j.y + t.dims.y * j.z);
  let page = uint3(size(atlas));
  let row = index / page.x;
  return unormBytes(atlas.Load(int4(uint2(index % page.x, row % page.y), row / page.y, 0)));
}
float4 samp(int i, float3 stp, bool interpolate) {
  let t = textures[i];
  let c = clamp(stp, float3(-1.0), float3(2.0)) * float3(t.dims);
  if (!interpolate) { return texel(t, int3(floor(c))); }
  let u = c - 0.5; let i0 = int3(floor(u)); let f = u - floor(u);
  var sum = float4(0.0);
  for (int k = 0; k < 8; k++) {
    let b = int3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
    let w = select(b == int3(1), f, 1.0 - f);
    sum += texel(t, i0 + b) * (w.x * w.y * w.z);
  }
  return sum;
}
int voxelsId() { return int(V.ids.x); }
float3 texCoord(float3 p) {
  let d = V.dims.xyz;
  return select(d != float3(0.0), p / d + 0.5, float3(0.5));
}
float scalar(float3 stp) { return samp(voxelsId(), stp, true).r; }
float3 gradient(float3 stp) {
  let gi = int(V.ids.y);
  if (vecTexOk(gi)) { let v = samp(gi, stp, true); return v.rgb * 2.0 - 1.0; }
  let d = 1.0 / float3(textures[voxelsId()].dims);
  return float3(scalar(stp + float3(d.x, 0.0, 0.0)) - scalar(stp - float3(d.x, 0.0, 0.0)),
               scalar(stp + float3(0.0, d.y, 0.0)) - scalar(stp - float3(0.0, d.y, 0.0)),
               scalar(stp + float3(0.0, 0.0, d.z)) - scalar(stp - float3(0.0, 0.0, d.z))) * 0.5;
}
float3 safeNormalize(float3 v) { let l = length(v); return select(l > 0.0, v / l, float3(0.0)); }
float3 normalAt(int s, float3 stp) {
  let ni = int(sv(s, 0u).z);
  if (vecTexOk(ni)) { return safeNormalize(samp(ni, stp, true).rgb * 2.0 - 1.0); }
  let g = gradient(stp);
  if (length(g) < 1e-6) { return float3(0.0); }
  return -safeNormalize(g / gSpacing);
}
float3 toLight(VLight L, float3 p) {
  if (L.a.x == 0.0) { return L.ldir.xyz; }
  return safeNormalize(L.lpos.xyz - p);
}
float lightDistance(VLight L, float3 p) {
  if (L.a.x == 0.0) { return 1e30; }
  return length(L.lpos.xyz - p);
}
