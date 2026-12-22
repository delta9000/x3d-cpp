@vertex fn vsInstanced(@location(0) p : vec3f, @location(1) n : vec3f, @location(2) c : vec4f,
                       @location(3) fd : f32, @location(4) uv01 : vec4f, @location(5) uv23 : vec4f,
                       @location(6) tc3 : vec3f, @location(7) slot : u32) -> VOut {
  placement = slot;
  var o = triangleVertex(p, n, c, fd, uv01, uv23, tc3);
  o.slot = slot;
  return o;
}
@fragment fn fsInstanced(v : VOut, @builtin(front_facing) front : bool) -> @location(0) vec4f {
  placement = v.slot;
  return primColor(triangleColor(v, front));
}
