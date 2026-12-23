// GeoNodes.hpp — reads Geospatial node fields into the GeoFrame conversions
// (ISO/IEC 19775-1 §25, ADR-0053).
//
// Every node that carries geographic coordinates (GeoCoordinate,
// GeoElevationGrid, GeoLocation, GeoTransform, GeoViewpoint,
// GeoPositionInterpolator, GeoProximitySensor, GeoTouchSensor, GeoLOD,
// GeoOrigin) has a `geoSystem` MFString and, except GeoOrigin, an optional
// `geoOrigin` SFNode. These helpers turn one of that node's authored
// coordinates into the float X3D world (relative to its GeoOrigin), so every
// consumer — mesh building, bounds, transforms, the camera, sensors — converts
// the same way.
#ifndef X3D_RUNTIME_SCENE_GEO_NODES_HPP
#define X3D_RUNTIME_SCENE_GEO_NODES_HPP

#include "GeoFrame.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include <any>
#include <memory>
#include <string>
#include <vector>

namespace x3d::runtime::geo {

using x3d::nodes::X3DNode;

template <class T> T fieldOf(const X3DNode &n, const char *name, T fallback) {
  for (const auto &f : n.fields())
    if (f.x3dName == name && f.get) {
      const std::any value = f.get(n);
      if (auto typed = std::any_cast<T>(&value)) return *typed;
      break;
    }
  return fallback;
}

/// The node's parsed `geoSystem` (default [ "GD", "WE" ]).
inline GeoSystem systemOf(const X3DNode &n) {
  return parseGeoSystem(
      fieldOf<std::vector<std::string>>(n, "geoSystem", {}));
}

/// The frame of the node's `geoOrigin` (§25.3.6). Without one — or if its
/// coordinates cannot be converted — the world is geocentric (origin 0, no
/// rotation).
inline OriginFrame originOf(const X3DNode &n, const GeoProjection &p) {
  OriginFrame frame;
  auto o = fieldOf<std::shared_ptr<X3DNode>>(n, "geoOrigin", nullptr);
  if (!o) return frame;
  const SFVec3d coords = fieldOf<SFVec3d>(*o, "geoCoords", SFVec3d{0, 0, 0});
  const bool rotateYUp = fieldOf<bool>(*o, "rotateYUp", false);
  OriginFrame made;
  if (makeOriginFrame(systemOf(*o), coords, rotateYUp, made, p)) frame = made;
  return frame;
}

/// Convert one coordinate authored on `n` into the X3D world. False if the
/// coordinate cannot be converted (e.g. UTM without a zone).
inline bool toWorld(const X3DNode &n, const SFVec3d &coords, SFVec3f &out,
                    const GeoProjection &p) {
  SFVec3d gc;
  if (!toGeocentric(systemOf(n), coords, gc, p)) return false;
  out = originOf(n, p).toWorld(gc);
  return true;
}

/// Convert every coordinate of a list (e.g. GeoCoordinate.point) with one
/// parse of the node's geoSystem/geoOrigin. Unconvertible entries become
/// (0,0,0) and are counted in `failures`.
inline std::vector<SFVec3f> toWorld(const X3DNode &n, const std::vector<SFVec3d> &coords,
                                    std::size_t *failures,
                                    const GeoProjection &p) {
  const GeoSystem sys = systemOf(n);
  const OriginFrame origin = originOf(n, p);
  std::vector<SFVec3f> out;
  out.reserve(coords.size());
  std::size_t bad = 0;
  for (const SFVec3d &c : coords) {
    SFVec3d gc;
    if (toGeocentric(sys, c, gc, p)) out.push_back(origin.toWorld(gc));
    else { out.push_back(SFVec3f{0, 0, 0}); ++bad; }
  }
  if (failures) *failures = bad;
  return out;
}

/// The lattice of a GeoElevationGrid (§25.3.2). Columns advance east/longitude,
/// rows north/latitude. Its fields are read once for all vertices.
class GridLattice {
public:
  GridLattice(const X3DNode &n, const GeoProjection &p)
      : system_(systemOf(n)), origin_(originOf(n, p)), projection_(p),
        corner_(fieldOf<SFVec3d>(n, "geoGridOrigin", {0, 0, 0})),
        xSpacing_(fieldOf<double>(n, "xSpacing", 1.0)), zSpacing_(fieldOf<double>(n, "zSpacing", 1.0)) {}

  SFVec3d coordinate(int i, int j, double elevation) const {
    const double x = static_cast<double>(i) * xSpacing_;
    const double z = static_cast<double>(j) * zSpacing_;
    const bool eastFirst = system_.frame == GeoSystem::Frame::GD ? system_.longitudeFirst
                         : system_.frame != GeoSystem::Frame::UTM || system_.eastingFirst;
    return eastFirst ? SFVec3d{corner_.x + x, corner_.y + z, elevation}
                     : SFVec3d{corner_.x + z, corner_.y + x, elevation};
  }
  bool toWorld(int i, int j, double elevation, SFVec3f &out) const {
    SFVec3d gc;
    if (!toGeocentric(system_, coordinate(i, j, elevation), gc, projection_)) return false;
    out = origin_.toWorld(gc);
    return true;
  }
  bool tangentFrame(int i, int j, double elevation, Mat4 &out) const {
    return geo::tangentFrame(system_, coordinate(i, j, elevation), origin_, out, projection_);
  }

private:
  GeoSystem system_;
  OriginFrame origin_;
  const GeoProjection &projection_;
  SFVec3d corner_;
  double xSpacing_, zSpacing_;
};

/// The world matrix of the local tangent frame at a coordinate authored on
/// `n` (+X east, +Y up, −Z north; §25.3.3): GeoLocation's placement,
/// GeoTransform's geoCenter frame, GeoViewpoint's orientation frame.
inline bool tangentFrameOf(const X3DNode &n, const SFVec3d &coords, Mat4 &out,
                           const GeoProjection &p) {
  return tangentFrame(systemOf(n), coords, originOf(n, p), out, p);
}

/// `local` applied in the tangent frame at a coordinate authored on `n`
/// (GeoTransform, §25.3.10): frame * local * inverse(frame). The offsets cancel
/// in double, so without a GeoOrigin, where the frame lies an earth radius from
/// the world's origin, an identity `local` still moves nothing.
inline bool transformInTangentFrame(const X3DNode &n, const SFVec3d &coords, const Mat4 &local,
                                    Mat4 &out, const GeoProjection &p) {
  const GeoSystem sys = systemOf(n);
  const OriginFrame origin = originOf(n, p);
  double lat, lon, h;
  SFVec3d gc;
  if (!toGeodetic(sys, coords, lat, lon, h, p) ||
      !p.geodeticToGeocentric(sys.ellipsoid, lat, lon, h, gc)) return false;
  const LocalBasis b = localBasis(lat, lon);
  const SFVec3d axes[3] = {origin.rotate(b.east), origin.rotate(b.up), origin.rotate(b.south)};
  const SFVec3d at = origin.toWorldD(gc);
  const auto part = [](const SFVec3d &v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; };
  double linear[3][3] = {};
  for (int row = 0; row < 3; ++row)
    for (int col = 0; col < 3; ++col)
      for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
          linear[row][col] += part(axes[i], row) * (local.m[j * 4 + i] - (i == j)) * part(axes[j], col);
  out = Mat4::identity();
  for (int row = 0; row < 3; ++row) {
    double offset = 0;
    for (int i = 0; i < 3; ++i)
      offset += part(axes[i], row) * local.m[12 + i] - linear[row][i] * part(at, i);
    for (int col = 0; col < 3; ++col)
      out.m[col * 4 + row] = static_cast<float>((row == col) + linear[row][col]);
    out.m[12 + row] = static_cast<float>(offset);
  }
  return true;
}

/// Inverse of toWorld for outputs such as geoCoord_changed / hitGeoCoord_changed.
inline bool fromWorld(const X3DNode &n, const SFVec3f &world, SFVec3d &coords,
                      const GeoProjection &p) {
  const OriginFrame origin = originOf(n, p);
  SFVec3d d{world.x, world.y, world.z};
  if (origin.rotateYUp) {
    // Undo World = basisᵀ·(gc − origin): gc = origin + east·x + up·y + south·z.
    const LocalBasis &b = origin.basis;
    d = SFVec3d{b.east.x * d.x + b.up.x * d.y + b.south.x * d.z,
                b.east.y * d.x + b.up.y * d.y + b.south.y * d.z,
                b.east.z * d.x + b.up.z * d.y + b.south.z * d.z};
  }
  const SFVec3d gc{origin.origin.x + d.x, origin.origin.y + d.y, origin.origin.z + d.z};
  return fromGeocentric(systemOf(n), gc, coords, p);
}

} // namespace x3d::runtime::geo

#endif // X3D_RUNTIME_SCENE_GEO_NODES_HPP
