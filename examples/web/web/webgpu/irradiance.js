// irradiance.js — what irradiance.slang computes, for a device without compute.

const LINEAR = Float64Array.from({ length: 256 }, (_, i) => i / 255 <= 0.04045 ? i / 255 / 12.92 : ((i / 255 + 0.055) / 1.055) ** 2.4);
// The direction of (u, v) on each face: the coordinate that x, y and z take from [u, v, 1, -u, -v, -1].
const RAYS = [[0, 1, 5], [3, 1, 2], [2, 1, 0], [5, 1, 3], [0, 2, 1], [0, 5, 4]];

/** The nine coefficients of irradiance / pi, four floats each, of six faces of { w, h, rgba }. */
export function cubeIrradiance(faces) {
  const sum = new Float64Array(36), basis = new Float64Array(9);
  faces.forEach(({ w, h, rgba }, face) => {
    // At least 16 points along each side.
    const [rx, ry, rz] = RAYS[face], ray = new Float64Array(6);
    const px = Math.floor((w + 15) / w), py = Math.floor((h + 15) / h), W = w * px, H = h * py;
    for (let j = 0; j < H; j++) for (let i = 0; i < W; i++) {
      const u = 2 * (i + 0.5) / W - 1, v = 2 * (j + 0.5) / H - 1, r2 = 1 + u * u + v * v, r = Math.sqrt(r2);
      ray[0] = u / r; ray[1] = v / r; ray[2] = 1 / r; ray[3] = -ray[0]; ray[4] = -ray[1]; ray[5] = -ray[2];
      const x = ray[rx], y = ray[ry], z = ray[rz];
      const at = 4 * (Math.floor(j / py) * w + Math.floor(i / px)), weight = 4 / (W * H) / (r2 * r);
      basis[0] = 0.282095; basis[1] = 0.488603 * y; basis[2] = 0.488603 * z; basis[3] = 0.488603 * x;
      basis[4] = 1.092548 * x * y; basis[5] = 1.092548 * y * z; basis[6] = 0.315392 * (3 * z * z - 1);
      basis[7] = 1.092548 * x * z; basis[8] = 0.546274 * (x * x - y * y);
      for (let c = 0; c < 3; c++) {
        const light = LINEAR[rgba[at + c]] * weight;
        for (let k = 0; k < 9; k++) sum[4 * k + c] += light * basis[k];
      }
    }
  });
  // The cosine lobe of each band.
  return Float32Array.from(sum, (x, i) => x * (i < 4 ? 1 : i < 16 ? 2 / 3 : 0.25));
}
