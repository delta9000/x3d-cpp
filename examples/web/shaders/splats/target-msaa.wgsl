@group(0) @binding(3) var scene : texture_multisampled_2d<f32>;
@group(0) @binding(4) var depths : texture_depth_multisampled_2d;
@fragment fn fs(@builtin(position) pos : vec4f, @builtin(sample_index) k : u32) -> @location(0) vec4f {
  let coord = vec2i(pos.xy);
  return composite(pos.xy, textureLoad(scene, coord, k), textureLoad(depths, coord, k));
}
