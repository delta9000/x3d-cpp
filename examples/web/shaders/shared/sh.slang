module sh;
// Real spherical harmonics of bands 0 to 2 in a unit direction.
public Array<float, 9> shBasis(float3 d) {
  return { 0.282095, 0.488603*d.y, 0.488603*d.z, 0.488603*d.x,
    1.092548*d.x*d.y, 1.092548*d.y*d.z, 0.315392*(3.0*d.z*d.z - 1.0),
    1.092548*d.x*d.z, 0.546274*(d.x*d.x - d.y*d.y) };
}
