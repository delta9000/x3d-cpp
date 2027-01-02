// Splats without compute: one quad each, back to front. vsSplat and fsSplat
// blend them into a layer of their own, which holds the light they add in rgb and
// the share of the scene that still shows in alpha. fsLayer puts it over the scene.
import shared.fullscreen;
import splats.frame;
import splats.blend;
import splats.projection;
struct Quad {
  float4 clip : SV_Position;
  [[vk::location(0)]] nointerpolation float2 centre;
  [[vk::location(1)]] nointerpolation float radius;
  [[vk::location(2)]] nointerpolation float3 conic;
  [[vk::location(3)]] nointerpolation float4 color;
};
[shader("vertex")]
Quad vsSplat(uint corner : SV_VertexID, uint place : SV_InstanceID) {
  let v = projected(place);
  Quad q = {};
  q.centre = v.centre; q.radius = v.radius; q.conic = v.conic; q.color = v.color;
  // Half a pixel more than the radius, so that the corners cover each pixel centre on it.
  let side = select(v.radius > 0.0, v.radius + 0.5, 0.0);
  let at = v.centre + side * (2.0 * float2(float(corner & 1u), float(corner >> 1u)) - 1.0);
  q.clip = float4(at / F.viewport.xy * 2.0 - 1.0, v.depth, 1.0);
  return q;
}
[shader("fragment")]
float4 fsSplat(Quad q) : SV_Target {
  let xy = floor(q.clip.xy) + 0.5 - F.viewport.zw;
  let d = float2(xy.x, F.viewport.y - xy.y) - q.centre;
  if (any(abs(d) > float2(q.radius))) { discard; }
  let a = opacity({ q.centre, 0.0, q.radius, q.conic, q.color }, d);
  if (a <= 0.0) { discard; }
  return float4(q.color.rgb * a, a);
}
[[vk::binding(6, 0)]] Texture2D<float4> scene;
[[vk::binding(7, 0)]] Texture2D<float4> layer;
[shader("vertex")]
float4 vs(uint i : SV_VertexID) : SV_Position { return fullscreen(i); }
[shader("fragment")]
float4 fsLayer(float4 pos : SV_Position) : SV_Target {
  let at = int3(int2(pos.xy), 0);
  let bg = scene.Load(at); let splats = layer.Load(at);
  if (splats.a >= 1.0) { return bg; }
  return displayed(float4(splats.rgb + decoded(bg.rgb) * splats.a, 1.0 - splats.a + bg.a * splats.a));
}
