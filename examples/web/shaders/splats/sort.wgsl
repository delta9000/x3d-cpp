// Stable LSD radix sort. Each lane owns a contiguous tile of pairs. A
// digit-major exclusive scan gives every tile a disjoint output interval
// for each digit, independent of workgroup execution order.
struct Params { step : u32, tiles : u32, capacity : u32, depth : u32 };
@group(0) @binding(0) var<uniform> params : Params;
@group(0) @binding(1) var<uniform> eye : vec3f;
@group(0) @binding(2) var<storage, read> centres : array<vec4f>;
@group(0) @binding(3) var<storage, read_write> src : array<vec2u>;
@group(0) @binding(4) var<storage, read_write> dst : array<vec2u>;
@group(0) @binding(5) var<storage, read_write> offsets : array<u32>;
struct Stops { left : u32, right : u32 };
@group(0) @binding(6) var<storage, read_write> scratch : array<Stops>;

@compute @workgroup_size(256)
fn keys(@builtin(global_invocation_id) gid : vec3u) {
  let i = gid.x;
  if (i >= arrayLength(&src)) { return; }
  // Nonnegative binary32 distances are already monotone unsigned keys.
  // Preserve the separate rounded squares and additions of projectSplats.
  let d = centres[i].xyz - eye;
  let square = abs(d * d);
  let xy = abs(square.x + square.y);
  src[i] = vec2u(bitcast<u32>(xy + square.z), i);
}

const TILE = 128u;
fn digit(key : u32) -> u32 {
  return 15u - ((key >> (4u * params.step)) & 15u);
}

@compute @workgroup_size(64)
fn histogram(@builtin(global_invocation_id) gid : vec3u) {
  let tile = gid.x;
  if (tile >= params.tiles) { return; }
  let end = min((tile + 1u) * TILE, arrayLength(&src));
  var counts : array<u32, 16>;
  for (var i = tile * TILE; i < end; i++) { counts[digit(src[i].x)]++; }
  for (var d = 0u; d < 16u; d++) { offsets[d * params.tiles + tile] = counts[d]; }
}

// Inclusive scan of per-lane totals, also used by the tie partitions.
var<workgroup> sums : array<vec2u, 256>;
fn scan(lane : u32, value : vec2u) -> vec2u {
  var sum = value;
  for (var stride = 1u; stride < 256u; stride *= 2u) {
    sums[lane] = sum;
    workgroupBarrier();
    if (lane >= stride) { sum += sums[lane - stride]; }
    workgroupBarrier();
  }
  sums[lane] = sum;
  workgroupBarrier();
  return sum - value;
}

@compute @workgroup_size(256)
fn prefix(@builtin(local_invocation_index) lane : u32) {
  // Digit-major layout includes the bases of all preceding (larger) digits.
  let n = 16u * params.tiles;
  let begin = lane * n / 256u;
  let end = (lane + 1u) * n / 256u;
  var total = 0u;
  for (var i = begin; i < end; i++) { total += offsets[i]; }
  var pos = scan(lane, vec2u(total, 0u)).x;
  for (var i = begin; i < end; i++) {
    let count = offsets[i];
    offsets[i] = pos;
    pos += count;
  }
}

@compute @workgroup_size(64)
fn scatter(@builtin(global_invocation_id) gid : vec3u) {
  let tile = gid.x;
  if (tile >= params.tiles) { return; }
  var pos : array<u32, 16>;
  for (var d = 0u; d < 16u; d++) { pos[d] = offsets[d * params.tiles + tile]; }
  let end = min((tile + 1u) * TILE, arrayLength(&src));
  for (var i = tile * TILE; i < end; i++) {
    let pair = src[i];
    let d = digit(pair.x);
    dst[pos[d]] = pair;
    pos[d]++;
  }
}

// Equal keys have no index comparator in SplatProjection.hpp. Recover just
// their positions in libstdc++'s partition order. The radix result stays in
// src, and dst is reused for the permutation in original placement order.
const TIED = 0x80000000u;
const SMALL = 1024u;
struct Jobs { leaves : atomic<u32>, ranges : array<vec3u> };
@group(0) @binding(7) var<storage, read_write> jobs : Jobs;

// The next level's dispatch arguments are separate from the current
// indirect buffer. Only the x count is incremented, y and z stay at one.
@group(0) @binding(8) var<storage, read_write> nextLevel : array<atomic<u32>>;
fn enqueue(lo : u32, hi : u32, depth : u32) {
  var slot : u32;
  if (hi - lo <= SMALL || depth == params.depth) {
    slot = 2u * params.capacity + atomicAdd(&jobs.leaves, 1u);
  } else {
    slot = (depth % 2u) * params.capacity + atomicAdd(&nextLevel[3u * depth], 1u);
  }
  jobs.ranges[slot] = vec3u(lo, hi, depth);
}

@compute @workgroup_size(256)
fn ties(@builtin(global_invocation_id) gid : vec3u) {
  let i = gid.x;
  let n = arrayLength(&src);
  if (i >= n) { return; }
  let pair = src[i];
  let tied = (i > 0u && src[i-1u].x == pair.x) || (i+1u < n && src[i+1u].x == pair.x);
  dst[pair.y] = vec2u(pair.x, pair.y | select(0u, TIED, tied));
  if (i == 0u) { enqueue(0u, n, 0u); }
}

fn exchange(i : u32, j : u32) {
  let t = dst[i];
  dst[i] = dst[j];
  dst[j] = t;
}

fn movePivot(lo : u32, hi : u32) -> u32 {
  let a = lo+1u; let b = (lo+hi)/2u; let c = hi-1u;
  let x = dst[a].x; let y = dst[b].x; let z = dst[c].x;
  var p = b;
  if (x > y) {
    if (y <= z) { p = select(a, c, x > z); }
  } else if (x > z) { p = a; }
  else if (y > z) { p = c; }
  exchange(lo, p);
  return dst[lo].x;
}

// One workgroup per large range. List the positions at which each end's
// scan would stop. Pair them in opposite order up to the crossing. The cut
// is the first unmatched left stop or the last position swapped from the right.
var<workgroup> pivot : u32;
var<workgroup> cut : atomic<u32>;
var<workgroup> marked : atomic<u32>;
@compute @workgroup_size(256)
fn partitionRange(@builtin(workgroup_id) group : vec3u, @builtin(local_invocation_index) lane : u32) {
  let level = params.step;
  let bounds = jobs.ranges[(level % 2u) * params.capacity + group.x];
  let lo = bounds.x; let hi = bounds.y;
  if (lane == 0u) {
    pivot = movePivot(lo, hi);
    atomicStore(&cut, hi);
  }
  storageBarrier();
  workgroupBarrier();
  let width = (hi - lo - 1u + 255u) / 256u;
  let begin = lo + 1u + lane * width;
  let end = min(hi, begin + width);
  var counts = vec2u(0u);
  var flags = 0u;
  for (var i = begin; i < end; i++) {
    let pair = dst[i];
    counts += vec2u(u32(pair.x <= pivot), u32(pair.x >= pivot));
    flags |= pair.y;
  }
  if (lane == 0u) { flags |= dst[lo].y; }
  if ((flags & TIED) != 0u) { atomicOr(&marked, 1u); }
  let pos = scan(lane, counts);
  let total = sums[255];
  var left = lo + pos.x;
  var right = lo + total.y - pos.y;
  for (var i = begin; i < end; i++) {
    let key = dst[i].x;
    if (key <= pivot) { scratch[left].left = i; left++; }
    if (key >= pivot) { right--; scratch[right].right = i; }
  }
  storageBarrier();
  var first = hi;
  for (var j = lane; j < total.x; j += 256u) {
    let a = scratch[lo+j].left;
    var b = lo;
    if (j < total.y) { b = scratch[lo+j].right; }
    if (a < b) { exchange(a, b); }
    first = min(first, max(a, b));
  }
  atomicMin(&cut, first);
  workgroupBarrier();
  if (lane == 0u && atomicLoad(&marked) != 0u) {
    let mid = atomicLoad(&cut);
    enqueue(lo, mid, level+1u);
    enqueue(mid, hi, level+1u);
  }
}

// The depth guard of the reference introsort switches to a min-heap.
// Equal children select the right child, even when sifting an equal parent.
fn sift(lo : u32, top : u32, end : u32) {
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

@compute @workgroup_size(64)
fn finishTies(@builtin(global_invocation_id) gid : vec3u) {
  if (gid.x >= atomicLoad(&jobs.leaves)) { return; }
  var current = jobs.ranges[2u * params.capacity + gid.x];
  // Process the smaller half first, so 1024 / 2^6 reaches the 16-key leaf.
  var stack : array<vec3u, 6>;
  var size = 0u;
  loop {
    let lo = current.x; let hi = current.y; let depth = current.z;
    var i = lo;
    while (i < hi && (dst[i].y & TIED) == 0u) { i++; }
    if (i < hi) {
      if (hi - lo <= 16u) {
        // Stable insertion within a leaf: count predecessors of each tie.
        for (var a = i; a < hi; a++) {
          let pair = dst[a];
          if ((pair.y & TIED) == 0u) { continue; }
          var rank = lo;
          for (var b = lo; b < hi; b++) {
            let key = dst[b].x;
            rank += u32(key > pair.x || (key == pair.x && b < a));
          }
          src[rank].y = pair.y & ~TIED;
        }
      } else if (depth == params.depth) {
        let n = hi - lo;
        for (var p = n/2u; p > 0u; p--) { sift(lo, p-1u, n); }
        for (var p = n-1u; p > 0u; p--) { exchange(lo, lo+p); sift(lo, 0u, p); }
        for (var p = lo; p < hi; p++) { src[p].y = dst[p].y & ~TIED; }
      } else {
        let key = movePivot(lo, hi);
        var a = lo+1u; var b = hi-1u;
        loop {
          while (dst[a].x > key) { a++; }
          while (dst[b].x < key) { b--; }
          if (a >= b) { break; }
          exchange(a, b);
          a++; b--;
        }
        let l = vec3u(lo, a, depth+1u); let r = vec3u(a, hi, depth+1u);
        let smaller = a-lo < hi-a;
        stack[size] = select(l, r, smaller);
        size++;
        current = select(r, l, smaller);
        continue;
      }
    }
    if (size == 0u) { break; }
    size--;
    current = stack[size];
  }
}
