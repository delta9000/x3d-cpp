// The splat LOD cut of one view (ADR-0121), as selectSplats in SplatLod.cpp
// takes it. Every parent gets a diameter no larger than its parent's, so the
// nodes to split are the first ones by diameter and then by slot.
//
// A placement's node i has slot first + i. Its slots start on a block of 256,
// one workgroup per block. Node 1 is a root, node i has children 2i and 2i + 1,
// and nodes count to 2 count - 1 are the authored splats.
const DIGITS = 7u; // of 8 bits: four of the diameter, three of the slot
const SLOTS = 0xffffffu;
struct Params { splits : u32, pixels : u32, blocks : u32 };
struct Placed {
  model : mat4x4f,
  depth : vec4f, sides : array<vec4f, 5>, // splatLodRows
  first : u32,
  node : u32, sh : u32, // of node 0 in the attribute arrays
  count : u32,
  width : u32           // floats of SH per node
};
struct State {
  step : u32, left : u32,
  // The last node to split. The slot counts down from SLOTS.
  size : u32, slot : u32,
  bins : array<atomic<u32>, 256>,
  starts : array<u32>
};
@group(0) @binding(0) var<uniform> params : Params;
@group(0) @binding(1) var<storage, read> placed : array<Placed>;
@group(0) @binding(2) var<storage, read> blocks : array<u32>; // the placement of each
@group(0) @binding(3) var<storage, read_write> sizes : array<atomic<u32>>; // binary32 bits
@group(0) @binding(4) var<storage, read_write> state : State;
@group(1) @binding(0) var<storage, read> nodes : array<vec4f>; // centre, extent

@group(1) @binding(1) var<storage, read> reaches : array<f32>;
@compute @workgroup_size(256)
fn measure(@builtin(workgroup_id) group : vec3u, @builtin(local_invocation_index) lane : u32) {
  let j = blocks[group.x];
  let slot = 256u * group.x + lane;
  let i = slot - placed[j].first;
  var size = 0u;
  if (i > 0u && i < placed[j].count) {
    let node = nodes[placed[j].node + i];
    let depth = along(placed[j].depth, node.xyz);
    size = 0x7f800000u;
    if (depth > 0.0) { size = bitcast<u32>(node.w / depth); }
    let reach = reaches[placed[j].node + i];
    for (var k = 0u; k < 5u; k++) {
      if (along(placed[j].sides[k], node.xyz) < -reach) { size = 0u; }
    }
  }
  atomicStore(&sizes[slot], size);
}
fn along(row : vec4f, p : vec3f) -> f32 { return row.x * p.x + row.y * p.y + row.z * p.z + row.w; }

// Bound each diameter by those of all ancestors. An ancestor may already be
// bounded, which leaves the minimum as it is.
@compute @workgroup_size(256)
fn settle(@builtin(workgroup_id) group : vec3u, @builtin(local_invocation_index) lane : u32) {
  let first = placed[blocks[group.x]].first;
  let slot = 256u * group.x + lane;
  var size = atomicLoad(&sizes[slot]);
  for (var i = (slot - first) >> 1u; i > 0u && size > params.pixels; i >>= 1u) {
    size = min(size, atomicLoad(&sizes[first + i]));
  }
  atomicStore(&sizes[slot], size);
}

// Find the last node to split a digit at a time, from the highest.
@compute @workgroup_size(256)
fn tally(@builtin(global_invocation_id) gid : vec3u) {
  let size = atomicLoad(&sizes[gid.x]);
  let step = state.step;
  if (size <= params.pixels || step >= DIGITS) { return; }
  var key = size; var found = state.size; var place = 3u - step;
  if (step >= 4u) {
    if (size != state.size) { return; }
    key = (SLOTS - gid.x) << 8u; found = state.slot; place = 7u - step;
  }
  // Two shifts, since one by 32 bits is undefined.
  if (((key >> (8u * place)) >> 8u) != found) { return; }
  atomicAdd(&state.bins[(key >> (8u * place)) & 255u], 1u);
}
@compute @workgroup_size(1)
fn refine() {
  if (state.step >= DIGITS) { return; }
  if (state.step == 0u) { state.left = params.splits; }
  var digit = 256u;
  for (var i = 256u; i > 0u; i--) {
    let count = atomicExchange(&state.bins[i - 1u], 0u);
    if (digit < 256u) { continue; }
    if (state.left <= count) { digit = i - 1u; } else { state.left -= count; }
  }
  if (params.splits == 0u) {
    state.size = 0xffffffffu; // split nothing
    state.step = DIGITS;
  } else if (digit == 256u) {
    state.size = params.pixels + 1u; // split everything above the threshold
    state.step = DIGITS;
  } else {
    if (state.step < 4u) { state.size = (state.size << 8u) | digit; }
    else { state.slot = (state.slot << 8u) | digit; }
    state.step++;
  }
}

// Whether the cut holds a node: it is not split, but its parent is.
fn kept(j : u32, slot : u32) -> bool {
  let first = placed[j].first;
  let i = slot - first;
  if (i == 0u || i >= 2u * placed[j].count || divided(slot)) { return false; }
  return i == 1u || divided(first + (i >> 1u));
}
fn divided(slot : u32) -> bool {
  let size = atomicLoad(&sizes[slot]);
  return size > state.size || (size == state.size && SLOTS - slot >= state.slot);
}

// The nodes that the cut holds before this one in its block.
var<workgroup> members : array<atomic<u32>, 8>;
fn rank(lane : u32, member : bool) -> u32 {
  let word = lane / 32u; let bit = 1u << (lane % 32u);
  if (member) { atomicOr(&members[word], bit); }
  workgroupBarrier();
  var before = countOneBits(atomicLoad(&members[word]) & (bit - 1u));
  for (var i = 0u; i < word; i++) { before += countOneBits(atomicLoad(&members[i])); }
  return before;
}
@compute @workgroup_size(256)
fn count(@builtin(workgroup_id) group : vec3u, @builtin(local_invocation_index) lane : u32) {
  let member = kept(blocks[group.x], 256u * group.x + lane);
  let before = rank(lane, member);
  if (lane == 255u) { state.starts[group.x] = before + u32(member); }
}
@compute @workgroup_size(256)
fn prefix(@builtin(local_invocation_index) lane : u32) {
  let begin = lane * params.blocks / 256u;
  let end = (lane + 1u) * params.blocks / 256u;
  var total = 0u;
  for (var i = begin; i < end; i++) { total += state.starts[i]; }
  var at = scan(lane, vec2u(total, 0u)).x;
  for (var i = begin; i < end; i++) {
    let n = state.starts[i];
    state.starts[i] = at;
    at += n;
  }
}

// Write the cut in slot order, placed in the world as placeSplats places splats.
struct Source { scale : vec3f, opacity : f32, rotation : vec4f };
struct Shape { s0 : vec4f, s1 : vec2f, placement : u32, sh : u32 };
@group(1) @binding(1) var<storage, read> sources : array<Source>;
@group(1) @binding(2) var<storage, read_write> centres : array<vec4f>;
@group(1) @binding(3) var<storage, read_write> shapes : array<Shape>;
@compute @workgroup_size(256)
fn emit(@builtin(workgroup_id) group : vec3u, @builtin(local_invocation_index) lane : u32) {
  let j = blocks[group.x];
  let slot = 256u * group.x + lane;
  let member = kept(j, slot);
  let out = state.starts[group.x] + rank(lane, member);
  if (!member || out >= arrayLength(&centres)) { return; }
  let i = slot - placed[j].first;
  let source = sources[placed[j].node + i];
  let a = source.scale;
  // Smooth in the capture frame and keep the volume in the opacity (ADR-0116).
  let pitch = min(min(a.x, a.y), a.z);
  let s = sqrt(a * a + 0.2 * pitch * pitch);
  let ratio = a / s;
  let volume = select(1.0, ratio.x * ratio.y * ratio.z, pitch > 0.0);
  let q = source.rotation;
  let rotation = mat3x3f(
    vec3f(1.0 - 2.0 * (q.y * q.y + q.z * q.z), 2.0 * (q.x * q.y + q.w * q.z), 2.0 * (q.x * q.z - q.w * q.y)) * s.x,
    vec3f(2.0 * (q.x * q.y - q.w * q.z), 1.0 - 2.0 * (q.x * q.x + q.z * q.z), 2.0 * (q.y * q.z + q.w * q.x)) * s.y,
    vec3f(2.0 * (q.x * q.z + q.w * q.y), 2.0 * (q.y * q.z - q.w * q.x), 1.0 - 2.0 * (q.x * q.x + q.y * q.y)) * s.z);
  let m = placed[j].model;
  let rows = transpose(mat3x3f(m[0].xyz, m[1].xyz, m[2].xyz) * rotation);
  centres[out] = vec4f((m * vec4f(nodes[placed[j].node + i].xyz, 1.0)).xyz, source.opacity * volume);
  shapes[out] = Shape(
    vec4f(dot(rows[0], rows[0]), dot(rows[0], rows[1]), dot(rows[0], rows[2]), dot(rows[1], rows[1])),
    vec2f(dot(rows[1], rows[2]), dot(rows[2], rows[2])), j, placed[j].sh + i * placed[j].width);
}
