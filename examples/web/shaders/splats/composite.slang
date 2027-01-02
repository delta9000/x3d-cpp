// Draw the splats of each tile over the scene. MULTISAMPLED composites every
// sample. For SPLAT_LOD see blend.slang.
import shared.fullscreen;
import splats.frame;
import splats.blend;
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
    let a = opacity(v, d);
    if (a > 0.0) { dst = float4(v.color.rgb, 1.0) * a + dst * (1.0 - a); }
  }
  return displayed(dst);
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
