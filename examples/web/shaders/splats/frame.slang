module frame;
// The projected splats of one layer. project.slang writes them in draw order,
// tiles.slang lists them per screen tile and composite.slang draws the lists.
public struct Frame { public float4x4 view; public float4x4 proj; public uint4 counts; public float4 viewport; };
[[vk::binding(0, 0)]] public ConstantBuffer<Frame> F;
public struct Splat { public float2 centre; public float depth; public float radius; public float3 conic; public float4 color; };
// Words of the tile grid. The totals are the 64-bit pair count, low word
// first, of each tile size from 16 px up. Each cell is a range of the pairs.
public static const uint GRID_SHIFT = 0u;
public static const uint GRID_COLUMNS = 1u;
public static const uint GRID_PAIRS = 2u;
public static const uint GRID_TOTALS = 3u;
public static const uint GRID_CELLS = 28u;
public float3 toLinear(float3 c) {
  // x^2.4 = x² fifthRoot(x²). Refine the native pow estimate once
  // because its error can move a final sRGB byte across a half step.
  let x = (c + 0.055) / 1.055;
  let y = pow(x, float3(0.4));
  let root = y + (x * x / (y * y * y * y) - y) * 0.2;
  return select(c <= float3(0.04045), c / 12.92, x * x * root);
}
// Match the CPU LOD path without a device-dependent pow seed.
public float3 lodLinear(float3 c) {
  let x = (c + 0.055) * (1.0f / 1.055f);
  let root = sqrt(x);
  var y = (root + sqrt(root)) * 0.5;
  for (int i = 0; i < 4; i++) {
    y += (x * x / (y * y * y * y) - y) * 0.2;
  }
  return select(c <= float3(0.04045), c / 12.92, x * x * y);
}
