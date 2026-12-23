// List the projected splats of every screen tile in draw order. Each splat
// emits one (tile, splat) pair per tile its box touches. A stable radix sort by
// tile then keeps the draw order inside each tile.
struct Params { step : u32 };
@group(0) @binding(1) var<uniform> params : Params; // 0 for the splats, then 1 + the radix digit
@group(0) @binding(2) var<storage, read> splats : array<Splat>;
@group(0) @binding(3) var<storage, read_write> src : array<vec2u>;
@group(0) @binding(4) var<storage, read_write> dst : array<vec2u>;
@group(0) @binding(5) var<storage, read_write> offsets : array<u32>;
// totals holds the 64-bit pair count, low word first, of each tile size from 16 px up.
struct Grid { shift : u32, columns : u32, pairs : u32, totals : array<atomic<u32>, 24>, cells : array<vec2u> };
@group(0) @binding(6) var<storage, read_write> grid : Grid;

const BLOCK = 128u;
fn blocks(n : u32) -> u32 { return (n + BLOCK - 1u) / BLOCK; }

struct Box { lo : vec2u, hi : vec2u };
fn box(s : Splat) -> Box {
  let hi = vec2u(clamp(s.centre + s.radius, vec2f(0.0), F.viewport.xy - 1.0));
  return Box(min(hi, vec2u(max(vec2f(0.0), s.centre - s.radius))), hi);
}
fn area(b : Box, shift : u32) -> u32 {
  let size = (b.hi >> vec2u(shift)) - (b.lo >> vec2u(shift)) + 1u;
  return size.x * size.y;
}

@compute @workgroup_size(64)
fn measure(@builtin(global_invocation_id) gid : vec3u) {
  let n = arrayLength(&splats);
  if (gid.x >= blocks(n)) { return; }
  var sums : array<u32, 12>;
  for (var i = gid.x * BLOCK; i < min(n, (gid.x + 1u) * BLOCK); i++) {
    if (splats[i].radius == 0.0) { continue; }
    let b = box(splats[i]);
    for (var k = 0u; k < 12u; k++) { sums[k] += area(b, 4u + k); }
  }
  for (var k = 0u; k < 12u; k++) {
    let old = atomicAdd(&grid.totals[2u * k], sums[k]);
    if (old > ~sums[k]) { atomicAdd(&grid.totals[2u * k + 1u], 1u); }
  }
}

// Take the smallest tiles whose pairs fit. The largest covers the viewport,
// so it has at most one pair per splat and src always holds as many.
@compute @workgroup_size(1)
fn choose() {
  var k = 0u;
  while (k < 11u && (atomicLoad(&grid.totals[2u * k + 1u]) != 0u ||
         atomicLoad(&grid.totals[2u * k]) > arrayLength(&src))) { k++; }
  grid.shift = 4u + k;
  grid.columns = ((u32(F.viewport.x) - 1u) >> grid.shift) + 1u;
  grid.pairs = atomicLoad(&grid.totals[2u * k]);
}

@compute @workgroup_size(64)
fn count(@builtin(global_invocation_id) gid : vec3u) {
  let n = arrayLength(&splats);
  if (gid.x >= blocks(n)) { return; }
  var sum = 0u;
  for (var i = gid.x * BLOCK; i < min(n, (gid.x + 1u) * BLOCK); i++) {
    if (splats[i].radius > 0.0) { sum += area(box(splats[i]), grid.shift); }
  }
  offsets[gid.x] = sum;
}

@compute @workgroup_size(256)
fn prefix(@builtin(local_invocation_index) lane : u32) {
  var n = blocks(arrayLength(&splats));
  if (params.step > 0u) { n = 16u * blocks(grid.pairs); }
  let share = n / 256u; let rest = n % 256u;
  let begin = lane * share + min(lane, rest);
  let end = begin + share + u32(lane < rest);
  var total = 0u;
  for (var i = begin; i < end; i++) { total += offsets[i]; }
  var pos = scan(lane, vec2u(total, 0u)).x;
  for (var i = begin; i < end; i++) {
    let size = offsets[i];
    offsets[i] = pos;
    pos += size;
  }
}

@compute @workgroup_size(64)
fn emit(@builtin(global_invocation_id) gid : vec3u) {
  let n = arrayLength(&splats);
  if (gid.x >= blocks(n)) { return; }
  var pos = offsets[gid.x];
  for (var i = gid.x * BLOCK; i < min(n, (gid.x + 1u) * BLOCK); i++) {
    if (splats[i].radius == 0.0) { continue; }
    let b = box(splats[i]);
    let lo = b.lo >> vec2u(grid.shift); let hi = b.hi >> vec2u(grid.shift);
    for (var y = lo.y; y <= hi.y; y++) {
      for (var x = lo.x; x <= hi.x; x++) {
        src[pos] = vec2u(y * grid.columns + x, i);
        pos++;
      }
    }
  }
}

// The digit-major layout of sort.wgsl, ascending and over the emitted pairs.
fn digit(tile : u32) -> u32 { return (tile >> (4u * (params.step - 1u))) & 15u; }

@compute @workgroup_size(64)
fn histogram(@builtin(global_invocation_id) gid : vec3u) {
  let stride = blocks(grid.pairs);
  if (gid.x >= stride) { return; }
  var counts : array<u32, 16>;
  for (var i = gid.x * BLOCK; i < min(grid.pairs, (gid.x + 1u) * BLOCK); i++) { counts[digit(src[i].x)]++; }
  for (var d = 0u; d < 16u; d++) { offsets[d * stride + gid.x] = counts[d]; }
}

@compute @workgroup_size(64)
fn scatter(@builtin(global_invocation_id) gid : vec3u) {
  let stride = blocks(grid.pairs);
  if (gid.x >= stride) { return; }
  var pos : array<u32, 16>;
  for (var d = 0u; d < 16u; d++) { pos[d] = offsets[d * stride + gid.x]; }
  for (var i = gid.x * BLOCK; i < min(grid.pairs, (gid.x + 1u) * BLOCK); i++) {
    let pair = src[i];
    let d = digit(pair.x);
    dst[pos[d]] = pair;
    pos[d]++;
  }
}

@compute @workgroup_size(64)
fn ranges(@builtin(global_invocation_id) gid : vec3u) {
  let n = grid.pairs;
  for (var i = gid.x * BLOCK; i < min(n, (gid.x + 1u) * BLOCK); i++) {
    let tile = src[i].x;
    if (i == 0u || src[i - 1u].x != tile) { grid.cells[tile].x = i; }
    if (i + 1u == n || src[i + 1u].x != tile) { grid.cells[tile].y = i + 1u; }
  }
}
