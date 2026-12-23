@group(0) @binding(4) var scene : texture_2d<f32>;
@group(0) @binding(5) var depths : texture_depth_2d;
@fragment fn fs(@builtin(position) pos : vec4f) -> @location(0) vec4f {
  let coord = vec2i(pos.xy);
  return composite(pos.xy, textureLoad(scene, coord, 0), textureLoad(depths, coord, 0));
}
