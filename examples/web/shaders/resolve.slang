import shared.color;
import shared.fullscreen;
[[vk::binding(0, 0)]] Texture2DMS<float4> samples;
[shader("vertex")]
float4 vs(uint i : SV_VertexID) : SV_Position { return fullscreen(i); }
[shader("fragment")]
float4 fs(float4 p : SV_Position) : SV_Target {
  var sum = float4(0.0);
  for (int i = 0; i < 4; i++) {
#ifdef FLOAT_TARGET
    sum += floor(saturate(samples.Load(int2(p.xy), i)) * 255.0 + 0.5);
#else
    sum += round(samples.Load(int2(p.xy), i) * 255.0);
#endif
  }
  return floor((sum + 2.0) * 0.25) / 255.0;
}
#ifdef FLOAT_TARGET
// A float target keeps the source precision through blending. Round each sample
// before a second blend or the final byte resolve.
[shader("fragment")]
float4 quantize(float4 p : SV_Position, uint i : SV_SampleIndex) : SV_Target {
  return storedBytes(samples.Load(int2(p.xy), int(i)));
}
#endif
