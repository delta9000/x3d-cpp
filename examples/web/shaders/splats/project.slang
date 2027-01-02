import shared.buffers;
import splats.frame;
import splats.projection;
[[vk::binding(6, 0)]] RWStructuredBuffer<Splat> output;
[shader("compute")] [numthreads(64, 1, 1)]
void project(uint3 id : SV_DispatchThreadID) {
  let i = id.x + id.y * 65535u * 64u;
  if (i < elements(order)) { output[i] = projected(i); }
}
