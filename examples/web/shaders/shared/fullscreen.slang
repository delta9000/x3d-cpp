module fullscreen;
// Clip position of vertex i of the one triangle that covers the viewport.
public float4 fullscreen(uint i) {
  return float4(float2(float((i << 1u) & 2u), float(i & 2u)) * 2.0 - 1.0, 0.0, 1.0);
}
