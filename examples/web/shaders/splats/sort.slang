// Stable LSD radix sort. Each lane owns a contiguous tile of pairs. A
// digit-major exclusive scan gives every tile a disjoint output interval
// for each digit, independent of workgroup execution order.
import shared.buffers;
import splats.scan;
struct Params { uint step; uint tiles; uint capacity; uint depth; };
[[vk::binding(0, 0)]] ConstantBuffer<Params> params;
[[vk::binding(1, 0)]] ConstantBuffer<float4> eye;
[[vk::binding(2, 0)]] StructuredBuffer<float4> centres;
[[vk::binding(3, 0)]] RWStructuredBuffer<uint2> src;
[[vk::binding(4, 0)]] RWStructuredBuffer<uint2> dst;
[[vk::binding(5, 0)]] RWStructuredBuffer<uint> offsets;
struct Stops { uint left; uint right; };
[[vk::binding(6, 0)]] RWStructuredBuffer<Stops> scratch;

[shader("compute")] [numthreads(256, 1, 1)]
void keys(uint3 gid : SV_DispatchThreadID) {
  let i = gid.x;
  if (i >= elements(src)) { return; }
  // Nonnegative binary32 distances are already monotone unsigned keys.
  // Preserve the separate rounded squares and additions of projectSplats.
  let d = centres[i].xyz - eye.xyz;
  let square = abs(d * d);
  let xy = abs(square.x + square.y);
  src[i] = uint2(asuint(xy + square.z), i);
}

static const uint TILE = 128u;
uint digit(uint key) {
  return 15u - ((key >> (4u * params.step)) & 15u);
}

[shader("compute")] [numthreads(64, 1, 1)]
void histogram(uint3 gid : SV_DispatchThreadID) {
  let tile = gid.x;
  if (tile >= params.tiles) { return; }
  let end = min((tile + 1u) * TILE, elements(src));
  uint counts[16] = {};
  for (uint i = tile * TILE; i < end; i++) { counts[digit(src[i].x)]++; }
  for (uint d = 0u; d < 16u; d++) { offsets[d * params.tiles + tile] = counts[d]; }
}

[shader("compute")] [numthreads(256, 1, 1)]
void prefix(uint lane : SV_GroupIndex) {
  // Digit-major layout includes the bases of all preceding (larger) digits.
  let n = 16u * params.tiles;
  let begin = lane * n / 256u;
  let end = (lane + 1u) * n / 256u;
  uint total = 0u;
  for (uint i = begin; i < end; i++) { total += offsets[i]; }
  var pos = scan(lane, uint2(total, 0u)).x;
  for (uint i = begin; i < end; i++) {
    let count = offsets[i];
    offsets[i] = pos;
    pos += count;
  }
}

[shader("compute")] [numthreads(64, 1, 1)]
void scatter(uint3 gid : SV_DispatchThreadID) {
  let tile = gid.x;
  if (tile >= params.tiles) { return; }
  uint pos[16] = {};
  for (uint d = 0u; d < 16u; d++) { pos[d] = offsets[d * params.tiles + tile]; }
  let end = min((tile + 1u) * TILE, elements(src));
  for (uint i = tile * TILE; i < end; i++) {
    let pair = src[i];
    let d = digit(pair.x);
    dst[pos[d]] = pair;
    pos[d]++;
  }
}

// Equal keys have no index comparator in SplatProjection.hpp. Recover just
// their positions in libstdc++'s partition order. The radix result stays in
// src, and dst is reused for the permutation in original placement order.
static const uint TIED = 0x80000000u;
static const uint SMALL = 1024u;
// Words: the number of leaves, then from word 4 the (lo, hi, depth, 0) of each range.
[[vk::binding(7, 0)]] RWStructuredBuffer<Atomic<uint>> jobs;
uint3 range(uint slot) {
  let at = 4u + 4u * slot;
  return uint3(jobs[at].load(), jobs[at + 1u].load(), jobs[at + 2u].load());
}

// The next level's dispatch arguments are separate from the current
// indirect buffer. Only the x count is incremented, y and z stay at one.
[[vk::binding(8, 0)]] RWStructuredBuffer<Atomic<uint>> nextLevel;
void enqueue(uint lo, uint hi, uint depth) {
  uint slot;
  if (hi - lo <= SMALL || depth == params.depth) {
    slot = 2u * params.capacity + jobs[0].add(1u);
  } else {
    slot = (depth % 2u) * params.capacity + nextLevel[3u * depth].add(1u);
  }
  let at = 4u + 4u * slot;
  jobs[at].store(lo); jobs[at + 1u].store(hi); jobs[at + 2u].store(depth);
}

[shader("compute")] [numthreads(256, 1, 1)]
void ties(uint3 gid : SV_DispatchThreadID) {
  let i = gid.x;
  let n = elements(src);
  if (i >= n) { return; }
  let pair = src[i];
  let tied = (i > 0u && src[i-1u].x == pair.x) || (i+1u < n && src[i+1u].x == pair.x);
  dst[pair.y] = uint2(pair.x, pair.y | select(tied, TIED, 0u));
  if (i == 0u) { enqueue(0u, n, 0u); }
}

void exchange(uint i, uint j) {
  let t = dst[i];
  dst[i] = dst[j];
  dst[j] = t;
}

uint movePivot(uint lo, uint hi) {
  let a = lo+1u; let b = (lo+hi)/2u; let c = hi-1u;
  let x = dst[a].x; let y = dst[b].x; let z = dst[c].x;
  var p = b;
  if (x > y) {
    if (y <= z) { p = select(x > z, c, a); }
  } else if (x > z) { p = a; }
  else if (y > z) { p = c; }
  exchange(lo, p);
  return dst[lo].x;
}

// One workgroup per large range. List the positions at which each end's
// scan would stop. Pair them in opposite order up to the crossing. The cut
// is the first unmatched left stop or the last position swapped from the right.
groupshared uint pivot;
groupshared Atomic<uint> cut;
groupshared Atomic<uint> marked;
[shader("compute")] [numthreads(256, 1, 1)]
void partitionRange(uint3 group : SV_GroupID, uint lane : SV_GroupIndex) {
  let level = params.step;
  let bounds = range((level % 2u) * params.capacity + group.x);
  let lo = bounds.x; let hi = bounds.y;
  if (lane == 0u) {
    pivot = movePivot(lo, hi);
    cut.store(hi);
  }
  AllMemoryBarrierWithGroupSync();
  let width = (hi - lo - 1u + 255u) / 256u;
  let begin = lo + 1u + lane * width;
  let end = min(hi, begin + width);
  var counts = uint2(0u);
  uint flags = 0u;
  for (uint i = begin; i < end; i++) {
    let pair = dst[i];
    counts += uint2(uint(pair.x <= pivot), uint(pair.x >= pivot));
    flags |= pair.y;
  }
  if (lane == 0u) { flags |= dst[lo].y; }
  if ((flags & TIED) != 0u) { marked.or(1u); }
  let pos = scan(lane, counts);
  let total = sums[255];
  var left = lo + pos.x;
  var right = lo + total.y - pos.y;
  for (uint i = begin; i < end; i++) {
    let key = dst[i].x;
    if (key <= pivot) { scratch[left].left = i; left++; }
    if (key >= pivot) { right--; scratch[right].right = i; }
  }
  AllMemoryBarrierWithGroupSync();
  var first = hi;
  for (uint j = lane; j < total.x; j += 256u) {
    let a = scratch[lo+j].left;
    var b = lo;
    if (j < total.y) { b = scratch[lo+j].right; }
    if (a < b) { exchange(a, b); }
    first = min(first, max(a, b));
  }
  cut.min(first);
  GroupMemoryBarrierWithGroupSync();
  if (lane == 0u && marked.load() != 0u) {
    let mid = cut.load();
    enqueue(lo, mid, level+1u);
    enqueue(mid, hi, level+1u);
  }
}

// The depth guard of the reference introsort switches to a min-heap.
// Equal children select the right child, even when sifting an equal parent.
void sift(uint lo, uint top, uint end) {
  var i = top;
  while (2u*i + 1u < end) {
    var c = 2u*i + 1u;
    if (c+1u < end && dst[lo+c+1u].x <= dst[lo+c].x) { c++; }
    exchange(lo+i, lo+c);
    i = c;
  }
  while (i > top) {
    let p = (i-1u)/2u;
    if (dst[lo+p].x <= dst[lo+i].x) { break; }
    exchange(lo+p, lo+i);
    i = p;
  }
}

[shader("compute")] [numthreads(64, 1, 1)]
void finishTies(uint3 gid : SV_DispatchThreadID) {
  if (gid.x >= jobs[0].load()) { return; }
  var current = range(2u * params.capacity + gid.x);
  // Process the smaller half first, so 1024 / 2^6 reaches the 16-key leaf.
  uint3 stack[6] = {};
  uint size = 0u;
  for (;;) {
    let lo = current.x; let hi = current.y; let depth = current.z;
    var i = lo;
    while (i < hi && (dst[i].y & TIED) == 0u) { i++; }
    if (i < hi) {
      if (hi - lo <= 16u) {
        // Stable insertion within a leaf: count predecessors of each tie.
        for (uint a = i; a < hi; a++) {
          let pair = dst[a];
          if ((pair.y & TIED) == 0u) { continue; }
          var rank = lo;
          for (uint b = lo; b < hi; b++) {
            let key = dst[b].x;
            rank += uint(key > pair.x || (key == pair.x && b < a));
          }
          src[rank].y = pair.y & ~TIED;
        }
      } else if (depth == params.depth) {
        let n = hi - lo;
        for (uint p = n/2u; p > 0u; p--) { sift(lo, p-1u, n); }
        for (uint p = n-1u; p > 0u; p--) { exchange(lo, lo+p); sift(lo, 0u, p); }
        for (uint p = lo; p < hi; p++) { src[p].y = dst[p].y & ~TIED; }
      } else {
        let key = movePivot(lo, hi);
        var a = lo+1u; var b = hi-1u;
        for (;;) {
          while (dst[a].x > key) { a++; }
          while (dst[b].x < key) { b--; }
          if (a >= b) { break; }
          exchange(a, b);
          a++; b--;
        }
        let l = uint3(lo, a, depth+1u); let r = uint3(a, hi, depth+1u);
        let smaller = a-lo < hi-a;
        stack[size] = select(smaller, r, l);
        size++;
        current = select(smaller, l, r);
        continue;
      }
    }
    if (size == 0u) { break; }
    size--;
    current = stack[size];
  }
}
