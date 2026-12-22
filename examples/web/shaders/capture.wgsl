@group(0) @binding(0) var color : texture_2d<f32>;
@group(0) @binding(1) var depth : texture_depth_2d;
@group(0) @binding(2) var<uniform> params : vec4f; // near, white distance, channels, projection
@fragment fn store(@builtin(position) p : vec4f) -> @location(0) vec4f {
  let xy = vec2i(i32(p.x), i32(textureDimensions(color).y) - 1 - i32(p.y));
  var c = textureLoad(color, xy, 0);
  if (params.z == 0.0) {
    let z = textureLoad(depth, xy, 0);
    // Linear eye distance, black at near and white at far (or the scene bound).
    var linear = 1.0 - z;
    if (params.w <= 0.0 && z > 0.0) {
      let a = params.x * (1.0 - z);
      let span = select(a + params.y * z, (params.y - params.x) * z, params.w < 0.0);
      linear = min(1.0, a / span);
    }
    return vec4f(vec3f(floor(linear * 255.0 + 0.5) / 255.0), 1.0);
  }
  if (params.z <= 2.0) { c = vec4f(c.rrr, c.a); }
  if (params.z == 1.0 || params.z == 3.0) { c.a = 1.0; }
  return c;
}
@fragment fn mip(@builtin(position) p : vec4f) -> @location(0) vec4f {
  let xy = vec2i(p.xy) * 2; let edge = vec2i(textureDimensions(color)) - 1;
  var sum = vec4f(0.0);
  for (var y = 0; y < 2; y++) { for (var x = 0; x < 2; x++) {
    sum += round(textureLoad(color, min(edge, xy + vec2i(x, y)), 0) * 255.0);
  }}
  return floor((sum + 2.0) * 0.25) / 255.0;
}
