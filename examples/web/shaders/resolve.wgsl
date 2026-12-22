@group(0) @binding(0) var samples : texture_multisampled_2d<f32>;
@vertex fn vs(@builtin(vertex_index) i : u32) -> @builtin(position) vec4f {
  return vec4f(vec2f(f32((i << 1u) & 2u), f32(i & 2u)) * 2.0 - 1.0, 0.0, 1.0);
}
@fragment fn fs(@builtin(position) p : vec4f) -> @location(0) vec4f {
  var sum = vec4f(0.0);
  for (var i = 0; i < 4; i++) { sum += round(textureLoad(samples, vec2i(p.xy), i) * 255.0); }
  return floor((sum + 2.0) * 0.25) / 255.0;
}
