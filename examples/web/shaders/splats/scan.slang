module scan;
// Inclusive scan of per-lane totals, shared by the distance sort and the tile lists.
public groupshared uint2 sums[256];
public uint2 scan(uint lane, uint2 value) {
  var sum = value;
  for (uint stride = 1u; stride < 256u; stride *= 2u) {
    sums[lane] = sum;
    GroupMemoryBarrierWithGroupSync();
    if (lane >= stride) { sum += sums[lane - stride]; }
    GroupMemoryBarrierWithGroupSync();
  }
  sums[lane] = sum;
  GroupMemoryBarrierWithGroupSync();
  return sum - value;
}
