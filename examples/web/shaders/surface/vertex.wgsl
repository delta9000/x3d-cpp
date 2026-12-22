struct VOut {
  @builtin(position) clip : vec4f,
  @location(0) posEye : vec3f,
  @location(1) normalEye : vec3f,
  @location(2) color : vec4f,
  @location(3) posWorld : vec3f,
  @location(4) fogDepth : f32,
  @location(5) uv01 : vec4f,          // texture coordinate sets 0 and 1
  @location(6) uv23 : vec4f,          // sets 2 and 3
  @location(7) posLocal : vec3f,
  @location(8) normalLocal : vec3f,
  @location(9) tc3 : vec3f,           // authored TextureCoordinate3D/4D
};

fn eyeNormal(n : vec3f) -> vec3f {
  let world = (I.normalModel * vec4f(n, 0.0)).xyz;
  if (environmentLighting || shadowPass) { return transpose(F.eyeToWorld) * world; }
  return (F.view * vec4f(world, 0.0)).xyz;
}
// Fully covered opaque casters need only position and fixed-function depth.
@vertex fn vsDepth(@location(0) p : vec3f) -> @builtin(position) vec4f {
  return (F.proj * (F.view * I.model)) * vec4f(p, 1.0);
}
@vertex fn vs(@location(0) p : vec3f, @location(1) n : vec3f, @location(2) c : vec4f,
              @location(3) fd : f32, @location(4) uv01 : vec4f, @location(5) uv23 : vec4f,
              @location(6) tc3 : vec3f) -> VOut {
  return triangleVertex(p, n, c, fd, uv01, uv23, tc3);
}
fn triangleVertex(p : vec3f, n : vec3f, c : vec4f, fd : f32, uv01 : vec4f, uv23 : vec4f, tc3 : vec3f) -> VOut {
  var o : VOut;
  o.uv01 = uv01; o.uv23 = uv23; o.posLocal = p; o.normalLocal = n; o.tc3 = tc3;
  let world = I.model * vec4f(p, 1.0);
  o.posWorld = world.xyz;
  o.fogDepth = fd;
  if (shadowPass || F.splatDepth != 0u) {
    let mv = F.view * I.model;
    o.clip = (F.proj * mv) * vec4f(p, 1.0);
    o.posEye = (mv * vec4f(p, 1.0)).xyz;
  } else {
    let eye = F.view * world;
    o.clip = F.proj * eye;
    o.posEye = eye.xyz;
  }
  o.normalEye = eyeNormal(n);
  o.color = c;
  return o;
}
