// Project a bottom-up cube into irradiance / pi, as projectIrradiance does.
// Each invocation integrates one face column, at enough points per texel that
// a face has at least 16 along each side. The second pass sums columns and
// applies the cosine-lobe convolution to each band, once per captured image.
@group(0) @binding(0) var cube : texture_2d_array<f32>;
@group(0) @binding(1) var<storage, read_write> columns : array<array<vec4f, 9>>;
@group(0) @binding(2) var<storage, read_write> coefficients : array<vec4f, 9>;
@group(0) @binding(3) var<uniform> faces : array<vec4u, 6>;
@compute @workgroup_size(64) fn project(@builtin(global_invocation_id) id : vec3u) {
  let n = faces[id.y].yz;
  if (id.x >= n.x) { return; }
  var sum : array<vec3f, 9>;
  let per = (n + 15u) / n;
  let points = n * per;
  for (var i = 0u; i < per.x * points.y; i++) {
    let x = id.x * per.x + i % per.x;
    let y = i / per.x;
    let u = 2.0 * (f32(x) + 0.5) / f32(points.x) - 1.0;
    let v = 2.0 * (f32(y) + 0.5) / f32(points.y) - 1.0;
    var d : vec3f;
    switch id.y {
      case 0u: { d = vec3f(u, v, -1.0); }
      case 1u: { d = vec3f(-u, v, 1.0); }
      case 2u: { d = vec3f(1.0, v, u); }
      case 3u: { d = vec3f(-1.0, v, -u); }
      case 4u: { d = vec3f(u, 1.0, v); }
      default: { d = vec3f(u, -1.0, -v); }
    }
    let r2 = 1.0 + u*u + v*v;
    let weight = 4.0 / f32(points.x*points.y) / (r2 * sqrt(r2));
    let c = textureLoad(cube, vec2u(id.x, y / per.y), id.y, 0).xyz;
    let linear = select(pow((c + 0.055) / 1.055, vec3f(2.4)), c / 12.92, c <= vec3f(0.04045));
    let basis = shBasis(d / length(d));
    for (var k = 0u; k < 9u; k++) { sum[k] += linear * basis[k] * weight; }
  }
  let column = id.y * textureDimensions(cube).x + id.x;
  for (var k = 0u; k < 9u; k++) { columns[column][k] = vec4f(sum[k], 0.0); }
}
@compute @workgroup_size(9) fn convolve(@builtin(local_invocation_index) k : u32) {
  var sum = vec4f(0.0);
  for (var i = 0u; i < arrayLength(&columns); i++) { sum += columns[i][k]; }
  let band = select(select(0.25, 2.0 / 3.0, k < 4u), 1.0, k == 0u);
  coefficients[k] = sum * band;
}
