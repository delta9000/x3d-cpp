import shared.buffers;
import splats.frame;
struct Shape { float4 s0; float2 s1; uint placement; uint sh; };
struct Placement { float4 a0; float4 a1; float4 a2; };
[[vk::binding(1, 0)]] StructuredBuffer<uint2> order;
[[vk::binding(2, 0)]] StructuredBuffer<float4> centres;
[[vk::binding(3, 0)]] StructuredBuffer<Shape> shapes;
[[vk::binding(4, 0)]] StructuredBuffer<Placement> placements;
[[vk::binding(5, 0)]] StructuredBuffer<float> sh;
[[vk::binding(6, 0)]] RWStructuredBuffer<Splat> output;
[shader("compute")] [numthreads(64, 1, 1)]
void project(uint3 id : SV_DispatchThreadID) {
  let i = id.x + id.y * 65535u * 64u;
  if (i >= elements(order)) { return; }
  output[i].radius = 0.0; // culled unless written below
  let index = order[i].y;
  let centre = centres[index];
  let w = F.viewport.x; let h = F.viewport.y;
  let t = mul(float4(centre.xyz, 1.0), F.view).xyz;
  let z = -t.z;
  if (z <= 0.0 || centre.w <= 0.0) { return; }
  let clip = mul(float4(t, 1.0), F.proj);
  if (clip.w <= 0.0) { return; }
  // Use the same rounded reciprocal as the triangle's per-sample test.
  let ndc = float3(clip.xy / clip.w, clip.z * (1.0 / clip.w));
  if (!(ndc.z > 0.0 && ndc.z <= 1.0)) { return; }
  let sx = (ndc.x * 0.5 + 0.5) * w; let sy = (ndc.y * 0.5 + 0.5) * h;
  let V = float3x3(F.view[0].xyz, F.view[1].xyz, F.view[2].xyz);
  let sp = shapes[index];
  let Sw = float3x3(float3(sp.s0.x, sp.s0.y, sp.s0.z), float3(sp.s0.y, sp.s0.w, sp.s1.x), float3(sp.s0.z, sp.s1.x, sp.s1.y));
  let fx = F.proj[0][0] * w * 0.5; let fy = F.proj[1][1] * h * 0.5;
  let dw = -F.proj[2].w / (clip.w * clip.w); // zero for orthographic views
  let j0 = mul(V, float3(fx / clip.w, 0.0, fx * t.x * dw));
  let j1 = mul(V, float3(0.0, fy / clip.w, fy * t.y * dw));
  let xx = dot(j0, mul(j0, Sw)); let b = dot(j0, mul(j1, Sw)); let yy = dot(j1, mul(j1, Sw));
  // Convolve once per pixel at either sample count, preserving projected mass.
  let area2 = xx * yy - b * b;
  let a = xx + 0.3; let c = yy + 0.3;
  let det = a * c - b * b;
  if (!(area2 > 0.0 && det > 0.0)) { return; }
  let opacity = centre.w * sqrt(area2 / det);
  if (!(opacity >= 1.0 / 255.0)) { return; }
  let mid = 0.5 * (a + c);
  let r = ceil(3.0 * sqrt(mid + sqrt(max(0.0, mid * mid - det))));
  if (sx + r < 0.0 || sx - r > w || sy + r < 0.0 || sy - r > h) { return; }
  // SplatProjection: the view direction in the splats' local frame (normalised model columns).
  let eye = -(mul(V, F.view[3].xyz));
  let placement = placements[sp.placement];
  var dir = float3(dot(placement.a0.xyz, centre.xyz - eye), dot(placement.a1.xyz, centre.xyz - eye), dot(placement.a2.xyz, centre.xyz - eye));
  dir = select(length(dir) > 0.0, normalize(dir), float3(0.0, 0.0, -1.0));
  let x = dir.x; let y = dir.y; let zz = dir.z;
  float basis[16] = {};
  basis[0] = 0.2820947917738781;
  let deg = uint(placement.a0.w);
  if (deg >= 1u) { basis[1] = -0.4886025119029199 * y; basis[2] = 0.4886025119029199 * zz; basis[3] = -0.4886025119029199 * x; }
  if (deg >= 2u) { basis[4] = 1.092548430592079 * x * y; basis[5] = -1.092548430592079 * y * zz;
    basis[6] = 0.3153915652525200 * (2.0 * zz * zz - x * x - y * y); basis[7] = -1.092548430592079 * x * zz;
    basis[8] = 0.5462742152960395 * (x * x - y * y); }
  if (deg >= 3u) { basis[9] = -0.5900435899266435 * y * (3.0 * x * x - y * y); basis[10] = 2.890611442640554 * x * y * zz;
    basis[11] = -0.4570457994644657 * y * (4.0 * zz * zz - x * x - y * y);
    basis[12] = 0.3731763325901154 * zz * (2.0 * zz * zz - 3.0 * x * x - 3.0 * y * y);
    basis[13] = -0.4570457994644657 * x * (4.0 * zz * zz - x * x - y * y); basis[14] = 1.445305721320277 * zz * (x * x - y * y);
    basis[15] = -0.5900435899266435 * x * (x * x - 3.0 * y * y); }
  var rgb = float3(0.5);
  for (uint k = 0u; k < (deg + 1u) * (deg + 1u); k++) {
    let i = sp.sh + 3u * k;
    rgb += basis[k] * float3(sh[i], sh[i+1u], sh[i+2u]);
  }
  rgb = min(max(rgb, float3(0.0)), float3(1.0));
  if (placement.a1.w == 0.0) { rgb = toLinear(rgb); }
  if (placement.a1.w == 2.0) { rgb = lodLinear(rgb); }
  output[i] = { float2(sx, sy), ndc.z, r, float3(c / det, -b / det, a / det), float4(rgb, opacity) };
}
