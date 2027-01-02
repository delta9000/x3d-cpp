implementing surface;
struct VOut {
  float4 clip : SV_Position;
  // Two octahedral directions. Zero is the legacy path, two is singular.
  [[vk::location(4)]] nointerpolation float4 frame;
  [[vk::location(0)]] float3 posEye;
  [[vk::location(1)]] float3 normalEye;
  [[vk::location(2)]] float4 color;
  [[vk::location(3)]] float3 posWorld;
  [[vk::location(5)]] float4 uv01;  // texture coordinate sets 0 and 1
  [[vk::location(6)]] float4 uv23;  // sets 2 and 3
  [[vk::location(7)]] float3 posLocal;
  [[vk::location(8)]] float3 normalLocal;
  // The 3D coordinates of sets 0 to 3. WGSL passes no arrays between stages.
  [[vk::location(9)]] float4 tc3aFog; // xyz coordinates, w fog depth
  [[vk::location(10)]] float3 tc3b;
  [[vk::location(11)]] float3 tc3c;
  [[vk::location(12)]] float3 tc3d;
  // With WEIGHTED_COORDS the coordinates above are multiplied by the weight of their set.
  [[vk::location(13)]] float4 weights;
#ifdef INSTANCED
  [[vk::location(14)]] nointerpolation uint slot;
#endif
};

float2 wrapOct(float2 p) {
  return (1.0 - abs(p.yx)) * select(p >= 0.0, float2(1.0), float2(-1.0));
}
float2 encodeOct(float3 v) {
  let p = v.xy / dot(abs(v), float3(1.0));
  return select(v.z < 0.0, wrapOct(p), p);
}
float3 decodeOct(float2 p) {
  let z = 1.0 - abs(p.x) - abs(p.y);
  return normalize(float3(select(z < 0.0, wrapOct(p), p), z));
}
float3 eyeNormal(float3 n) {
  let world = mul(float4(n, 0.0), itemNormalModel()).xyz;
  if (environmentLighting || shadowPass) { return mul(world, transpose(F.eyeToWorld)); }
  return mul(float4(world, 0.0), F.view).xyz;
}
// Fully covered opaque casters need only position and fixed-function depth.
[shader("vertex")]
float4 vsDepth([[vk::location(0)]] float3 p,
#ifdef BROWSER_INSTANCES
               [[vk::location(11)]] uint instance
#else
               uint instance : SV_InstanceID
#endif
               ) : SV_Position {
#ifdef INSTANCED
  placement = instance;
#endif
  let c = mul(float4(p, 1.0), mul(mul(itemModel(), F.view), F.proj));
#ifdef SNAPPED_COVERAGE
  return snappedPosition(c);
#else
  return c;
#endif
}
struct Vertex {
  [[vk::location(0)]] float3 p;
  [[vk::location(1)]] float3 n;
  [[vk::location(2)]] float4 c;
  [[vk::location(3)]] float fogDepth;
  [[vk::location(4)]] float4 uv01;
  [[vk::location(5)]] float4 uv23;
  // Four times the same data in a mesh with one set of 3D coordinates.
  [[vk::location(6)]] float3 tc3a;
  [[vk::location(7)]] float3 tc3b;
  [[vk::location(8)]] float3 tc3c;
  [[vk::location(9)]] float3 tc3d;
  // Any data in a mesh without WEIGHTED_COORDS.
  [[vk::location(10)]] float4 weights;
};
VOut placedVertex(Vertex v) {
  var q = float4(1.0);
  if ((I.coords3 & WEIGHTED_COORDS) != 0u) { q = v.weights; }
  return triangleVertex(v.p, v.n, v.c, v.fogDepth, v.uv01 * q.xxyy, v.uv23 * q.zzww,
    { v.tc3a * q.x, v.tc3b * q.y, v.tc3c * q.z, v.tc3d * q.w }, q);
}
#ifdef INSTANCED
VOut instanceVertex(Vertex v, uint slot) {
  placement = slot;
  var o = placedVertex(v);
  o.slot = slot;
  return o;
}
// The host's vertex buffer holds the placement of each instance.
[shader("vertex")]
VOut vsInstanced(Vertex v, [[vk::location(11)]] uint slot) { return instanceVertex(v, slot); }
#endif
#ifdef INSTANCE_SLOTS
// A shadow draw passes the caster's placement as its first instance, because
// it need not be among the visible instances.
[shader("vertex")]
VOut vsLive(Vertex v, uint instance : SV_InstanceID) {
  return instanceVertex(v, select(shadowPass, instance, slots[instance]));
}
#endif
[shader("vertex")]
VOut vs(Vertex v) { return placedVertex(v); }
VOut triangleVertex(float3 p, float3 n, float4 c, float fd, float4 uv01, float4 uv23, float3 tc3[4], float4 weights) {
  VOut o = {};
  o.uv01 = uv01; o.uv23 = uv23; o.posLocal = p; o.normalLocal = n;
  o.tc3aFog = float4(tc3[0], fd); o.tc3b = tc3[1]; o.tc3c = tc3[2]; o.tc3d = tc3[3];
  o.weights = weights;
  let world = mul(float4(p, 1.0), itemModel());
  o.posWorld = world.xyz;
  if (shadowPass || F.splatDepth != 0u) {
    let mv = mul(itemModel(), F.view);
#ifdef SNAPPED_COVERAGE
    o.clip = select(shadowPass, snappedPosition(mul(float4(p, 1.0), mul(mv, F.proj))), captureClip(p));
#else
    o.clip = mul(float4(p, 1.0), mul(mv, F.proj));
#endif
    o.posEye = mul(float4(p, 1.0), mv).xyz;
  } else {
    let eye = mul(world, F.view);
    o.clip = mul(eye, F.proj);
    o.posEye = eye.xyz;
  }
  o.normalEye = eyeNormal(n);
  o.color = c;
  return o;
}
