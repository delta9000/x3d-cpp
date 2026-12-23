module cube;
// The face a direction hits, in CubeFace order, and its bottom-up texture
// coordinates (Texture.hpp cubeFaceUv).
public struct CubeLookup { public float2 uv; public uint face; };
public CubeLookup cubeFaceUv(float3 dir) {
  let a = abs(dir);
  uint face; float2 uv;
  if (a.z >= a.x && a.z >= a.y) {
    let u = dir.x / a.z; let v = dir.y / a.z;
    if (dir.z < 0.0) { face = 0u; uv = float2(u, v); } else { face = 1u; uv = float2(-u, v); }
  } else if (a.x >= a.y) {
    let u = -dir.z / a.x; let v = dir.y / a.x;
    if (dir.x > 0.0) { face = 2u; uv = float2(-u, v); } else { face = 3u; uv = float2(u, v); }
  } else {
    let u = dir.x / a.y; let v = -dir.z / a.y;
    if (dir.y > 0.0) { face = 4u; uv = float2(u, -v); } else { face = 5u; uv = float2(u, v); }
  }
  return { uv * 0.5 + 0.5, face };
}
