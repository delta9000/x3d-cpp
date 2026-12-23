#ifndef X3D_CPURASTER_SPLAT_LOD_HPP
#define X3D_CPURASTER_SPLAT_LOD_HPP

#include "SceneExtractor.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <map>
#include <queue>
#include <tuple>

namespace x3d::cpuraster::splat_detail {
namespace ex = runtime::extract;
using Point = core::SFVec3f;

// ADR-0121. Symmetric covariance in row-major order.
using Covariance = std::array<double, 9>;
struct Moment {
  Point p;
  double weight, opacity;
  Covariance c;

  double variance() const { return (c[0] + c[4] + c[8]) / 3; }
  double area() const {
    const double xy = c[0] * c[4] - c[1] * c[1];
    const double yz = c[4] * c[8] - c[5] * c[5];
    const double zx = c[8] * c[0] - c[2] * c[2];
    return std::sqrt(std::max(0., (xy + yz + zx) / 3));
  }
};

inline Covariance covariance(Point s, core::SFVec4f q) {
  const double x = q.x, y = q.y, z = q.z, w = q.w;
  const double r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - w * z),
                       2 * (x * z + w * y),     2 * (x * y + w * z),
                       1 - 2 * (x * x + z * z), 2 * (y * z - w * x),
                       2 * (x * z - w * y),     2 * (y * z + w * x),
                       1 - 2 * (x * x + y * y)};
  Covariance c{};
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      for (int k = 0; k < 3; ++k) {
        const double scale = k == 0 ? s.x : k == 1 ? s.y : s.z;
        c[3 * i + j] += (r[3 * i + k] * scale) * (r[3 * j + k] * scale);
      }
  return c;
}

// Cyclic Jacobi rotations. Accumulate the eigenbasis directly as a quaternion.
inline void principalAxes(Covariance c, Point &scale, core::SFVec4f &rotation) {
  double q[4] = {0, 0, 0, 1};
  for (int sweep = 0; sweep < 6; ++sweep) {
    bool changed = false;
    for (int i = 0; i < 3; ++i) {
      const int j = (i + 1) % 3, k = (i + 2) % 3;
      const double off = c[3 * i + j];
      if (std::abs(off) <= 1e-15 * std::sqrt(std::abs(c[4 * i] * c[4 * j])))
        continue;
      changed = true;
      const double d = (c[4 * i] - c[4 * j]) / (2 * off);
      const double t = (d < 0 ? -1 : 1) / (std::abs(d) + std::sqrt(1 + d * d));
      const double cos = 1 / std::sqrt(1 + t * t), sin = t * cos;
      c[4 * i] += t * off;
      c[4 * j] -= t * off;
      c[3 * i + j] = c[3 * j + i] = 0;
      const double a = c[3 * i + k], b = c[3 * j + k];
      c[3 * i + k] = c[3 * k + i] = cos * a + sin * b;
      c[3 * j + k] = c[3 * k + j] = cos * b - sin * a;
      const double u = std::sqrt((1 + cos) / 2), v = sin / (2 * u);
      const double x = q[i], z = q[k];
      q[i] = u * x + v * q[j];
      q[j] = u * q[j] - v * x;
      q[k] = u * z + v * q[3];
      q[3] = u * q[3] - v * z;
    }
    if (!changed)
      break;
  }
  auto spreadAxis = [&](int i) {
    return float(std::sqrt(std::max(0., c[4 * i])));
  };
  scale = {spreadAxis(0), spreadAxis(1), spreadAxis(2)};
  rotation = {float(q[0]), float(q[1]), float(q[2]), float(q[3])};
}

inline Point average(Point a, Point b, double t) {
  return {float(a.x * (1 - t) + b.x * t), float(a.y * (1 - t) + b.y * t), float(a.z * (1 - t) + b.z * t)};
}

inline unsigned spread(unsigned x) {
  x = (x | x << 16) & 0x030000ff;
  x = (x | x << 8) & 0x0300f00f;
  x = (x | x << 4) & 0x030c30c3;
  return (x | x << 2) & 0x09249249;
}

struct Tree {
  std::vector<Moment> nodes;
  std::vector<std::pair<unsigned, std::size_t>> leaves;
  std::vector<Point> sh;

  const Point *coeff(const ex::SplatData &s, std::size_t i) const {
    const auto per = s.coefficientsPerSplat();
    return i < s.count() ? sh.data() + i * per : s.sh.data() + leaves[i - s.count()].second * per;
  }

  explicit Tree(const ex::MeshData &mesh) {
    const auto &s = *mesh.splats;
    const auto n = s.count(), per = s.coefficientsPerSplat();
    nodes.resize(2 * n);
    sh.resize(s.sh.size());
    leaves.reserve(n);
    Point lo = mesh.positions.front(), hi = lo;
    for (auto p : mesh.positions) {
      lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
      hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    auto key = [](double x, double l, double h) {
      return spread(h > l && std::isfinite(x) && std::isfinite(h - l)
                        ? unsigned((x - l) * 1023 / (h - l)) : 0);
    };
    for (std::size_t i = 0; i < n; ++i) {
      auto p = mesh.positions[i];
      leaves.emplace_back(key(p.x, lo.x, hi.x) | key(p.y, lo.y, hi.y) << 1 | key(p.z, lo.z, hi.z) << 2, i);
    }
    std::sort(leaves.begin(), leaves.end());
    for (std::size_t i = 0; i < n; ++i) {
      const auto j = leaves[i].second;
      const auto a = s.scales[j];
      auto &leaf = nodes[n + i];
      leaf.p = mesh.positions[j];
      leaf.c = covariance(a, s.rotations[j]);
      leaf.opacity = s.opacities[j];
      leaf.weight = leaf.opacity * leaf.area();
    }
    for (auto i = n - 1; i; --i) {
      const auto &a = nodes[2 * i], &b = nodes[2 * i + 1];
      const double w = a.weight + b.weight, t = w > 0 ? b.weight / w : 0.5;
      const double delta[] = {double(a.p.x) - b.p.x, double(a.p.y) - b.p.y,
                              double(a.p.z) - b.p.z};
      auto &m = nodes[i];
      m.p = average(a.p, b.p, t);
      for (int k = 0; k < 9; ++k)
        m.c[k] = (1 - t) * a.c[k] + t * b.c[k] +
                 t * (1 - t) * delta[k / 3] * delta[k % 3];
      m.opacity = m.variance() > 0 ? std::min(1., w / m.variance()) : 0;
      m.weight = m.opacity * m.area();
      const auto *l = coeff(s, 2 * i), *r = coeff(s, 2 * i + 1);
      for (std::size_t k = 0; k < per; ++k)
        sh[i * per + k] = average(l[k], r[k], t);
    }
  }

  void append(ex::MeshData &out, const ex::SplatData &s, std::size_t i) const {
    auto &d = *out.splats;
    const auto &m = nodes[i];
    out.positions.push_back(m.p);
    if (i >= s.count()) {
      const auto j = leaves[i - s.count()].second;
      d.scales.push_back(s.scales[j]);
      d.rotations.push_back(s.rotations[j]);
      d.opacities.push_back(s.opacities[j]);
    } else {
      principalAxes(m.c, d.scales.emplace_back(), d.rotations.emplace_back());
      d.opacities.push_back(m.opacity);
    }
    const auto *c = coeff(s, i);
    d.sh.insert(d.sh.end(), c, c + s.coefficientsPerSplat());
  }
};

struct SplatLod {
  double pixels = 0;
  std::size_t budget = 0;
  double buildMs = 0;
  std::size_t selected = 0;
  std::map<std::weak_ptr<const ex::MeshData>, Tree, std::owner_less<>> cache;

  const Tree &tree(const ex::RenderItem &item) {
    const auto start = std::chrono::steady_clock::now();
    const auto [entry, built] = cache.try_emplace(item.mesh, *item.mesh);
    if (built)
      buildMs += std::chrono::duration<double, std::milli>(
                     std::chrono::steady_clock::now() - start)
                     .count();
    return entry->second;
  }

  std::vector<ex::RenderItem> select(const std::vector<const ex::RenderItem *> &items,
                                     const runtime::Mat4 &view, const runtime::Mat4 &proj, double width,
                                     double height) {
    std::erase_if(cache, [](const auto &e) { return e.first.expired(); });
    std::vector<ex::RenderItem> result;
    std::vector<const Tree *> trees;
    std::vector<std::shared_ptr<ex::MeshData>> meshes;
    std::vector<double> scales;
    using Candidate = std::tuple<double, std::size_t, std::size_t>;
    std::priority_queue<Candidate> queue;
    const double focal = std::max(std::abs(proj.m[0]) * width, std::abs(proj.m[5]) * height);
    auto push = [&](std::size_t j, std::size_t i) {
      const auto &tree = *trees[j];
      double size = 0;
      if (i < tree.leaves.size()) {
        const auto &m = tree.nodes[i];
        const auto p = view.transformPoint(result[j].worldTransform.transformPoint(m.p));
        const double w = double(proj.m[11]) * p.z + proj.m[15];
        size = w > 0 ? focal * scales[j] * std::sqrt(m.variance()) / w : INFINITY;
      }
      queue.emplace(std::isfinite(size) ? float(size) : INFINITY, j, i);
    };
    for (auto item : items) {
      if (result.size() == budget)
        break;
      if (!item->mesh->splats || !item->mesh->splats->count())
        continue;
      const auto &s = *item->mesh->splats;
      trees.push_back(&tree(*item));
      auto mesh = std::make_shared<ex::MeshData>();
      auto &d = mesh->splats.emplace();
      d.shDegree = s.shDegree;
      d.linearColor = s.linearColor;
      meshes.push_back(mesh);
      result.push_back(*item);
      const auto &m = item->worldTransform.m;
      double scale = 0;
      for (int k : {0, 4, 8}) {
        const double x = m[k], y = m[k + 1], z = m[k + 2];
        scale = std::max(scale, std::sqrt(x * x + y * y + z * z));
      }
      scales.push_back(scale);
      push(result.size() - 1, 1);
    }
    while (queue.size() < budget && !queue.empty() && std::get<0>(queue.top()) > pixels) {
      const auto [size, j, i] = queue.top();
      queue.pop();
      push(j, 2 * i);
      push(j, 2 * i + 1);
    }
    selected += queue.size();
    while (!queue.empty()) {
      const auto [size, j, i] = queue.top();
      queue.pop();
      trees[j]->append(*meshes[j], *result[j].mesh->splats, i);
    }
    for (std::size_t j = 0; j < result.size(); ++j)
      result[j].mesh = meshes[j];
    return result;
  }
};

inline thread_local SplatLod lod;
} // namespace x3d::cpuraster::splat_detail
#endif
