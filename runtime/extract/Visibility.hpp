#ifndef X3D_RUNTIME_EXTRACT_VISIBILITY_HPP
#define X3D_RUNTIME_EXTRACT_VISIBILITY_HPP

#include "Aabb.hpp"
#include "RenderPlacement.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <unordered_map>

namespace x3d::runtime::extract {

// Only immutable feed meshes can share bounds. Temporary meshes for particles
// and skins may reuse the same address during a frame.
class MeshBounds {
public:
  Aabb get(const RenderItem &item, const MeshData &mesh) {
    if (&mesh != item.mesh.get()) return compute(mesh);
    auto [it, inserted] = local_.try_emplace(&mesh);
    if (inserted) it->second = compute(mesh);
    return it->second;
  }

  static Aabb compute(const MeshData &mesh) {
    Aabb box;
    for (const auto &p : mesh.positions) {
      if (!(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z))) return {};
      box.expand(p);
    }
    return box;
  }

private:
  std::unordered_map<const MeshData *, Aabb> local_;
};

// Gribb-Hartmann row combinations for -w <= x,y <= w and 0 <= z <= w.
// Keep the unsigned term sums for rounding bounds when rows nearly cancel.
struct ClipPlaneEquation {
  std::array<double, 4> coefficient{}, scale{};

  bool outside(const Aabb &box) const {
    if (box.empty) return false;
    const float lo[]{box.min.x, box.min.y, box.min.z, 1};
    const float hi[]{box.max.x, box.max.y, box.max.z, 1};
    double maximum = 0, magnitude = 0;
    for (int i = 0; i < 4; ++i) {
      maximum += coefficient[i] * (coefficient[i] < 0 ? lo[i] : hi[i]);
      magnitude += scale[i] * std::max(std::abs(lo[i]), std::abs(hi[i]));
    }
    return reject(maximum, magnitude);
  }

  // Combine independent comparisons without a branch so a whole block can
  // use packed comparisons, including the overflow guard.
  static unsigned reject(double maximum, double magnitude) {
    constexpr double tolerance = 32 * std::numeric_limits<float>::epsilon();
    return unsigned(magnitude < std::numeric_limits<float>::max() / 4) &
           unsigned(maximum < -tolerance * std::max(1.0, magnitude));
  }
};

inline ClipPlaneEquation pullPlane(const Mat4 &matrix, std::array<double, 4> plane) {
  ClipPlaneEquation result;
  for (int col = 0; col < 4; ++col)
    for (int row = 0; row < 4; ++row) {
      const double term = matrix.m[4 * col + row] * plane[row];
      result.coefficient[col] += term;
      result.scale[col] += std::abs(term);
    }
  return result;
}

struct Frustum {
  std::array<ClipPlaneEquation, 6> planes;
  unsigned count = 0;

  explicit Frustum(const Mat4 &matrix, double sideX = 1, double sideY = 1, bool glDepth = false) {
    for (float v : matrix.m) if (!std::isfinite(v)) return;
    auto add = [&](int row, double sign, double w) {
      auto &p = planes[count];
      for (int i = 0; i < 4; ++i) {
        const double a = sign * matrix.m[4 * i + row], b = w * matrix.m[4 * i + 3];
        p.coefficient[i] = a + b;
        p.scale[i] = std::abs(a) + std::abs(b);
      }
      const auto &c = p.coefficient;
      // Infinite perspective has a constant, always satisfied depth inequality.
      if (c[0] || c[1] || c[2]) ++count;
    };
    add(2, 1, glDepth ? 1 : 0);
    add(2, -1, 1);
    add(0, 1, sideX);
    add(0, -1, sideX);
    add(1, 1, sideY);
    add(1, -1, sideY);
  }

  bool visible(const Aabb &box) const {
    for (unsigned i = 0; i < count; ++i)
      if (planes[i].outside(box)) return false;
    return true;
  }
};

} // namespace x3d::runtime::extract
#endif
