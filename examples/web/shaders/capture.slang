import shared.buffers;
import shared.color;
import shared.fullscreen;
[[vk::binding(0, 0)]] Texture2D<float4> color;
[[vk::binding(1, 0)]] DepthTexture2D depth;
[[vk::binding(2, 0)]] ConstantBuffer<float4> params; // near, white distance, channels, projection
[shader("vertex")]
float4 vs(uint i : SV_VertexID) : SV_Position { return fullscreen(i); }
[shader("fragment")]
float4 store(float4 p : SV_Position) : SV_Target {
  let xy = int2(int(p.x), size(color).y - 1 - int(p.y));
  var c = color.Load(int3(xy, 0));
  if (params.z == 0.0) {
    let z = depth.Load(int3(xy, 0));
    // Linear eye distance, black at near and white at far (or the scene bound).
    var distance = 1.0 - z;
    if (params.w <= 0.0 && z > 0.0) {
      let a = params.x * (1.0 - z);
      let span = select(params.w < 0.0, (params.y - params.x) * z, a + params.y * z);
      distance = min(1.0, a / span);
    }
    return float4(float3(floor(distance * 255.0 + 0.5) / 255.0), 1.0);
  }
  if (params.z <= 2.0) { c = float4(c.rrr, c.a); }
  if (params.z == 1.0 || params.z == 3.0) { c.a = 1.0; }
  return c;
}
[shader("fragment")]
float4 mip(float4 p : SV_Position) : SV_Target {
  let xy = int2(p.xy) * 2; let edge = size(color) - 1;
  var sum = float4(0.0);
  for (int y = 0; y < 2; y++) { for (int x = 0; x < 2; x++) {
    sum += round(color.Load(int3(min(edge, xy + int2(x, y)), 0)) * 255.0);
  }}
  return floor((sum + 2.0) * 0.25) / 255.0;
}
#ifdef FLOAT_TARGET
// A float target keeps the source precision through blending. Round it
// before a second blend or the final byte resolve.
[shader("fragment")]
float4 quantize(float4 p : SV_Position) : SV_Target {
  return storedBytes(color.Load(int3(int2(p.xy), 0)));
}
#endif
