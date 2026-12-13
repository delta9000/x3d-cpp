#ifndef X3D_CPURASTER_SPLAT_LOD_HPP
#define X3D_CPURASTER_SPLAT_LOD_HPP

#include "SceneExtractor.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <tuple>

namespace x3d::cpuraster::splat_detail {
namespace ex = runtime::extract;
using Point = core::SFVec3f;

// ADR-0121. Leaves occupy [n,2n) in Morton order. Internal nodes use
// the spherical projection of the second moment (trace divided by three).
struct Moment {
  Point p;
  double weight, variance;
};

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
      return spread(h > l && std::isfinite(x) ? unsigned((x - l) * 1023 / (h - l)) : 0);
    };
    for (std::size_t i = 0; i < n; ++i) {
      auto p = mesh.positions[i];
      leaves.emplace_back(key(p.x, lo.x, hi.x) | key(p.y, lo.y, hi.y) << 1 | key(p.z, lo.z, hi.z) << 2, i);
    }
    std::sort(leaves.begin(), leaves.end());
    for (std::size_t i = 0; i < n; ++i) {
      const auto j = leaves[i].second;
      const auto a = s.scales[j];
      const double x = a.x, y = a.y, z = a.z;
      const double v = (x * x + y * y + z * z) / 3;
      nodes[n + i] = {mesh.positions[j], s.opacities[j] * v, v};
    }
    for (auto i = n - 1; i; --i) {
      const auto &a = nodes[2 * i], &b = nodes[2 * i + 1];
      const double w = a.weight + b.weight, t = w > 0 ? b.weight / w : 0.5;
      const double x = double(a.p.x) - b.p.x, y = double(a.p.y) - b.p.y, z = double(a.p.z) - b.p.z;
      nodes[i] = {average(a.p, b.p, t), w,
                  (1 - t) * a.variance + t * b.variance + t * (1 - t) * (x * x + y * y + z * z) / 3};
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
      const float r = std::sqrt(m.variance);
      d.scales.push_back({r, r, r});
      d.rotations.push_back({0, 0, 0, 1});
      d.opacities.push_back(m.variance > 0 ? std::min(1., m.weight / m.variance) : 0);
    }
    const auto *c = coeff(s, i);
    d.sh.insert(d.sh.end(), c, c + s.coefficientsPerSplat());
  }
};

struct SplatLod {
  double pixels = 0;
  std::size_t budget = 0;
  std::size_t selected = 0;
  std::map<std::weak_ptr<const ex::MeshData>, Tree, std::owner_less<>> cache;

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
        size = w > 0 ? focal * scales[j] * std::sqrt(m.variance) / w : INFINITY;
      }
      queue.emplace(std::isfinite(size) ? float(size) : INFINITY, j, i);
    };
    for (auto item : items) {
      if (result.size() == budget)
        break;
      if (!item->mesh->splats || !item->mesh->splats->count())
        continue;
      const auto &s = *item->mesh->splats;
      trees.push_back(&cache.try_emplace(item->mesh, *item->mesh).first->second);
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
