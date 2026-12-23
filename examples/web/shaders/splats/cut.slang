// The splat LOD cut of one view (ADR-0121), as selectSplats in SplatLod.cpp
// takes it. Every parent gets a diameter no larger than its parent's, so the
// nodes to split are the first ones by diameter and then by slot.
//
// A placement's node i has slot first + i. Its slots start on a block of 256,
// one workgroup per block. Node 1 is a root, node i has children 2i and 2i + 1,
// and nodes count to 2 count - 1 are the authored splats.
import shared.buffers;
import splats.scan;
static const uint DIGITS = 7u; // of 8 bits: four of the diameter, three of the slot
static const uint SLOTS = 0xffffffu;
struct Params { uint splits; uint pixels; uint blocks; };
struct Placed {
  float4x4 model;
  float4 depth; float4 sides[5];  // splatLodRows
  uint first;
  uint node; uint sh;  // of node 0 in the attribute arrays
  uint count;
  uint width;  // floats of SH per node
};
// Words of the state. The last node to split has this size and slot. The
// slot counts down from SLOTS.
static const uint STEP = 0u;
static const uint LEFT = 1u;
static const uint SIZE = 2u;
static const uint SLOT = 3u;
static const uint BINS = 4u;     // 256 of them
static const uint STARTS = 260u; // one per block
[[vk::binding(0, 0)]] ConstantBuffer<Params> params;
[[vk::binding(1, 0)]] StructuredBuffer<Placed> placed;
[[vk::binding(2, 0)]] StructuredBuffer<uint> blocks; // the placement of each
[[vk::binding(3, 0)]] RWStructuredBuffer<Atomic<uint>> sizes; // binary32 bits
[[vk::binding(4, 0)]] RWStructuredBuffer<Atomic<uint>> state;
[[vk::binding(0, 1)]] StructuredBuffer<float4> nodes; // centre, extent
[[vk::binding(1, 1)]] StructuredBuffer<float> reaches;
[shader("compute")] [numthreads(256, 1, 1)]
void measure(uint3 group : SV_GroupID, uint lane : SV_GroupIndex) {
  let j = blocks[group.x];
  let slot = 256u * group.x + lane;
  let i = slot - placed[j].first;
  uint size = 0u;
  if (i > 0u && i < placed[j].count) {
    let node = nodes[placed[j].node + i];
    let depth = along(placed[j].depth, node.xyz);
    size = 0x7f800000u;
    if (depth > 0.0) { size = asuint(node.w / depth); }
    let reach = reaches[placed[j].node + i];
    for (uint k = 0u; k < 5u; k++) {
      if (along(placed[j].sides[k], node.xyz) < -reach) { size = 0u; }
    }
  }
  sizes[slot].store(size);
}
float along(float4 row, float3 p) { return row.x * p.x + row.y * p.y + row.z * p.z + row.w; }

// Bound each diameter by those of all ancestors. An ancestor may already be
// bounded, which leaves the minimum as it is.
[shader("compute")] [numthreads(256, 1, 1)]
void settle(uint3 group : SV_GroupID, uint lane : SV_GroupIndex) {
  let first = placed[blocks[group.x]].first;
  let slot = 256u * group.x + lane;
  var size = sizes[slot].load();
  for (uint i = (slot - first) >> 1u; i > 0u && size > params.pixels; i >>= 1u) {
    size = min(size, sizes[first + i].load());
  }
  sizes[slot].store(size);
}

// Find the last node to split a digit at a time, from the highest.
[shader("compute")] [numthreads(256, 1, 1)]
void tally(uint3 gid : SV_DispatchThreadID) {
  let size = sizes[gid.x].load();
  let step = state[STEP].load();
  if (size <= params.pixels || step >= DIGITS) { return; }
  var key = size; var found = state[SIZE].load(); var place = 3u - step;
  if (step >= 4u) {
    if (size != state[SIZE].load()) { return; }
    key = (SLOTS - gid.x) << 8u; found = state[SLOT].load(); place = 7u - step;
  }
  // Two shifts, since one by 32 bits is undefined.
  if (((key >> (8u * place)) >> 8u) != found) { return; }
  state[BINS + ((key >> (8u * place)) & 255u)].add(1u);
}
[shader("compute")] [numthreads(1, 1, 1)]
void refine() {
  if (state[STEP].load() >= DIGITS) { return; }
  if (state[STEP].load() == 0u) { state[LEFT].store(params.splits); }
  uint digit = 256u;
  for (uint i = 256u; i > 0u; i--) {
    let members = state[BINS + i - 1u].exchange(0u);
    if (digit < 256u) { continue; }
    if (state[LEFT].load() <= members) { digit = i - 1u; } else { state[LEFT].store(state[LEFT].load() - members); }
  }
  if (params.splits == 0u) {
    state[SIZE].store(0xffffffffu); // split nothing
    state[STEP].store(DIGITS);
  } else if (digit == 256u) {
    state[SIZE].store(params.pixels + 1u); // split everything above the threshold
    state[STEP].store(DIGITS);
  } else {
    if (state[STEP].load() < 4u) { state[SIZE].store((state[SIZE].load() << 8u) | digit); }
    else { state[SLOT].store((state[SLOT].load() << 8u) | digit); }
    state[STEP].store(state[STEP].load() + 1u);
  }
}

// Whether the cut holds a node: it is not split, but its parent is.
bool kept(uint j, uint slot) {
  let first = placed[j].first;
  let i = slot - first;
  if (i == 0u || i >= 2u * placed[j].count || divided(slot)) { return false; }
  return i == 1u || divided(first + (i >> 1u));
}
bool divided(uint slot) {
  let size = sizes[slot].load();
  return size > state[SIZE].load() || (size == state[SIZE].load() && SLOTS - slot >= state[SLOT].load());
}

// The nodes that the cut holds before this one in its block.
groupshared Atomic<uint> members[8];
uint rank(uint lane, bool member) {
  let word = lane / 32u; let bit = 1u << (lane % 32u);
  if (member) { members[word].or(bit); }
  GroupMemoryBarrierWithGroupSync();
  var before = countbits(members[word].load() & (bit - 1u));
  for (uint i = 0u; i < word; i++) { before += countbits(members[i].load()); }
  return before;
}
[shader("compute")] [numthreads(256, 1, 1)]
void count(uint3 group : SV_GroupID, uint lane : SV_GroupIndex) {
  let member = kept(blocks[group.x], 256u * group.x + lane);
  let before = rank(lane, member);
  if (lane == 255u) { state[STARTS + group.x].store(before + uint(member)); }
}
[shader("compute")] [numthreads(256, 1, 1)]
void prefix(uint lane : SV_GroupIndex) {
  let begin = lane * params.blocks / 256u;
  let end = (lane + 1u) * params.blocks / 256u;
  uint total = 0u;
  for (uint i = begin; i < end; i++) { total += state[STARTS + i].load(); }
  var at = scan(lane, uint2(total, 0u)).x;
  for (uint i = begin; i < end; i++) {
    let n = state[STARTS + i].load();
    state[STARTS + i].store(at);
    at += n;
  }
}

// Write the cut in slot order, placed in the world as placeSplats places splats.
struct Source { float3 scale; float opacity; float4 rotation; };
struct Shape { float4 s0; float2 s1; uint placement; uint sh; };
[[vk::binding(1, 1)]] StructuredBuffer<Source> sources;
[[vk::binding(2, 1)]] RWStructuredBuffer<float4> centres;
[[vk::binding(3, 1)]] RWStructuredBuffer<Shape> shapes;
[shader("compute")] [numthreads(256, 1, 1)]
void emit(uint3 group : SV_GroupID, uint lane : SV_GroupIndex) {
  let j = blocks[group.x];
  let slot = 256u * group.x + lane;
  let member = kept(j, slot);
  let at = state[STARTS + group.x].load() + rank(lane, member);
  if (!member || at >= elements(centres)) { return; }
  let i = slot - placed[j].first;
  let source = sources[placed[j].node + i];
  let a = source.scale;
  // Smooth in the capture frame and keep the volume in the opacity (ADR-0116).
  let pitch = min(min(a.x, a.y), a.z);
  let s = sqrt(a * a + 0.2 * pitch * pitch);
  let ratio = a / s;
  let volume = select(pitch > 0.0, ratio.x * ratio.y * ratio.z, 1.0);
  let q = source.rotation;
  let rotation = float3x3(
    float3(1.0 - 2.0 * (q.y * q.y + q.z * q.z), 2.0 * (q.x * q.y + q.w * q.z), 2.0 * (q.x * q.z - q.w * q.y)) * s.x,
    float3(2.0 * (q.x * q.y - q.w * q.z), 1.0 - 2.0 * (q.x * q.x + q.z * q.z), 2.0 * (q.y * q.z + q.w * q.x)) * s.y,
    float3(2.0 * (q.x * q.z + q.w * q.y), 2.0 * (q.y * q.z - q.w * q.x), 1.0 - 2.0 * (q.x * q.x + q.y * q.y)) * s.z);
  let m = placed[j].model;
  let rows = transpose(mul(rotation, float3x3(m[0].xyz, m[1].xyz, m[2].xyz)));
  centres[at] = float4((mul(float4(nodes[placed[j].node + i].xyz, 1.0), m)).xyz, source.opacity * volume);
  shapes[at] = {
    float4(dot(rows[0], rows[0]), dot(rows[0], rows[1]), dot(rows[0], rows[2]), dot(rows[1], rows[1])),
    float2(dot(rows[1], rows[2]), dot(rows[2], rows[2])), j, placed[j].sh + i * placed[j].width };
}
