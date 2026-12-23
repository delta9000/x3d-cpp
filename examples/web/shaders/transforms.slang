// Scatter changed transforms into the table that TRANSFORM_TABLE draws read.
struct Transform { float4x4 model; float4x4 normalModel; };
struct Update { Transform transform; uint slot; uint count; };
[[vk::binding(0, 0)]] StructuredBuffer<Update> updates; // the first holds the count
[[vk::binding(1, 0)]] RWStructuredBuffer<Transform> transforms;
[shader("compute")] [numthreads(64, 1, 1)]
void scatter(uint3 id : SV_DispatchThreadID) {
  if (id.x < updates[0].count) { transforms[updates[id.x].slot] = updates[id.x].transform; }
}
