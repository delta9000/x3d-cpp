// Project a bottom-up cube into irradiance / pi, as projectIrradiance does.
// Each invocation integrates one face column, at enough points per texel that
// a face has at least 16 along each side. The second pass sums columns and
// applies the cosine-lobe convolution to each band, once per captured image.
import shared.buffers;
import shared.color;
import shared.sh;
struct Faces { uint4 image[6]; };  // atlas row, width, height, layer + 1
[[vk::binding(0, 0)]] Texture2DArray<float4> cube;
[[vk::binding(1, 0)]] RWStructuredBuffer<Array<float4, 9>> columns;
[[vk::binding(2, 0)]] RWStructuredBuffer<float4> coefficients;
[[vk::binding(3, 0)]] ConstantBuffer<Faces> images;
[shader("compute")] [numthreads(64, 1, 1)]
void project(uint3 id : SV_DispatchThreadID) {
  let n = images.image[id.y].yz;
  if (id.x >= n.x) { return; }
  float3 sum[9] = {};
  let per = (n + 15u) / n;
  let points = n * per;
  for (uint i = 0u; i < per.x * points.y; i++) {
    let x = id.x * per.x + i % per.x;
    let y = i / per.x;
    let u = 2.0 * (float(x) + 0.5) / float(points.x) - 1.0;
    let v = 2.0 * (float(y) + 0.5) / float(points.y) - 1.0;
    float3 d;
    switch (id.y) {
      case 0u: { d = float3(u, v, -1.0); break; }
      case 1u: { d = float3(-u, v, 1.0); break; }
      case 2u: { d = float3(1.0, v, u); break; }
      case 3u: { d = float3(-1.0, v, -u); break; }
      case 4u: { d = float3(u, 1.0, v); break; }
      default: { d = float3(u, -1.0, -v); break; }
    }
    let r2 = 1.0 + u*u + v*v;
    let weight = 4.0 / float(points.x*points.y) / (r2 * sqrt(r2));
    let c = cube.Load(int4(int2(int(id.x), int(y / per.y)), int(id.y), 0)).xyz;
    let light = srgbToLinear(c);
    let basis = shBasis(d / length(d));
    for (uint k = 0u; k < 9u; k++) { sum[k] += light * basis[k] * weight; }
  }
  let column = id.y * uint(size(cube).x) + id.x;
  for (uint k = 0u; k < 9u; k++) { columns[column][k] = float4(sum[k], 0.0); }
}
[shader("compute")] [numthreads(9, 1, 1)]
void convolve(uint k : SV_GroupIndex) {
  var sum = float4(0.0);
  for (uint i = 0u; i < elements(columns); i++) { sum += columns[i][k]; }
  let band = select(k == 0u, 1.0, select(k < 4u, 2.0 / 3.0, 0.25));
  coefficients[k] = sum * band;
}
