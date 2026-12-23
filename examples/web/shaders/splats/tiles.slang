// List the projected splats of every screen tile in draw order. Each splat
// emits one (tile, splat) pair per tile its box touches. A stable radix sort by
// tile then keeps the draw order inside each tile.
import shared.buffers;
import splats.frame;
import splats.scan;
struct Params { uint step; };
[[vk::binding(1, 0)]] ConstantBuffer<Params> params; // 0 for the splats, then 1 + the radix digit
[[vk::binding(2, 0)]] StructuredBuffer<Splat> splats;
[[vk::binding(3, 0)]] RWStructuredBuffer<uint2> src;
[[vk::binding(4, 0)]] RWStructuredBuffer<uint2> dst;
[[vk::binding(5, 0)]] RWStructuredBuffer<uint> offsets;
// Words, as GRID_SHIFT and its neighbours name them.
[[vk::binding(6, 0)]] RWStructuredBuffer<Atomic<uint>> grid;

static const uint BLOCK = 128u;
uint blocks(uint n) { return (n + BLOCK - 1u) / BLOCK; }

struct Box { uint2 lo; uint2 hi; };
Box box(Splat s) {
  let hi = uint2(clamp(s.centre + s.radius, float2(0.0), F.viewport.xy - 1.0));
  return { min(hi, uint2(max(float2(0.0), s.centre - s.radius))), hi };
}
uint area(Box b, uint shift) {
  let size = (b.hi >> shift) - (b.lo >> shift) + 1u;
  return size.x * size.y;
}

[shader("compute")] [numthreads(64, 1, 1)]
void measure(uint3 gid : SV_DispatchThreadID) {
  let n = elements(splats);
  if (gid.x >= blocks(n)) { return; }
  uint sums[12] = {};
  for (uint i = gid.x * BLOCK; i < min(n, (gid.x + 1u) * BLOCK); i++) {
    if (splats[i].radius == 0.0) { continue; }
    let b = box(splats[i]);
    for (uint k = 0u; k < 12u; k++) { sums[k] += area(b, 4u + k); }
  }
  for (uint k = 0u; k < 12u; k++) {
    let old = grid[GRID_TOTALS + 2u * k].add(sums[k]);
    if (old > ~sums[k]) { grid[GRID_TOTALS + 2u * k + 1u].add(1u); }
  }
}

// Take the smallest tiles whose pairs fit. The largest covers the viewport,
// so it has at most one pair per splat and src always holds as many.
[shader("compute")] [numthreads(1, 1, 1)]
void choose() {
  uint k = 0u;
  while (k < 11u && (grid[GRID_TOTALS + 2u * k + 1u].load() != 0u ||
         grid[GRID_TOTALS + 2u * k].load() > elements(src))) { k++; }
  let shift = 4u + k;
  grid[GRID_SHIFT].store(shift);
  grid[GRID_COLUMNS].store(((uint(F.viewport.x) - 1u) >> shift) + 1u);
  grid[GRID_PAIRS].store(grid[GRID_TOTALS + 2u * k].load());
}

[shader("compute")] [numthreads(64, 1, 1)]
void count(uint3 gid : SV_DispatchThreadID) {
  let n = elements(splats);
  if (gid.x >= blocks(n)) { return; }
  uint sum = 0u;
  for (uint i = gid.x * BLOCK; i < min(n, (gid.x + 1u) * BLOCK); i++) {
    if (splats[i].radius > 0.0) { sum += area(box(splats[i]), grid[GRID_SHIFT].load()); }
  }
  offsets[gid.x] = sum;
}

[shader("compute")] [numthreads(256, 1, 1)]
void prefix(uint lane : SV_GroupIndex) {
  var n = blocks(elements(splats));
  if (params.step > 0u) { n = 16u * blocks(grid[GRID_PAIRS].load()); }
  let share = n / 256u; let rest = n % 256u;
  let begin = lane * share + min(lane, rest);
  let end = begin + share + uint(lane < rest);
  uint total = 0u;
  for (uint i = begin; i < end; i++) { total += offsets[i]; }
  var pos = scan(lane, uint2(total, 0u)).x;
  for (uint i = begin; i < end; i++) {
    let size = offsets[i];
    offsets[i] = pos;
    pos += size;
  }
}

[shader("compute")] [numthreads(64, 1, 1)]
void emit(uint3 gid : SV_DispatchThreadID) {
  let n = elements(splats);
  if (gid.x >= blocks(n)) { return; }
  var pos = offsets[gid.x];
  for (uint i = gid.x * BLOCK; i < min(n, (gid.x + 1u) * BLOCK); i++) {
    if (splats[i].radius == 0.0) { continue; }
    let b = box(splats[i]);
    let lo = b.lo >> grid[GRID_SHIFT].load(); let hi = b.hi >> grid[GRID_SHIFT].load();
    for (uint y = lo.y; y <= hi.y; y++) {
      for (uint x = lo.x; x <= hi.x; x++) {
        src[pos] = uint2(y * grid[GRID_COLUMNS].load() + x, i);
        pos++;
      }
    }
  }
}

// The digit-major layout of sort.slang, ascending and over the emitted pairs.
uint digit(uint tile) { return (tile >> (4u * (params.step - 1u))) & 15u; }

[shader("compute")] [numthreads(64, 1, 1)]
void histogram(uint3 gid : SV_DispatchThreadID) {
  let stride = blocks(grid[GRID_PAIRS].load());
  if (gid.x >= stride) { return; }
  uint counts[16] = {};
  for (uint i = gid.x * BLOCK; i < min(grid[GRID_PAIRS].load(), (gid.x + 1u) * BLOCK); i++) { counts[digit(src[i].x)]++; }
  for (uint d = 0u; d < 16u; d++) { offsets[d * stride + gid.x] = counts[d]; }
}

[shader("compute")] [numthreads(64, 1, 1)]
void scatter(uint3 gid : SV_DispatchThreadID) {
  let stride = blocks(grid[GRID_PAIRS].load());
  if (gid.x >= stride) { return; }
  uint pos[16] = {};
  for (uint d = 0u; d < 16u; d++) { pos[d] = offsets[d * stride + gid.x]; }
  for (uint i = gid.x * BLOCK; i < min(grid[GRID_PAIRS].load(), (gid.x + 1u) * BLOCK); i++) {
    let pair = src[i];
    let d = digit(pair.x);
    dst[pos[d]] = pair;
    pos[d]++;
  }
}

[shader("compute")] [numthreads(64, 1, 1)]
void ranges(uint3 gid : SV_DispatchThreadID) {
  let n = grid[GRID_PAIRS].load();
  for (uint i = gid.x * BLOCK; i < min(n, (gid.x + 1u) * BLOCK); i++) {
    let tile = src[i].x;
    if (i == 0u || src[i - 1u].x != tile) { grid[GRID_CELLS + 2u * tile].store(i); }
    if (i + 1u == n || src[i + 1u].x != tile) { grid[GRID_CELLS + 2u * tile + 1u].store(i + 1u); }
  }
}
