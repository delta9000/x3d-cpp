// Draw the splats of each tile over the scene in linear light. MULTISAMPLED
// composites every sample. SPLAT_LOD transfers colours as the CPU's level of
// detail path does.
import shared.color;
import shared.fullscreen;
import splats.frame;
#ifdef SPLAT_LOD
import splats.lod_encode;
#endif
[[vk::binding(1, 0)]] StructuredBuffer<Splat> splats;
[[vk::binding(2, 0)]] StructuredBuffer<uint> grid;
[[vk::binding(3, 0)]] StructuredBuffer<uint2> pairs;
#ifdef MULTISAMPLED
[[vk::binding(4, 0)]] Texture2DMS<float4> scene;
[[vk::binding(5, 0)]] DepthTexture2DMS depths;
#else
[[vk::binding(4, 0)]] Texture2D<float4> scene;
[[vk::binding(5, 0)]] DepthTexture2D depths;
#endif
[shader("vertex")]
float4 vs(uint i : SV_VertexID) : SV_Position { return fullscreen(i); }
#ifdef SPLAT_LOD
float3 decoded(float3 c) { return lodLinear(c); }
float3 encoded(float3 c) { return lodEncode(c); }
#else
float3 decoded(float3 c) { return toLinear(c); }
float3 encoded(float3 c) { return linearToSrgbUnbounded(c); }
#endif
// SplatRender.hpp gaussian: native exp can disagree at byte boundaries.
float gaussian(float power) {
  let ln2 = 0.69314718056f;
  let k = uint(0.5 - power / ln2);
  let r = power + float(k) * ln2;
  var p = 1.0f / 5040.0;
  p = p * r + 1.0 / 720.0;
  p = p * r + 1.0 / 120.0;
  p = p * r + 1.0 / 24.0;
  p = p * r + 1.0 / 6.0;
  p = p * r + 0.5;
  p = p * r + 1.0;
  return (p * r + 1.0) / float(1u << k);
}
float4 composite(float2 pos, float4 bg, float depth) {
  let xy = floor(pos) + 0.5 - F.viewport.zw;
  let pixel = float2(xy.x, F.viewport.y - xy.y);
  if (any(pixel < float2(0.0)) || any(pixel >= F.viewport.xy)) { return bg; }
  var dst = float4(decoded(bg.rgb), bg.a);
  let tile = uint2(pixel) >> grid[GRID_SHIFT];
  let cell = GRID_CELLS + 2u * (tile.y * grid[GRID_COLUMNS] + tile.x);
  let first = grid[cell]; let last = grid[cell + 1u];
  for (uint j = first; j < last; j++) {
    let v = splats[pairs[j].y];
    let d = pixel - v.centre;
    if (v.depth <= depth || any(abs(d) > float2(v.radius))) { continue; }
    let p = -0.5 * (v.conic.x * d.x * d.x + 2.0 * v.conic.y * d.x * d.y + v.conic.z * d.y * d.y);
    if (p > 0.0 || p < -4.5) { continue; }
    let a = min(0.99, v.color.a * gaussian(p));
    if (a >= 1.0 / 255.0) { dst = float4(v.color.rgb, 1.0) * a + dst * (1.0 - a); }
  }
  return floor(float4(encoded(dst.rgb), dst.a) * 255.0 + 0.5) / 255.0;
}
[shader("fragment")]
#ifdef MULTISAMPLED
float4 fs(float4 pos : SV_Position, uint k : SV_SampleIndex) : SV_Target {
  let coord = int2(pos.xy);
  return composite(pos.xy, scene.Load(coord, int(k)), depths.Load(coord, int(k)));
}
#else
float4 fs(float4 pos : SV_Position) : SV_Target {
  let coord = int3(int2(pos.xy), 0);
  return composite(pos.xy, scene.Load(coord), depths.Load(coord));
}
#endif
