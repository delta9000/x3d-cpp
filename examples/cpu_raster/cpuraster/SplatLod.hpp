// SplatLod.hpp — deterministic local moment hierarchy and view-dependent cut
// for the example renderer. The WebGPU equivalent is in splats.js (ADR-0117).
#ifndef X3D_CPURASTER_SPLAT_LOD_HPP
#define X3D_CPURASTER_SPLAT_LOD_HPP

#include "SceneExtractor.hpp"
#include "glsl.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x3d::cpuraster {
namespace splat_detail {
namespace ex = runtime::extract;
using glsl::vec3;
using Covariance = std::array<float, 6>; // xx, xy, xz, yy, yz, zz

struct Kernel {
  Covariance covariance;
  float opacity;
};

// ADR-0116 capture filter. Apply once, at leaves, before moment matching.
inline Kernel smoothKernel(const ex::SplatData &data, std::size_t i) {
  const vec3 s = data.scales[i];
  const float pitch = std::min({s.x, s.y, s.z});
  const float variance = 0.2f * pitch * pitch;
  const vec3 smooth{std::sqrt(s.x * s.x + variance), std::sqrt(s.y * s.y + variance),
                    std::sqrt(s.z * s.z + variance)};
  float opacity = data.opacities[i];
  if (pitch > 0)
    opacity *= (s.x / smooth.x) * (s.y / smooth.y) * (s.z / smooth.z);
  return {ex::splatCovariance(smooth.toSF(), data.rotations[i]), opacity};
}

// Root sum of squared areas in three orthogonal projections (up to pi).
// Unlike volume this also gives a flat, rank-two Gaussian positive mass.
inline double area(const Covariance &c) {
  const double x = c[0], y = c[3], z = c[5];
  const auto sq = [](double v) { return v*v; };
  return std::sqrt(std::max(0.0, x*y + x*z + y*z - sq(c[1]) - sq(c[2]) - sq(c[4])));
}

using Index = std::uint32_t;

inline Index spreadBits(Index v) {
  v = (v | (v << 16)) & 0x030000ff;
  v = (v | (v << 8)) & 0x0300f00f;
  v = (v | (v << 4)) & 0x030c30c3;
  return (v | (v << 2)) & 0x09249249;
}

struct Parent {
  vec3 centre;
  Kernel kernel;
  Index left, right, size;
};

struct Hierarchy {
  // Leaves index the original immutable mesh. The split at sorted position
  // k owns index n+k-1. Only the n-1 interior nodes need additional storage.
  ex::MeshRef mesh;
  std::vector<Parent> parents;
  ex::SplatData colours;
  Index root = 0;

  explicit Hierarchy(const ex::MeshRef &source) : mesh(source) {
    const auto &data = *mesh->splats;
    const auto per = data.coefficientsPerSplat();
    if (data.count() > std::numeric_limits<Index>::max() / 2 ||
        data.count() > colours.sh.max_size() / per)
      throw std::length_error("splat hierarchy too large");
    const auto n = static_cast<Index>(data.count());
    if (n <= 1) return;
    vec3 lo = mesh->positions.front(), hi = lo;
    for (vec3 p : mesh->positions)
      for (int j = 0; j < 3; ++j) {
        lo[j] = std::min(lo[j], p[j]);
        hi[j] = std::max(hi[j], p[j]);
      }
    const double extent = std::max({double(hi.x)-lo.x, double(hi.y)-lo.y, double(hi.z)-lo.z});
    std::vector<std::pair<Index, Index>> order(n);
    for (Index i = 0; i < n; ++i) {
      const vec3 p = mesh->positions[i];
      Index key = 0;
      for (int j = 0; j < 3; ++j) {
        const double u = extent > 0 ? (double(p[j])-lo[j])*1024 / extent : 0;
        key |= spreadBits(u > 0 ? static_cast<Index>(std::min(1023.0, u)) : 0) << j;
      }
      order[i] = {key, i};
    }
    std::sort(order.begin(), order.end());
    parents.resize(n-1);
    colours.shDegree = data.shDegree;
    colours.linearColor = data.linearColor;
    colours.sh.resize((n-1)*per);

    struct Moment {
      Index id;
      vec3 centre;
      Covariance cov;
      double mass;
      const core::SFVec3f *sh;
    };
    const auto build = [&](auto &self, Index begin, Index end) -> Moment {
      if (end-begin == 1) {
        const Index i = order[begin].second;
        const auto kernel = smoothKernel(data, i);
        return {i, mesh->positions[i], kernel.covariance, kernel.opacity * area(kernel.covariance),
                data.sh.data() + i*per};
      }
      // At most 30 Morton bits, then balanced splits for coincident cells.
      const Index bit = std::bit_floor(order[begin].first ^ order[end-1].first);
      Index mid = (begin+end)/2;
      if (bit) {
        const auto split = std::partition_point(order.begin()+begin, order.begin()+end,
                                               [bit](auto pair) { return !(pair.first & bit); });
        mid = static_cast<Index>(split-order.begin());
      }
      const auto a = self(self, begin, mid), b = self(self, mid, end);
      const double mass = a.mass + b.mass;
      const double u = mass > 0 ? a.mass/mass : 0.5, v = 1-u;
      auto &p = parents[mid-1];
      p.left = a.id;
      p.right = b.id;
      p.size = end-begin;
      const auto mean = [=](vec3 x, vec3 y) {
        return vec3{float(u*x.x + v*y.x), float(u*x.y + v*y.y), float(u*x.z + v*y.z)};
      };
      p.centre = mean(a.centre, b.centre);
      auto &cov = p.kernel.covariance;
      int k = 0;
      for (int j = 0; j < 3; ++j) {
        const double d = double(a.centre[j]) - b.centre[j];
        for (int l = j; l < 3; ++l, ++k)
          cov[k] = float(u*a.cov[k] + v*b.cov[k] + u*v*d*(double(a.centre[l])-b.centre[l]));
      }
      const double projected = area(cov);
      p.kernel.opacity = projected > 0 ? float(mass/projected) : 0;
      auto *sh = colours.sh.data() + (mid-1)*per;
      for (std::size_t j = 0; j < per; ++j) sh[j] = mean(a.sh[j], b.sh[j]).toSF();
      return {n+mid-1, p.centre, cov, mass, sh};
    };
    root = build(build, 0, n).id;
  }

  // Full snapshots republish immutable meshes even when no field changed.
  bool matches(const ex::MeshRef &source) const {
    if (source == mesh) return true;
    const auto &a = *source->splats, &b = *mesh->splats;
    return a.shDegree == b.shDegree && a.linearColor == b.linearColor &&
           source->positions == mesh->positions && a.opacities == b.opacities &&
           a.scales == b.scales && a.rotations == b.rotations && a.sh == b.sh;
  }
};

inline std::size_t splitBudget(std::size_t budget, std::size_t count, std::size_t left) {
  const auto share = static_cast<std::size_t>(double(budget)*left/count + 0.5);
  return std::clamp(share, std::size_t{1}, budget-1);
}

// Diameter along the major axis at one standard deviation, before the
// pixel filter. Project the merged covariance, including placement scale.
inline bool small(const Parent &p, const runtime::Mat4 &mv, const runtime::Mat4 &proj,
                  double width, double height, double pixels) {
  const auto t = mv.transformPoint(p.centre.toSF());
  const double w = proj.m[11]*t.z + proj.m[15];
  if (!(w > 1e-6)) return false;
  const double fx = proj.m[0]*width*0.5, fy = proj.m[5]*height*0.5;
  const double dw = -proj.m[11]/(w*w);
  using Row = std::array<double, 3>;
  Row x, y;
  for (int j = 0; j < 3; ++j) {
    x[j] = fx/w*mv.m[4*j] + fx*t.x*dw*mv.m[4*j+2];
    y[j] = fy/w*mv.m[4*j+1] + fy*t.y*dw*mv.m[4*j+2];
  }
  const auto &c = p.kernel.covariance;
  const auto product = [&](const Row &a, const Row &b) {
    return a[0]*(c[0]*b[0]+c[1]*b[1]+c[2]*b[2]) + a[1]*(c[1]*b[0]+c[3]*b[1]+c[4]*b[2]) +
           a[2]*(c[2]*b[0]+c[4]*b[1]+c[5]*b[2]);
  };
  const double xx = product(x, x), xy = product(x, y), yy = product(y, y);
  return 2*(xx + yy + std::sqrt((xx-yy)*(xx-yy) + 4*xy*xy)) <= pixels*pixels;
}

inline std::vector<Index> cut(const Hierarchy &tree, const runtime::Mat4 &mv, const runtime::Mat4 &proj,
                              float w, float h, double pixels, std::size_t budget) {
  const auto n = tree.mesh->splats->count();
  std::vector<Index> ids;
  const auto visit = [&](auto &self, Index i, std::size_t limit) -> void {
    if (i < n || limit == 1 || small(tree.parents[i-n], mv, proj, w, h, pixels)) {
      ids.push_back(i);
      return;
    }
    const auto &p = tree.parents[i-n];
    const auto left = splitBudget(limit, p.size, p.left < n ? 1 : tree.parents[p.left-n].size);
    self(self, p.left, left);
    self(self, p.right, limit-left);
  };
  if (budget && n) visit(visit, tree.root, std::min(n, budget));
  return ids;
}
} // namespace splat_detail

// A scoped CPU renderer option. The CLI keeps one hierarchy per node across
// animation frames, shared by all placements and offscreen views.
class SplatLod {
  struct Cached {
    splat_detail::Hierarchy tree;
    bool used = true;
  };
  std::unordered_map<const void *, Cached> cache_;
  inline static thread_local SplatLod *active_ = nullptr;
  SplatLod *previous_;

public:
  const double pixels;
  const std::size_t budget;
  std::size_t selected = 0;

  explicit SplatLod(double threshold, std::size_t limit = std::numeric_limits<std::size_t>::max())
      : previous_(active_), pixels(threshold), budget(limit) {
    active_ = this;
  }
  SplatLod(const SplatLod &) = delete;
  SplatLod &operator=(const SplatLod &) = delete;
  ~SplatLod() { active_ = previous_; }
  static SplatLod *active() { return active_; }

  void beginFrame() {
    selected = 0;
    std::erase_if(cache_, [](const auto &it) { return !it.second.used; });
    for (auto &[key, entry] : cache_) entry.used = false;
  }

  const splat_detail::Hierarchy &hierarchy(const runtime::extract::RenderItem &item) {
    const void *key = item.geometry.node;
    if (!key) key = item.mesh.get();
    auto it = cache_.find(key);
    if (it == cache_.end())
      it = cache_.emplace(key, Cached{splat_detail::Hierarchy(item.mesh)}).first;
    auto &entry = it->second;
    if (!entry.tree.matches(item.mesh)) entry.tree = splat_detail::Hierarchy(item.mesh);
    else entry.tree.mesh = item.mesh;
    entry.used = true;
    return entry.tree;
  }
};

} // namespace x3d::cpuraster
#endif // X3D_CPURASTER_SPLAT_LOD_HPP
