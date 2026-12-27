#pragma once
#include "RenderItem.hpp"
#include <algorithm>
#include <cmath>
#include <vector>

namespace normalmap {
using x3d::runtime::extract::MeshData;
using x3d::core::SFVec3f;
using x3d::core::SFVec4f;
struct Axis {
  float x, y, z;
};
struct Frame {
  Axis tangent, companion;
};

inline Axis scale(double x, double y, double z) {
  const double n = std::max({std::abs(x), std::abs(y), std::abs(z)});
  if (!(n > 0) || !std::isfinite(n))
    return {};
  return {float(x / n), float(y / n), float(z / n)};
}

// Rebuild only the two local axes from posed geometry. Their cross product
// has the orientation of the original triangle times the UV determinant.
inline Frame basis(SFVec3f p, SFVec3f q, SFVec3f r, SFVec4f coeff) {
  if (!coeff.z)
    return {};
  const double x = double(q.x) - p.x, y = double(q.y) - p.y,
               z = double(q.z) - p.z;
  const double u = double(r.x) - p.x, v = double(r.y) - p.y,
               w = double(r.z) - p.z;
  auto t = scale(x * coeff.x + u * coeff.y, y * coeff.x + v * coeff.y,
                 z * coeff.x + w * coeff.y);
  auto n = scale(y * w - z * v, z * u - x * w, x * v - y * u);
  auto b = scale(coeff.z * (n.y * t.z - n.z * t.y),
                 coeff.z * (n.z * t.x - n.x * t.z),
                 coeff.z * (n.x * t.y - n.y * t.x));
  return {t, b};
}

inline std::vector<Frame> frames(const MeshData &mesh,
                                 const std::vector<SFVec4f> &coefficients) {
  if (coefficients.size() * 3 != mesh.indices.size())
    return {};
  std::vector<Frame> out;
  out.reserve(coefficients.size());
  const auto &p = mesh.positions;
  for (size_t i = 0; i < mesh.indices.size(); i += 3) {
    const auto a = mesh.indices[i], b = mesh.indices[i + 1],
               c = mesh.indices[i + 2];
    if (std::max({a, b, c}) >= p.size())
      return {};
    out.push_back(basis(p[a], p[b], p[c], coefficients[i / 3]));
  }
  return out;
}
} // namespace normalmap
