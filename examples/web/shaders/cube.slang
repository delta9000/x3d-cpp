// Six layers in CubeFace order, bottom row first, to the faces of a cube texture
// (+X, -X, +Y, -Y, +Z, -Z, top row first), for an author shader's samplerCube.
import shared.cube;
import shared.fullscreen;
[[vk::binding(0, 0)]] Texture2DArray<float4> layers;
[[vk::binding(1, 0)]] ConstantBuffer<Sizes> sizes;
struct Sizes { float4 faces[6]; };  // width, height, 1 when the face has an image
struct Varyings { float4 position : SV_Position; nointerpolation uint face : FACE; };
[shader("vertex")]
Varyings vs(uint i : SV_VertexID, uint face : SV_InstanceID) { return { fullscreen(i), face }; }
[shader("fragment")]
float4 fs(Varyings v) : SV_Target {
  uint w; uint h; uint n;
  layers.GetDimensions(w, h, n);
  let extent = float(max(w, h));
  let s = v.position.x / extent * 2.0 - 1.0;
  let t = v.position.y / extent * 2.0 - 1.0;
  float3 dir;
  switch (v.face) {
    case 0u: { dir = float3(1.0, -t, -s); break; }
    case 1u: { dir = float3(-1.0, -t, s); break; }
    case 2u: { dir = float3(s, 1.0, t); break; }
    case 3u: { dir = float3(s, -1.0, -t); break; }
    case 4u: { dir = float3(s, -t, 1.0); break; }
    default: { dir = float3(-s, -t, -1.0); break; }
  }
  let lookup = cubeFaceUv(dir);
  let size = sizes.faces[lookup.face];
  if (size.z == 0.0) { return float4(1.0); }
  let xy = clamp(int2(floor(lookup.uv * size.xy)), int2(0), int2(size.xy) - 1);
  return layers.Load(int4(xy, int(lookup.face), 0));
}
