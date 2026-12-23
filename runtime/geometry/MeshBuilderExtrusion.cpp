#include "geometry/mesh_builder/MeshBuilderDetail.hpp"
#include "GeometryFields.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>

namespace x3d::runtime::extract::mesh_detail {

SFVec3f rotateAxisAngle(const SFVec3f &v, const SFVec3f &axis, float angle) {
  const float len = vec3::length(axis);
  if (len <= 1e-12f || angle == 0.0f)
    return v; // identity rotation.
  const SFVec3f k{axis.x / len, axis.y / len, axis.z / len};
  const float c = std::cos(angle), s = std::sin(angle);
  const SFVec3f kxv = vec3::cross(k, v);
  const float kdv = vec3::dot(k, v);
  return SFVec3f{v.x * c + kxv.x * s + k.x * kdv * (1.0f - c),
                 v.y * c + kxv.y * s + k.y * kdv * (1.0f - c),
                 v.z * c + kxv.z * s + k.z * kdv * (1.0f - c)};
}

void tessellateExtrusion(MeshData &m, const std::vector<SFVec2f> &crossSection,
                         const std::vector<SFVec3f> &spine,
                         const std::vector<SFRotation> &orientation,
                         const std::vector<SFVec2f> &scale, bool beginCap,
                         bool endCap, bool convex, bool ccw, float creaseAngle,
                         bool genTexCoords) {
  const int ns = static_cast<int>(spine.size());
  const int nc = static_cast<int>(crossSection.size());
  if (ns < 2 || nc < 2)
    return;

  // Unit vectors closer than this are parallel.
  const float eps = 1e-7f;
  // Lengths are judged against the rounding of the float coordinates they come
  // from, so an extrusion a millimetre long keeps the shape it has at a metre.
  constexpr double kUlp = std::numeric_limits<float>::epsilon();
  double spineReach = 0, sectionReach = 0;
  for (const SFVec3f &p : spine)
    spineReach = std::max({spineReach, std::fabs(double(p.x)), std::fabs(double(p.y)),
                           std::fabs(double(p.z))});
  for (const SFVec2f &p : crossSection)
    sectionReach = std::max({sectionReach, std::fabs(double(p.x)), std::fabs(double(p.y))});
  const double spineNoise = kUlp * spineReach, sectionNoise = kUlp * sectionReach;

  const auto sub3 = [](const SFVec3f &a, const SFVec3f &b) {
    return SFVec3d{double(a.x) - b.x, double(a.y) - b.y, double(a.z) - b.z};
  };
  const auto length3 = [](const SFVec3d &a) { return std::hypot(a.x, a.y, a.z); };
  const auto unit3 = [](const SFVec3d &a, double l) {
    return l > 0 ? SFVec3f{float(a.x / l), float(a.y / l), float(a.z / l)} : SFVec3f{};
  };
  const auto coincident3 = [&](const SFVec3f &a, const SFVec3f &b) {
    return length3(sub3(a, b)) <= spineNoise;
  };
  // Closed cross-section (first vertex coincides with last) per the spec.
  const bool csClosed =
      std::fabs(double(crossSection[0].x) - crossSection[nc - 1].x) <= sectionNoise &&
      std::fabs(double(crossSection[0].y) - crossSection[nc - 1].y) <= sectionNoise;

  // (ADR-0031, §13.3.5.4.5): fewer than 2 distinct
  // (coincident-collapsed) spine points => nothing is rendered. The element
  // count guard above (ns<2) does not catch a spine of repeated coincident
  // points, which has no defined SCP plane. Two distinct points exist iff some
  // point differs from the first (linear; the spine is untrusted input).
  if (std::none_of(spine.begin() + 1, spine.end(),
                   [&](const SFVec3f &p) { return !coincident3(p, spine[0]); }))
    return;

  // SF-or-MF clamp-to-last picker.
  const auto pickScale = [&](int i) -> SFVec2f {
    if (scale.empty())
      return SFVec2f{1.0f, 1.0f};
    return scale[i < static_cast<int>(scale.size())
                     ? i
                     : static_cast<int>(scale.size()) - 1];
  };
  const auto pickOrient = [&](int i) -> SFRotation {
    if (orientation.empty())
      return SFRotation{0.0f, 0.0f, 1.0f, 0.0f};
    return orientation[i < static_cast<int>(orientation.size())
                           ? i
                           : static_cast<int>(orientation.size()) - 1];
  };

  // Build the per-section SCP frame (Y tangent, Z plane-normal, X = YxZ) over
  // the spine with coincident consecutive points merged (§13.3.5.4.4: each of
  // them gets the one SCP of the merged point).
  std::vector<int> owner(ns);
  std::vector<SFVec3f> uniq;
  uniq.reserve(ns);
  for (int i = 0; i < ns; ++i) {
    if (uniq.empty() || !coincident3(spine[i], uniq.back()))
      uniq.push_back(spine[i]);
    owner[i] = static_cast<int>(uniq.size()) - 1;
  }
  const int nu = static_cast<int>(uniq.size());
  const bool uniqClosed = nu >= 3 && coincident3(uniq[0], uniq[nu - 1]);
  std::vector<SFVec3f> fX(nu), fY(nu), fZ(nu);
  SFVec3f prevY{0, 1, 0}, prevZ{0, 0, 1};
  bool haveY = false, haveZ = false;

  // Tangent (Y) at merged point i.
  const auto tangentAt = [&](int i) -> SFVec3d {
    if (i == 0 || i == nu - 1) {
      if (uniqClosed)
        return sub3(uniq[1], uniq[nu - 2]);
      return i == 0 ? sub3(uniq[1], uniq[0])
                    : sub3(uniq[nu - 1], uniq[nu - 2]);
    }
    return sub3(uniq[i + 1], uniq[i - 1]);
  };

  // First pass: tangents (Y). Degenerate => inherit previous.
  for (int i = 0; i < nu; ++i) {
    const SFVec3d t = tangentAt(i);
    const double l = length3(t);
    if (l <= spineNoise) {
      fY[i] = haveY ? prevY : SFVec3f{0, 1, 0};
    } else {
      fY[i] = unit3(t, l);
      prevY = fY[i];
      haveY = true;
    }
  }
  // Second pass: plane-normal Z. For an interior point the normal of the plane
  // through (prev,this,next); the ends of an open spine take the adjacent
  // interior Z; a collinear plane inherits the previous Z (the first defined
  // one before it). A Z opposing the previous one is flipped (§13.3.5.3 step 7).
  // Points on a line that floats cannot represent exactly are collinear: the
  // normal rounding leaves there points anywhere around the spine.
  for (int i = 0; i < nu; ++i) {
    SFVec3d z{0, 0, 0};
    double l = 0, collinear = 0;
    if ((i > 0 && i < nu - 1) || uniqClosed) {
      const bool interior = i > 0 && i < nu - 1;
      const SFVec3f &here = interior ? uniq[i] : uniq[0];
      const SFVec3d a = sub3(interior ? uniq[i + 1] : uniq[1], here);
      const SFVec3d b = sub3(interior ? uniq[i - 1] : uniq[nu - 2], here);
      z = {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
      l = length3(z);
      const double la = length3(a), lb = length3(b);
      collinear = std::max(2 * spineNoise * (la + lb), 1e-6 * la * lb);
    }
    if (l <= collinear) {
      fZ[i] = haveZ ? prevZ : SFVec3f{0, 0, 0}; // resolve below if never seen.
    } else {
      SFVec3f zn = unit3(z, l);
      if (haveZ && vec3::dot(zn, prevZ) < 0.0f)
        zn = SFVec3f{-zn.x, -zn.y, -zn.z}; // keep frame from inverting.
      fZ[i] = zn;
      prevZ = zn;
      haveZ = true;
    }
  }
  if (!haveZ) {
    // §13.3.5.4.3: a wholly collinear spine uses, at every point, the rotation
    // taking +Y to the first segment (180 degrees about Z when that points
    // along -Y).
    const SFVec3d first = sub3(uniq[1], uniq[0]);
    const SFVec3f d = unit3(first, length3(first));
    SFVec3f x{1, 0, 0}, z{0, 0, 1};
    const SFVec3f axis = vec3::cross(SFVec3f{0, 1, 0}, d);
    if (vec3::length(axis) < eps) {
      if (d.y < 0.0f)
        x = SFVec3f{-1, 0, 0};
    } else {
      const float angle = std::acos(std::clamp(d.y, -1.0f, 1.0f));
      x = rotateAxisAngle(x, axis, angle);
      z = rotateAxisAngle(z, axis, angle);
    }
    for (int i = 0; i < nu; ++i) {
      fX[i] = x;
      fY[i] = d;
      fZ[i] = z;
    }
  } else {
    // Backfill the leading collinear points with the first defined Z.
    SFVec3f fill{0, 0, 1};
    for (int i = 0; i < nu; ++i)
      if (vec3::length(fZ[i]) >= eps) {
        fill = fZ[i];
        break;
      }
    for (int i = 0; i < nu; ++i)
      if (vec3::length(fZ[i]) < eps)
        fZ[i] = fill;
    if (uniqClosed) { // the first and last points share one SCP.
      fY[nu - 1] = fY[0];
      fZ[nu - 1] = fZ[0];
    }
    // X = Y x Z (re-orthogonalize so the frame stays right-handed even when
    // the raw spine-plane Z is not exactly perpendicular to the tangent Y).
    for (int i = 0; i < nu; ++i) {
      SFVec3f x = vec3::cross(fY[i], fZ[i]);
      float l = vec3::length(x);
      if (l < eps) { // Y and Z parallel — rebuild an arbitrary perpendicular.
        const SFVec3f &y = fY[i];
        SFVec3f ref =
            (std::fabs(y.y) < 0.9f) ? SFVec3f{0, 1, 0} : SFVec3f{1, 0, 0};
        x = vec3::cross(y, ref);
        l = vec3::length(x);
      }
      fX[i] = (l > eps) ? SFVec3f{x.x / l, x.y / l, x.z / l} : SFVec3f{1, 0, 0};
      // Re-derive Z = X x Y to guarantee orthonormality.
      SFVec3f z = vec3::cross(fX[i], fY[i]);
      float lz = vec3::length(z);
      fZ[i] = (lz > eps) ? SFVec3f{z.x / lz, z.y / lz, z.z / lz} : fZ[i];
    }
  }
  std::vector<SFVec3f> axX(ns), axY(ns), axZ(ns);
  for (int i = 0; i < ns; ++i) {
    axX[i] = fX[owner[i]];
    axY[i] = fY[owner[i]];
    axZ[i] = fZ[owner[i]];
  }
  // Place every (section, crossSection vertex) into world-local space.
  // vertex[i*nc + k] = the position of cross-section vertex k at spine point i.
  std::vector<SFVec3f> verts(static_cast<std::size_t>(ns) * nc);
  for (int i = 0; i < ns; ++i) {
    const SFVec2f sc = pickScale(i);
    const SFRotation rot = pickOrient(i);
    const SFVec3f rax{rot.x, rot.y, rot.z};
    for (int k = 0; k < nc; ++k) {
      const SFVec2f &cv = crossSection[k];
      // Scale in the Y=0 plane, rotate by the orientation relative to the SCP
      // (§13.3.5.3: a (0 1 0) rotation twists about the spine), then map into
      // the SCP: X -> SCPxAxis, Y -> SCPyAxis, Z -> SCPzAxis.
      const SFVec3f r =
          rotateAxisAngle(SFVec3f{cv.x * sc.x, 0.0f, cv.y * sc.y}, rax, rot.angle);
      const SFVec3f local{axX[i].x * r.x + axY[i].x * r.y + axZ[i].x * r.z,
                          axX[i].y * r.x + axY[i].y * r.y + axZ[i].y * r.z,
                          axX[i].z * r.x + axY[i].z * r.y + axZ[i].z * r.z};
      verts[static_cast<std::size_t>(i) * nc + k] = SFVec3f{
          local.x + spine[i].x, local.y + spine[i].y, local.z + spine[i].z};
    }
  }

  // default (implicit) texture-coordinate parameterization.
  // ISO/IEC 19775-1 (Extrusion, texCoord NULL — Extrusion has no authored
  // TextureCoordinate field, so this is the only mapping):
  //   * side walls: S runs around the cross-section by accumulated chord length
  //       sParam[k] = (sum |crossSection[m]-crossSection[m-1]|, m<=k) /
  //       perimeter;
  //     T runs along the spine by accumulated spine length
  //       tParam[i] = (spine length up to section i) / total spine length.
  //   * begin/end caps: the cross-section's own 2D coordinates normalized to
  //   the
  //     cross-section's 2D bbox -> (s,t) in [0,1] across the cap.
  // Guards a zero-length spine / cross-section to 0 (no div-by-zero).
  // genTexCoords is the dispatcher's "no authored TextureCoordinate" switch
  // (always true for Extrusion); when false (paths that do not need UVs)
  // texcoords stay empty.
  std::vector<float> sParam(
      nc, 0.0f); // per cross-section vertex, around-perimeter.
  std::vector<float> tParam(ns, 0.0f); // per section, along-spine.
  SFVec2f csLo = crossSection[0],
          csHi = crossSection[0]; // cross-section 2D bbox.
  if (genTexCoords) {
    // S: accumulated cross-section chord length, normalized to total perimeter.
    float csAccum = 0.0f;
    for (int k = 1; k < nc; ++k) {
      const float dx = crossSection[k].x - crossSection[k - 1].x;
      const float dy = crossSection[k].y - crossSection[k - 1].y;
      csAccum += std::sqrt(dx * dx + dy * dy);
      sParam[k] = csAccum;
    }
    const float csTotal = csAccum;
    const float invCs = (csTotal > 0.0f) ? 1.0f / csTotal : 0.0f;
    for (int k = 0; k < nc; ++k)
      sParam[k] *= invCs;
    // T: accumulated spine length, normalized to total spine length.
    float spAccum = 0.0f;
    for (int i = 1; i < ns; ++i) {
      spAccum += vec3::length(vec3::sub(spine[i], spine[i - 1]));
      tParam[i] = spAccum;
    }
    const float spTotal = spAccum;
    const float invSp = (spTotal > 0.0f) ? 1.0f / spTotal : 0.0f;
    for (int i = 0; i < ns; ++i)
      tParam[i] *= invSp;
    // Cross-section 2D bbox for the cap mapping.
    for (int k = 0; k < nc; ++k) {
      csLo.x = std::min(csLo.x, crossSection[k].x);
      csLo.y = std::min(csLo.y, crossSection[k].y);
      csHi.x = std::max(csHi.x, crossSection[k].x);
      csHi.y = std::max(csHi.y, crossSection[k].y);
    }
  }
  const float csSizeX = csHi.x - csLo.x, csSizeY = csHi.y - csLo.y;
  // Cap mapping per ISO/IEC 19775-1 (Extrusion): the cross-section is uniformly
  // scaled so the larger dimension (X or Z) ranges 0..1 — aspect-preserved, not
  // a per-axis stretch. The smaller axis then ranges 0..(smaller/larger).
  const float csMax = (std::max)(csSizeX, csSizeY);
  const float invCs = (csMax > 0.0f) ? 1.0f / csMax : 0.0f;
  // Side-wall UV for the corner at (section i, cross-section vertex k).
  const auto sideUv = [&](int i, int k) -> SFVec2f {
    return SFVec2f{sParam[k], tParam[i]};
  };
  const auto capUv = [&](int k) -> SFVec2f {
    return SFVec2f{(crossSection[k].x - csLo.x) * invCs,
                   (crossSection[k].y - csLo.y) * invCs};
  };

  const int capCount = csClosed ? nc - 1 : nc; // skip duplicate closing vertex.
  std::vector<std::array<int, 3>> capTriangles;
  if (!convex && capCount >= 3) {
    std::vector<SFVec3f> capPoints;
    capPoints.reserve(capCount);
    for (int k = 0; k < capCount; ++k)
      capPoints.push_back({crossSection[k].x, 0, crossSection[k].y});
    // §13.3.5.6 / §11.2.3: a concave cap still covers only its polygon.
    capTriangles = earClipPolygon(capPoints);
  } else {
    for (int k = 1; k + 1 < capCount; ++k)
      capTriangles.push_back({0, k, k + 1});
  }

  const std::size_t sideCorners = static_cast<std::size_t>(ns - 1) * (nc - 1) * 6;
  const std::size_t corners = sideCorners + capTriangles.size() * 3 * (beginCap + endCap);
  reserveLatticeCorners(m, corners);
  if (genTexCoords)
    m.texcoords.reserve(m.texcoords.size() + corners);

  const auto lid = [&](int i, int k) {
    return static_cast<std::uint32_t>(i * nc + k);
  };
  // Emit a flat-normal triangle (a,b,c), retaining the lattice id of each
  // source (section,crossSectionVertex) and, when genTexCoords, the per-corner
  // UV (ua,ub,uc) parallel to positions. As for the other generated geometry,
  // ccw=FALSE keeps the vertex order (MeshData::ccw tells the renderer which
  // winding is front) and reverses the generated normal (§13.3.5).
  const auto emit = [&](std::uint32_t la, std::uint32_t lb, std::uint32_t lc,
                        const SFVec3d &area, SFVec2f ua, SFVec2f ub, SFVec2f uc) {
    const SFVec3f &a = verts[la], &b = verts[lb], &c = verts[lc];
    auto base = static_cast<std::uint32_t>(m.positions.size());
    m.positions.push_back(a);
    m.positions.push_back(b);
    m.positions.push_back(c);
    m.indices.push_back(base);
    m.indices.push_back(base + 1);
    m.indices.push_back(base + 2);
    m.latticeIndex.push_back(la);
    m.latticeIndex.push_back(lb);
    m.latticeIndex.push_back(lc);
    // The side split already computed this triangle's area vector. Its
    // magnitude serves both the normal and the near-collinearity test.
    const double len = std::hypot(area.x, area.y, area.z);
    const double edge = std::max({double(vec3::length(vec3::sub(b, a))),
                                  double(vec3::length(vec3::sub(c, b))),
                                  double(vec3::length(vec3::sub(a, c)))});
    const bool degenerate = len == 0 || len <= 1e-6 * edge * edge;
    SFVec3f n = degenerate ? SFVec3f{} : SFVec3f{float(area.x / len), float(area.y / len),
                                                  float(area.z / len)};
    if (!ccw)
      n = SFVec3f{-n.x, -n.y, -n.z};
    m.normals.push_back(n);
    m.normals.push_back(n);
    m.normals.push_back(n);
    if (genTexCoords) {
      m.texcoords.push_back(ua);
      m.texcoords.push_back(ub);
      m.texcoords.push_back(uc);
    }
  };

  const std::size_t firstCorner = m.normals.size();
  // Side walls: quad band between section i and i+1, vertex k and k+1.
  // CCW-as-authored quad (k,i)-(k+1,i)-(k+1,i+1)-(k,i+1) split into two
  // tris. Each corner's UV is the side parameterization at its (section,
  // csVertex).
  // A concave quad (a twist between coincident spine points makes one) is
  // split along its other diagonal, the one inside it: of the two splits the
  // one whose worse triangle faces the quad's normal more is taken.
  const auto along = [](const SFVec3d &t, const SFVec3d &n) {
    return t.x * n.x + t.y * n.y + t.z * n.z;
  };
  for (int i = 0; i + 1 < ns; ++i)
    for (int k = 0; k + 1 < nc; ++k) {
      const auto la = lid(i, k), lb = lid(i, k + 1);
      const auto lc = lid(i + 1, k + 1), ld = lid(i + 1, k);
      const SFVec3f &a = verts[la], &b = verts[lb], &c = verts[lc], &d = verts[ld];
      const SFVec3d abc = triangleAreaVector(a, b, c),
                    acd = triangleAreaVector(a, c, d),
                    abd = triangleAreaVector(a, b, d),
                    bcd = triangleAreaVector(b, c, d);
      const SFVec3d quad{abc.x + acd.x, abc.y + acd.y, abc.z + acd.z};
      const double first = std::min(along(abc, quad), along(acd, quad));
      const double second = std::min(along(abd, quad), along(bcd, quad));
      if (first >= second) {
        emit(la, lb, lc, abc, sideUv(i, k), sideUv(i, k + 1),
             sideUv(i + 1, k + 1));
        emit(la, lc, ld, acd, sideUv(i, k), sideUv(i + 1, k + 1),
             sideUv(i + 1, k));
      } else {
        emit(la, lb, ld, abd, sideUv(i, k), sideUv(i, k + 1),
             sideUv(i + 1, k));
        emit(lb, lc, ld, bcd, sideUv(i, k + 1),
             sideUv(i + 1, k + 1), sideUv(i + 1, k));
      }
    }

  // Caps: fan over the closed cross-section at the first/last spine point.
  // - The cap winding is the spec's: beginCap faces -Y (toward the spine
  // start), endCap faces +Y. We fan v0,vk,vk+1 over the cross-section; ccw=FALSE
  // flips the normal in emit(). beginCap uses reversed order so its outward face opposes
  // endCap. Cap UVs use the cross-section's own 2D coords normalized to the
  // bbox.
  const auto emitCap = [&](int section, int a, int b, int c) {
    const auto la = lid(section, a), lb = lid(section, b), lc = lid(section, c);
    emit(la, lb, lc, triangleAreaVector(verts[la], verts[lb], verts[lc]),
         capUv(a), capUv(b), capUv(c));
  };
  if (beginCap)
    for (const auto &tri : capTriangles)
      emitCap(0, tri[0], tri[2], tri[1]);
  const std::size_t endCapStart = m.normals.size();
  if (endCap)
    for (const auto &tri : capTriangles)
      emitCap(ns - 1, tri[0], tri[1], tri[2]);

  // creaseAngle smoothing over the sides (§11.2.3): faces sharing a vertex
  // position are adjacent, so the seam of a closed crossSection or spine is
  // smoothed like any other edge. A planar quadrilateral counts once. Cap
  // corners keep their cap's normal, along the SCP's Y axis (§13.3.5.6).
  // creaseAngle==0 => flat output.
  if (creaseAngle > 0.0f) {
    const std::size_t n = m.normals.size();
    std::vector<std::uint32_t> key(n), face(n / 3);
    // Vertices at one position share a key. Sorting the bits also orders NaN;
    // adding zero gives both zeros the same bits.
    const auto bits = [](float f) { return std::bit_cast<std::uint32_t>(f + 0.0f); };
    std::vector<std::array<std::uint32_t, 4>> byPosition(verts.size());
    for (std::size_t v = 0; v < verts.size(); ++v)
      byPosition[v] = {bits(verts[v].x), bits(verts[v].y), bits(verts[v].z),
                       static_cast<std::uint32_t>(v)};
    std::sort(byPosition.begin(), byPosition.end());
    std::vector<std::uint32_t> vertexKey(verts.size());
    std::uint32_t next = 0;
    for (std::size_t v = 0; v < byPosition.size(); ++v) {
      if (v == 0 || !std::equal(byPosition[v].begin(), byPosition[v].begin() + 3,
                                byPosition[v - 1].begin()))
        ++next;
      vertexKey[byPosition[v][3]] = next - 1;
    }
    for (std::size_t c = 0; c < n; ++c) {
      const bool side = c >= firstCorner && c < firstCorner + sideCorners;
      if (!side) {
        key[c] = next++;
        continue;
      }
      // The last vertex of a closed crossSection is its first.
      auto la = m.latticeIndex[c];
      if (csClosed && la % nc == static_cast<std::uint32_t>(nc - 1))
        la -= nc - 1;
      key[c] = vertexKey[la];
    }
    for (std::size_t t = 0; t < n / 3; ++t) {
      const std::size_t c = t * 3;
      if (c >= firstCorner && c < firstCorner + sideCorners) {
        // The quad's two triangles are one face when they are coplanar.
        const std::size_t q = (c - firstCorner) / 6;
        const bool second = (c - firstCorner) % 6 == 3;
        const bool planar =
            vec3::dot(m.normals[firstCorner + q * 6], m.normals[firstCorner + q * 6 + 3]) >
            1.0f - 1e-6f;
        face[t] = static_cast<std::uint32_t>(2 * q + (second && !planar ? 1 : 0));
      } else {
        // Every triangle of one cap is one face.
        const std::size_t base = 2 * static_cast<std::size_t>(ns - 1) * static_cast<std::size_t>(nc - 1);
        face[t] = static_cast<std::uint32_t>(
            c < firstCorner ? base + t : base + n / 3 + (c < endCapStart ? 0 : 1));
      }
    }
    creaseSmoothNormals(m, key, creaseAngle, &face);
  }
  m.hasNormals = !m.normals.empty();
}

bool Builder::buildExtrusion() {
  // Extrusion — no coord node; swept solid. Dispatched before the coord
  // guard. Reads crossSection/spine/orientation/scale/beginCap/endCap/ccw,
  // builds the Spine-aligned Cross-section frame and emits side walls + caps in
  // Source lattice indices retain adjacency for crease-angle smoothing.
  if (t == "Extrusion") {
    // X3D spec defaults: crossSection = unit square (closed), spine =
    // origin+up. The generated binding carries these full multi-point
    // defaults, so an unauthored field already arrives complete.
    // An authored degenerate crossSection or spine (empty or
    // one point) is left as-is so tessellateExtrusion's ns>=2/nc>=2
    // guard culls it (the documented
    // "< 2 spine points => empty" contract).
    const std::vector<SFVec2f> crossSection =
        geombounds::getField<std::vector<SFVec2f>>(*geom, "crossSection", {});
    const std::vector<SFVec3f> spine =
        geombounds::getField<std::vector<SFVec3f>>(*geom, "spine", {});
    const auto orientation =
        geombounds::getField<std::vector<SFRotation>>(*geom, "orientation", {});
    const auto scale =
        geombounds::getField<std::vector<SFVec2f>>(*geom, "scale", {});
    const bool beginCap = geombounds::getField<SFBool>(*geom, "beginCap", true);
    const bool endCap = geombounds::getField<SFBool>(*geom, "endCap", true);
    const bool convex = geombounds::getField<SFBool>(*geom, "convex", true);
    const float crease =
        geombounds::getField<float>(*geom, "creaseAngle", 0.0f);
    // default (implicit) texcoords: Extrusion has no authored
    // TextureCoordinate field (texcoords are implicit-only per the spec), so we
    // always generate the normative side-wall (S around the cross-section by
    // accumulated chord length, T along the spine by accumulated length) + cap
    // (cross-section coords normalized to the cross-section bbox)
    // parameterization, emitted parallel to positions inside
    // tessellateExtrusion.
    tessellateExtrusion(mesh, crossSection, spine, orientation, scale, beginCap,
                        endCap, convex, mesh.ccw, crease, /*genTexCoords=*/true);
    mesh.hasNormals = !mesh.normals.empty();
    return true;
  }
  return false;
}

} // namespace x3d::runtime::extract::mesh_detail
