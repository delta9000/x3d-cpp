#include "geometry/mesh_builder/MeshBuilderDetail.hpp"
#include "GeometryFields.hpp"

#include <algorithm>
#include <cmath>

namespace x3d::runtime::extract::mesh_detail {

void emitTri(MeshData &m, const SFVec3f &a, const SFVec3f &b, const SFVec3f &c,
             const SFVec3f &na, const SFVec3f &nb, const SFVec3f &nc,
             const SFVec2f &ta, const SFVec2f &tb, const SFVec2f &tc) {
  auto base = static_cast<std::uint32_t>(m.positions.size());
  m.positions.push_back(a);
  m.positions.push_back(b);
  m.positions.push_back(c);
  m.indices.push_back(base);
  m.indices.push_back(base + 1);
  m.indices.push_back(base + 2);
  m.normals.push_back(na);
  m.normals.push_back(nb);
  m.normals.push_back(nc);
  m.texcoords.push_back(ta);
  m.texcoords.push_back(tb);
  m.texcoords.push_back(tc);
}


float seamShiftedS(int j, int n) {
  float s = static_cast<float>(j) / static_cast<float>(n) + 0.5f;
  return s - std::floor(s);
}

void tessellateBox(MeshData &m, const SFVec3f &size) {
  const float hx = size.x * 0.5f, hy = size.y * 0.5f, hz = size.z * 0.5f;
  // Each face: outward normal + its four corners listed CCW as seen from
  // outside (so the geometric CCW normal == the face normal).
  struct Face {
    SFVec3f n;
    SFVec3f v0, v1, v2, v3;
  };
  const Face faces[6] = {
      // +X
      {{1, 0, 0}, {hx, -hy, hz}, {hx, -hy, -hz}, {hx, hy, -hz}, {hx, hy, hz}},
      // -X
      {{-1, 0, 0},
       {-hx, -hy, -hz},
       {-hx, -hy, hz},
       {-hx, hy, hz},
       {-hx, hy, -hz}},
      // +Y
      {{0, 1, 0}, {-hx, hy, hz}, {hx, hy, hz}, {hx, hy, -hz}, {-hx, hy, -hz}},
      // -Y
      {{0, -1, 0},
       {-hx, -hy, -hz},
       {hx, -hy, -hz},
       {hx, -hy, hz},
       {-hx, -hy, hz}},
      // +Z
      {{0, 0, 1}, {-hx, -hy, hz}, {hx, -hy, hz}, {hx, hy, hz}, {-hx, hy, hz}},
      // -Z
      {{0, 0, -1},
       {hx, -hy, -hz},
       {-hx, -hy, -hz},
       {-hx, hy, -hz},
       {hx, hy, -hz}},
  };
  // default texcoords: each face maps the unit square [0,1]x[0,1] across
  // its 4 corners, listed in the same CCW v0,v1,v2,v3 order as above:
  //   v0->(0,0)  v1->(1,0)  v2->(1,1)  v3->(0,1).
  const SFVec2f t0{0.0f, 0.0f}, t1{1.0f, 0.0f}, t2{1.0f, 1.0f}, t3{0.0f, 1.0f};
  for (const Face &f : faces) {
    emitTri(m, f.v0, f.v1, f.v2, f.n, f.n, f.n, t0, t1, t2);
    emitTri(m, f.v0, f.v2, f.v3, f.n, f.n, f.n, t0, t2, t3);
  }
}

void tessellateSphere(MeshData &m, float radius, int rings, int segments) {
  if (rings < 2)
    rings = 2;
  if (segments < 3)
    segments = 3;
  const float pi = 3.14159265358979323846f;
  // Lattice of (rings+1) x (segments+1) positions; phi from +Y pole (0) down.
  const auto vert = [&](int i, int j) {
    const float phi = pi * static_cast<float>(i) / static_cast<float>(rings);
    const float theta =
        2.0f * pi * static_cast<float>(j) / static_cast<float>(segments);
    const float sinPhi = std::sin(phi), cosPhi = std::cos(phi);
    // Outward radial direction; +Y at i=0, -Y at i=rings.
    return SFVec3f{sinPhi * std::sin(theta), cosPhi, sinPhi * std::cos(theta)};
  };
  // Default texcoords: s wraps 0..1 CCW-from-above with the seam
  // at the back (-Z meridian, §13.3.7), via seamShiftedS + the per-slice wrap
  // fix. t = 0 at the -Y (south) pole .. 1 at the +Y (north) pole. Since phi
  // runs 0 at +Y to pi at -Y, t = 1 - i/rings.
  const auto tFor = [&](int i) {
    return 1.0f - static_cast<float>(i) / static_cast<float>(rings);
  };
  for (int i = 0; i < rings; ++i)
    for (int j = 0; j < segments; ++j) {
      const SFVec3f n00 = vert(i, j), n01 = vert(i, j + 1);
      const SFVec3f n10 = vert(i + 1, j), n11 = vert(i + 1, j + 1);
      float sL = seamShiftedS(j, segments), sR = seamShiftedS(j + 1, segments);
      if (sR <= sL)
        sR += 1.0f; // seam slice closes to 1.0 (no texture reversal)
      const float tT = tFor(i), tB = tFor(i + 1);
      const SFVec2f t00{sL, tT}, t01{sR, tT};
      const SFVec2f t10{sL, tB}, t11{sR, tB};
      const auto P = [&](const SFVec3f &n) {
        return SFVec3f{n.x * radius, n.y * radius, n.z * radius};
      };
      // CCW from outside. The top row (i==0) is a fan to the +Y pole and the
      // bottom row (i==rings-1) a fan to the -Y pole — each contributes one
      // triangle; the (rings-2) middle bands contribute the full quad (two
      // triangles). Total = S*2*(rings-1).
      // Top row (i==0): n00 and n01 coincide at the +Y pole, so the
      //   (n00,n11,n01) half is degenerate — keep only (n00,n10,n11).
      // Bottom row (i==rings-1): n10 and n11 coincide at the -Y pole, so the
      //   (n00,n10,n11) half is degenerate — keep only (n00,n11,n01).
      if (i != rings - 1)
        emitTri(m, P(n00), P(n10), P(n11), n00, n10, n11, t00, t10, t11);
      if (i != 0)
        emitTri(m, P(n00), P(n11), P(n01), n00, n11, n01, t00, t11, t01);
    }
}

void tessellateCone(MeshData &m, float bottomRadius, float height, int slices,
                    bool side, bool bottom) {
  if (slices < 3)
    slices = 3;
  const float pi = 3.14159265358979323846f;
  const float top = height * 0.5f, bot = -height * 0.5f;
  const SFVec3f apex{0.0f, top, 0.0f};
  // Side-slant for outward normals: the lateral normal tilts up by the cone's
  // half-angle. nY component = bottomRadius / slant; radial component scaled.
  const float slant = std::sqrt(bottomRadius * bottomRadius + height * height);
  const float nY = (slant > 0.0f) ? bottomRadius / slant : 0.0f;
  const float nR = (slant > 0.0f) ? height / slant : 1.0f;
  const auto ring = [&](int j) {
    const float a =
        2.0f * pi * static_cast<float>(j) / static_cast<float>(slices);
    return SFVec3f{bottomRadius * std::sin(a), bot, bottomRadius * std::cos(a)};
  };
  // Outward lateral normal at angle a.
  const auto sideNormal = [&](int j) {
    const float a =
        2.0f * pi * static_cast<float>(j) / static_cast<float>(slices);
    return vec3::normalizeOrZero(SFVec3f{nR * std::sin(a), nY, nR * std::cos(a)});
  };
  // Default texcoords. Side: s wraps CCW-from-above with the seam
  // at the back (-Z, §13.3.2) via seamShiftedS + per-slice wrap fix; t = 0 at
  // the base rim .. 1 at the apex. Bottom cap: a circle inscribed in [0,1]^2
  // centred at (0.5,0.5); the cap is right side up when the cone's top is
  // rotated toward -Z: seen from +Z the base then faces the viewer with its +Z
  // rim at the top, so the +Z rim maps to t=1 (capUv y-scale = +0.5).
  const auto capUv = [&](int j, float y) {
    const float a =
        2.0f * pi * static_cast<float>(j) / static_cast<float>(slices);
    return SFVec2f{0.5f + 0.5f * std::sin(a), 0.5f + y * std::cos(a)};
  };
  if (side)
    for (int j = 0; j < slices; ++j) {
      const SFVec3f b0 = ring(j), b1 = ring(j + 1);
      const SFVec3f nb0 = sideNormal(j), nb1 = sideNormal(j + 1);
      // Apex normal = average of the two adjacent base normals (seam-stable).
      const SFVec3f na = vec3::normalizeOrZero(
          SFVec3f{(nb0.x + nb1.x) * 0.5f, nb0.y, (nb0.z + nb1.z) * 0.5f});
      float sL = seamShiftedS(j, slices), sR = seamShiftedS(j + 1, slices);
      if (sR <= sL)
        sR += 1.0f; // seam slice closes to 1.0 (no texture reversal)
      // CCW from outside: apex (t=1), b0 (t=0), b1 (t=0). Apex s = midpoint.
      const SFVec2f ta{(sL + sR) * 0.5f, 1.0f};
      const SFVec2f t0{sL, 0.0f}, t1{sR, 0.0f};
      emitTri(m, apex, b0, b1, na, nb0, nb1, ta, t0, t1);
    }
  if (bottom) {
    const SFVec3f dn{0.0f, -1.0f, 0.0f};
    const SFVec3f cen{0.0f, bot, 0.0f};
    const SFVec2f cuv{0.5f, 0.5f};
    for (int j = 0; j < slices; ++j) {
      const SFVec3f b0 = ring(j), b1 = ring(j + 1);
      // Seen from below (outside), CCW order is center, b1, b0.
      emitTri(m, cen, b1, b0, dn, dn, dn, cuv, capUv(j + 1, 0.5f),
              capUv(j, 0.5f));
    }
  }
}

void tessellateCylinder(MeshData &m, float radius, float height, int slices,
                        bool side, bool top, bool bottom) {
  if (slices < 3)
    slices = 3;
  const float pi = 3.14159265358979323846f;
  const float ty = height * 0.5f, by = -height * 0.5f;
  const auto dir = [&](int j) {
    const float a =
        2.0f * pi * static_cast<float>(j) / static_cast<float>(slices);
    return SFVec3f{std::sin(a), 0.0f, std::cos(a)};
  };
  const auto at = [&](const SFVec3f &d, float y) {
    return SFVec3f{d.x * radius, y, d.z * radius};
  };
  // Default texcoords. Side: s wraps CCW-from-above with the seam
  // at the back (-Z, §13.3.3) via seamShiftedS + per-slice wrap fix; t = 0 at
  // the bottom rim .. 1 at the top rim. Caps: a circle inscribed in [0,1]^2
  // centred at (0.5,0.5). Seen from +Z, tilting the top toward +Z swings the
  // top cap's +Z rim down, so the top is upright with its -Z rim at t=1 (capUv
  // y-scale = -0.5); tilting it toward -Z shows the bottom with its +Z rim up
  // (+Z rim -> t=1, capUv y-scale = +0.5).
  const auto capUv = [&](int j, float yScale) {
    const float a =
        2.0f * pi * static_cast<float>(j) / static_cast<float>(slices);
    return SFVec2f{0.5f + 0.5f * std::sin(a), 0.5f + yScale * std::cos(a)};
  };
  if (side)
    for (int j = 0; j < slices; ++j) {
      const SFVec3f d0 = dir(j), d1 = dir(j + 1);
      const SFVec3f t0 = at(d0, ty), t1 = at(d1, ty);
      const SFVec3f b0 = at(d0, by), b1 = at(d1, by);
      float s0 = seamShiftedS(j, slices), s1 = seamShiftedS(j + 1, slices);
      if (s1 <= s0)
        s1 += 1.0f; // seam slice closes to 1.0 (no texture reversal)
      const SFVec2f uB0{s0, 0.0f}, uB1{s1, 0.0f}, uT0{s0, 1.0f}, uT1{s1, 1.0f};
      // CCW from outside: (b0, b1, t1) + (b0, t1, t0).
      emitTri(m, b0, b1, t1, d0, d1, d1, uB0, uB1, uT1);
      emitTri(m, b0, t1, t0, d0, d1, d0, uB0, uT1, uT0);
    }
  if (top) {
    const SFVec3f up{0.0f, 1.0f, 0.0f};
    const SFVec3f cen{0.0f, ty, 0.0f};
    const SFVec2f cuv{0.5f, 0.5f};
    for (int j = 0; j < slices; ++j) {
      const SFVec3f a = at(dir(j), ty), b = at(dir(j + 1), ty);
      // Seen from above (outside), CCW order is center, a, b.
      emitTri(m, cen, a, b, up, up, up, cuv, capUv(j, -0.5f),
              capUv(j + 1, -0.5f));
    }
  }
  if (bottom) {
    const SFVec3f dn{0.0f, -1.0f, 0.0f};
    const SFVec3f cen{0.0f, by, 0.0f};
    const SFVec2f cuv{0.5f, 0.5f};
    for (int j = 0; j < slices; ++j) {
      const SFVec3f a = at(dir(j), by), b = at(dir(j + 1), by);
      // Seen from below (outside), CCW order is center, b, a.
      emitTri(m, cen, b, a, dn, dn, dn, cuv, capUv(j + 1, 0.5f),
              capUv(j, 0.5f));
    }
  }
}

bool Builder::buildPrimitive() {
  // Analytic primitives — no coord node; tessellated parametrically with
  // CCW outward winding + outward per-corner normals (compose under the same
  // cull rule as composed meshes). Dispatched before the coord guard. A
  // negative dimension, outside the field's range, reads as its magnitude:
  // the mesh would otherwise be inside out.
  if (t == "Box") {
    const SFVec3f size =
        geombounds::getField<SFVec3f>(*geom, "size", SFVec3f{2.0f, 2.0f, 2.0f});
    tessellateBox(mesh, {std::fabs(size.x), std::fabs(size.y), std::fabs(size.z)});
    mesh.hasNormals = !mesh.normals.empty();
    return true;
  }
  if (t == "Sphere") {
    const float radius =
        std::fabs(geombounds::getField<SFFloat>(*geom, "radius", 1.0f));
    tessellateSphere(mesh, radius, opt.sphereRings, opt.sphereSegments);
    mesh.hasNormals = !mesh.normals.empty();
    return true;
  }
  if (t == "Cone") {
    const float br =
        std::fabs(geombounds::getField<SFFloat>(*geom, "bottomRadius", 1.0f));
    const float h =
        std::fabs(geombounds::getField<SFFloat>(*geom, "height", 2.0f));
    const bool side = geombounds::getField<SFBool>(*geom, "side", true);
    const bool bottom = geombounds::getField<SFBool>(*geom, "bottom", true);
    tessellateCone(mesh, br, h, opt.radialSlices, side, bottom);
    mesh.hasNormals = !mesh.normals.empty();
    return true;
  }
  if (t == "Cylinder") {
    const float radius =
        std::fabs(geombounds::getField<SFFloat>(*geom, "radius", 1.0f));
    const float h =
        std::fabs(geombounds::getField<SFFloat>(*geom, "height", 2.0f));
    const bool side = geombounds::getField<SFBool>(*geom, "side", true);
    const bool top = geombounds::getField<SFBool>(*geom, "top", true);
    const bool bottom = geombounds::getField<SFBool>(*geom, "bottom", true);
    tessellateCylinder(mesh, radius, h, opt.radialSlices, side, top, bottom);
    mesh.hasNormals = !mesh.normals.empty();
    return true;
  }
  return false;
}

} // namespace x3d::runtime::extract::mesh_detail
