// Capture lookups magnify interpolation errors. Keep hardware coverage, but
// evaluate the original triangle as Rasterizer::rasterTriangle does. At a
// silhouette the nearest face at a sample can differ from the one at the centre.
struct Triangle {
  @builtin(position) clip : vec4f,
  @location(0) @interpolate(flat) ids : vec3u,
  @location(1) @interpolate(flat) sampleIndex : u32,
};
@vertex fn vsCapture(@builtin(vertex_index) i : u32, @builtin(instance_index) sampleIndex : u32) -> Triangle {
  let first = i - i % 3u;
  var ids = vec3u(first, first + 1u, first + 2u);
  if (I.indexed != 0u) { ids = vec3u(indices[ids.x], indices[ids.y], indices[ids.z]); }
  return Triangle(captureVertex(ids[i % 3u]).clip, ids, sampleIndex);
}
fn captureVertex(i : u32) -> VOut {
  let o = i * STRIDE;
  return triangleVertex(vec3f(verts[o], verts[o + 1u], verts[o + 2u]),
    vec3f(verts[o + 3u], verts[o + 4u], verts[o + 5u]),
    vec4f(verts[o + 6u], verts[o + 7u], verts[o + 8u], verts[o + 9u]), verts[o + 10u],
    vec4f(verts[o + 11u], verts[o + 12u], verts[o + 13u], verts[o + 14u]),
    vec4f(verts[o + 15u], verts[o + 16u], verts[o + 17u], verts[o + 18u]),
    vec3f(verts[o + 19u], verts[o + 20u], verts[o + 21u]));
}
fn captureScreen(c : vec4f) -> vec4f {
  let iw = 1.0 / select(1e-12, c.w, c.w != 0.0);
  let n = c.xyz * iw;
  return vec4f(F.origin + (n.xy * 0.5 + 0.5) * F.viewport, n.z, iw);
}
fn edge(a : vec2f, b : vec2f, p : vec2f) -> f32 {
  return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}
fn edges(a : vec2f, b : vec2f, c : vec2f, p : vec2f) -> vec3f {
  return vec3f(edge(b, c, p), edge(c, a, p), edge(a, b, p));
}
struct Fragment { @location(0) color : vec4f, @builtin(frag_depth) depth : f32, @builtin(sample_mask) mask : u32 };
override msaa : bool = false;
@fragment fn fsCapture(t : Triangle, @builtin(front_facing) front : bool) -> Fragment {
  let A = captureVertex(t.ids.x); let B = captureVertex(t.ids.y); let C = captureVertex(t.ids.z);
  let a = captureScreen(A.clip); let b = captureScreen(B.clip); let c = captureScreen(C.clip);
  let area = edge(a.xy, b.xy, c.xy);
  if (abs(area) < 1e-9) { discard; }
  let inv = 1.0 / area;
  let pixel = floor(t.clip.xy) + 0.5;
  let p = vec2f(pixel.x, f32(I.framebufferHeight) - pixel.y);
  let r = edges(a.xy, b.xy, c.xy, p) * inv * vec3f(a.w, b.w, c.w);
  let iw = r.x + r.y + r.z;
  let w = select(0.0, 1.0 / iw, abs(iw) > 1e-12);
  var v : VOut;
  v.clip = vec4f(pixel, t.clip.zw);
  v.posEye = (A.posEye * r.x + B.posEye * r.y + C.posEye * r.z) * w;
  v.normalEye = (A.normalEye * r.x + B.normalEye * r.y + C.normalEye * r.z) * w;
  v.color = (A.color * r.x + B.color * r.y + C.color * r.z) * w;
  v.posWorld = (A.posWorld * r.x + B.posWorld * r.y + C.posWorld * r.z) * w;
  v.fogDepth = (A.fogDepth * r.x + B.fogDepth * r.y + C.fogDepth * r.z) * w;
  v.uv01 = (A.uv01 * r.x + B.uv01 * r.y + C.uv01 * r.z) * w;
  v.uv23 = (A.uv23 * r.x + B.uv23 * r.y + C.uv23 * r.z) * w;
  v.posLocal = (A.posLocal * r.x + B.posLocal * r.y + C.posLocal * r.z) * w;
  v.normalLocal = (A.normalLocal * r.x + B.normalLocal * r.y + C.normalLocal * r.z) * w;
  v.tc3 = (A.tc3 * r.x + B.tc3 * r.y + C.tc3 * r.z) * w;
  // Framebuffer::kOffsets4 relative to the centre, in bottom-up coordinates.
  let offsets = array<vec2f, 4>(vec2f(-0.125, 0.375), vec2f(0.375, 0.125), vec2f(-0.375, -0.125), vec2f(0.125, -0.375));
  let s = edges(a.xy, b.xy, c.xy, p + select(vec2f(0.0), offsets[t.sampleIndex], msaa)) * inv;
  // Affine z/w in screen space. Constant planes stay exact on shared samples.
  let depth = a.z + s.y * (b.z - a.z) + s.z * (c.z - a.z);
  return Fragment(primColor(triangleColor(v, front)), depth, 1u << t.sampleIndex);
}
