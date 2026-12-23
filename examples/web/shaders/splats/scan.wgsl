// Inclusive scan of per-lane totals, shared by the distance sort and the tile lists.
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
