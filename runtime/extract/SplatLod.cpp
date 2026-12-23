#include "SplatLod.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace x3d::runtime::extract {
namespace {

using SplatMatrix = std::array<double, 9>; // symmetric, row-major

// What a parent takes from each child besides its colour.
struct SplatMoment {
  SFVec3f centre;
  double weight;
  SplatMatrix covariance;
};

double splatVariance(const SplatMatrix &c) { return (c[0] + c[4] + c[8]) / 3; }

double splatArea(const SplatMatrix &c) {
  const double xy = c[0] * c[4] - c[1] * c[1];
  const double yz = c[4] * c[8] - c[5] * c[5];
  const double zx = c[8] * c[0] - c[2] * c[2];
  return std::sqrt(std::max(0., (xy + yz + zx) / 3));
}

SplatMatrix leafCovariance(const SFVec3f &s, const SFVec4f &q) {
  const double x = q.x, y = q.y, z = q.z, w = q.w;
  const double r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - w * z),     2 * (x * z + w * y),
                       2 * (x * y + w * z),     1 - 2 * (x * x + z * z), 2 * (y * z - w * x),
                       2 * (x * z - w * y),     2 * (y * z + w * x),     1 - 2 * (x * x + y * y)};
  const double scale[3] = {s.x, s.y, s.z};
  SplatMatrix c{};
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      for (int k = 0; k < 3; ++k)
        c[3 * i + j] += (r[3 * i + k] * scale[k]) * (r[3 * j + k] * scale[k]);
  return c;
}

// Cyclic Jacobi rotations. Accumulate the eigenbasis directly as a quaternion.
void principalAxes(SplatMatrix c, SFVec3f &scale, SFVec4f &rotation) {
  double q[4] = {0, 0, 0, 1};
  for (int sweep = 0; sweep < 6; ++sweep) {
    bool changed = false;
    for (int i = 0; i < 3; ++i) {
      const int j = (i + 1) % 3, k = (i + 2) % 3;
      const double off = c[3 * i + j];
      if (std::abs(off) <= 1e-15 * std::sqrt(std::abs(c[4 * i] * c[4 * j]))) continue;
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
    if (!changed) break;
  }
  const auto axis = [&](int i) { return static_cast<float>(std::sqrt(std::max(0., c[4 * i]))); };
  scale = {axis(0), axis(1), axis(2)};
  rotation = {static_cast<float>(q[0]), static_cast<float>(q[1]), static_cast<float>(q[2]),
              static_cast<float>(q[3])};
}

SFVec3f mixed(const SFVec3f &a, const SFVec3f &b, double t) {
  return {static_cast<float>(a.x * (1 - t) + b.x * t), static_cast<float>(a.y * (1 - t) + b.y * t),
          static_cast<float>(a.z * (1 - t) + b.z * t)};
}

// Ten bits to every third bit.
std::uint32_t spreadBits(std::uint32_t x) {
  x = (x | x << 16) & 0x030000ff;
  x = (x | x << 8) & 0x0300f00f;
  x = (x | x << 4) & 0x030c30c3;
  return (x | x << 2) & 0x09249249;
}

std::uint32_t gridBits(double x, double lo, double hi) {
  const double size = hi - lo;
  if (!(size > 0 && std::isfinite(size) && std::isfinite(x))) return 0;
  return spreadBits(static_cast<std::uint32_t>((x - lo) * 1023 / size));
}

// Source indices by Morton code, then index.
std::vector<std::uint32_t> mortonOrder(const std::vector<SFVec3f> &points) {
  SFVec3f lo = points.front(), hi = lo;
  for (const auto &p : points) {
    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
  }
  std::vector<std::uint64_t> keys(points.size());
  for (std::size_t i = 0; i < points.size(); ++i) {
    const auto &p = points[i];
    const std::uint32_t code = gridBits(p.x, lo.x, hi.x) | gridBits(p.y, lo.y, hi.y) << 1 |
                               gridBits(p.z, lo.z, hi.z) << 2;
    keys[i] = std::uint64_t{code} << 32 | i;
  }
  std::sort(keys.begin(), keys.end());
  std::vector<std::uint32_t> order(points.size());
  std::transform(keys.begin(), keys.end(), order.begin(),
                 [](std::uint64_t key) { return static_cast<std::uint32_t>(key); });
  return order;
}

} // namespace

SplatHierarchy::SplatHierarchy(const MeshData &mesh) {
  if (!mesh.splats) throw std::invalid_argument("mesh has no splats");
  const SplatData &s = *mesh.splats;
  const std::size_t n = s.count(), per = s.coefficientsPerSplat();
  if (mesh.positions.size() != n || s.scales.size() != n || s.rotations.size() != n ||
      s.sh.size() != n * per)
    throw std::invalid_argument("splat arrays disagree in length");
  if (n > std::numeric_limits<std::uint32_t>::max() / 2) throw std::length_error("too many splats");
  parents_.shDegree = s.shDegree;
  parents_.linearColor = s.linearColor;
  if (!n) return;

  leaves_ = mortonOrder(mesh.positions);
  centres_.resize(n);
  extents_.resize(n);
  reaches_.resize(n);
  parents_.scales.resize(n);
  parents_.rotations.resize(n);
  parents_.opacities.resize(n);
  parents_.sh.resize(n * per);
  std::vector<SplatMoment> nodes(2 * n);
  for (std::size_t i = 0; i < n; ++i) {
    const auto j = leaves_[i];
    const auto covariance = leafCovariance(s.scales[j], s.rotations[j]);
    nodes[n + i] = {mesh.positions[j], s.opacities[j] * splatArea(covariance), covariance};
  }
  // Three standard deviations of the smoothed splat (ADR-0116).
  const auto drawn = [](const SFVec3f &scale) {
    return 3 * std::sqrt(1.2) * std::max({double{scale.x}, double{scale.y}, double{scale.z}});
  };
  const auto reach = [&](std::size_t i) {
    return i < n ? double{reaches_[i]} : drawn(s.scales[leaves_[i - n]]);
  };
  // Values that are not finite never keep a parent from refining.
  const auto bounded = [](double x) {
    constexpr float most = std::numeric_limits<float>::max();
    return x < most ? std::nextafter(static_cast<float>(x), most) : most;
  };
  const auto coefficients = [&](std::size_t i) {
    return i < n ? parents_.sh.data() + i * per : s.sh.data() + leaves_[i - n] * per;
  };
  for (std::size_t i = n - 1; i; --i) {
    const auto &a = nodes[2 * i], &b = nodes[2 * i + 1];
    const double w = a.weight + b.weight, t = w > 0 ? b.weight / w : 0.5;
    const double delta[] = {double{a.centre.x} - b.centre.x, double{a.centre.y} - b.centre.y,
                            double{a.centre.z} - b.centre.z};
    auto &m = nodes[i];
    m.centre = mixed(a.centre, b.centre, t);
    for (std::size_t k = 0; k < 9; ++k)
      m.covariance[k] = (1 - t) * a.covariance[k] + t * b.covariance[k] +
                        t * (1 - t) * delta[k / 3] * delta[k % 3];
    const double variance = splatVariance(m.covariance);
    const double opacity = variance > 0 ? std::min(1., w / variance) : 0;
    m.weight = opacity * splatArea(m.covariance);
    centres_[i] = m.centre;
    extents_[i] = bounded(std::sqrt(variance));
    parents_.opacities[i] = static_cast<float>(opacity);
    principalAxes(m.covariance, parents_.scales[i], parents_.rotations[i]);
    double farthest = drawn(parents_.scales[i]);
    for (const std::size_t child : {2 * i, 2 * i + 1}) {
      const auto &c = nodes[child].centre;
      const double x = double{c.x} - m.centre.x, y = double{c.y} - m.centre.y, z = double{c.z} - m.centre.z;
      const double edge = std::sqrt(x * x + y * y + z * z) + reach(child);
      if (!(edge <= farthest)) farthest = edge;
    }
    reaches_[i] = bounded(farthest);
    const auto *l = coefficients(2 * i), *r = coefficients(2 * i + 1);
    for (std::size_t k = 0; k < per; ++k) parents_.sh[i * per + k] = mixed(l[k], r[k], t);
  }
}

SplatLodRows splatLodRows(const Mat4 &world, const SplatLodView &view) {
  using Row = std::array<double, 4>;
  const auto &proj = view.projection.m;
  double scale = 0;
  for (std::size_t k : {0, 4, 8}) {
    const double x = world.m[k], y = world.m[k + 1], z = world.m[k + 2];
    scale = std::max(scale, std::sqrt(x * x + y * y + z * z));
  }
  const double focal = std::max(std::abs(proj[0]) * view.width, std::abs(proj[5]) * view.height);
  // Rows x, y and w of local to clip space.
  const auto product = [](const Row &row, const Mat4 &m) {
    Row out{};
    for (std::size_t c = 0; c < 4; ++c)
      for (std::size_t k = 0; k < 4; ++k) out[c] += row[k] * m.m[4 * c + k];
    return out;
  };
  const auto clip = [&](std::size_t r) {
    return product(product({proj[r], proj[4 + r], proj[8 + r], proj[12 + r]}, view.view), world);
  };
  const Row x = clip(0), y = clip(1), w = clip(3);
  constexpr float most = std::numeric_limits<float>::max();
  const auto rounded = [](const Row &row, double divisor) {
    std::array<float, 4> out;
    for (std::size_t c = 0; c < 4; ++c)
      out[c] = static_cast<float>(std::clamp(row[c] / divisor, -double{most}, double{most}));
    return out;
  };
  SplatLodRows rows;
  // Without a size on screen every parent stays below any threshold.
  rows.depth = focal * scale > 0 ? rounded(w, focal * scale) : std::array<float, 4>{0, 0, 0, most};
  // The filter widens a splat by up to three standard deviations of 0.3 pixels
  // squared, rounded up to a pixel. Three pixels are 6 / width in clip units.
  const auto side = [&](const Row &axis, double sign, double size) {
    Row plane;
    for (std::size_t c = 0; c < 4; ++c) plane[c] = (1 + 6 / size) * w[c] + sign * axis[c];
    return plane;
  };
  const Row planes[] = {side(x, 1, view.width), side(x, -1, view.width), side(y, 1, view.height),
                        side(y, -1, view.height), w};
  for (std::size_t i = 0; i < rows.sides.size(); ++i) {
    const auto &p = planes[i];
    const double length = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    rows.sides[i] = length > 0 ? rounded(p, length) : std::array<float, 4>{0, 0, 0, most};
  }
  return rows;
}

std::vector<std::shared_ptr<MeshData>> selectSplats(std::span<const SplatLodPlacement> placements,
                                                    const SplatLodView &view) {
  if (!(view.pixels > 0 && std::isfinite(view.pixels)))
    throw std::invalid_argument("splat LOD needs a finite positive pixel threshold");
  std::vector<std::shared_ptr<MeshData>> result;
  // Node i of source j is number first + i, so numbers order nodes as (j, i).
  struct Source {
    const SplatLodPlacement *placement;
    MeshData *out;
    std::uint64_t first;
    SplatLodRows rows;
    std::size_t selected = 0;
  };
  std::vector<Source> sources;
  std::uint64_t nodes = 0;
  for (const auto &placement : placements) {
    const MeshData &mesh = *placement.mesh;
    auto &out = *result.emplace_back(std::make_shared<MeshData>());
    out.topology = mesh.topology;
    auto &splats = out.splats.emplace();
    if (!mesh.splats) continue;
    splats.shDegree = mesh.splats->shDegree;
    splats.linearColor = mesh.splats->linearColor;
    if (!mesh.splats->count() || sources.size() == view.budget) continue;
    if (placement.hierarchy->leafCount() != mesh.splats->count())
      throw std::invalid_argument("splat hierarchy of another mesh");
    sources.push_back({&placement, &out, nodes, splatLodRows(placement.world, view)});
    nodes += 2 * std::uint64_t{mesh.splats->count()};
  }
  if (nodes > std::uint64_t{1} << 32) throw std::length_error("too many splats");
  const auto sourceOf = [&](std::uint32_t id) -> Source & {
    return *std::prev(std::upper_bound(sources.begin(), sources.end(), id,
                                       [](std::uint32_t value, const Source &s) { return value < s.first; }));
  };

  // The diameter in pixels, in the binary32 steps of cut.slang.
  const auto diameter = [](const Source &source, std::size_t i) {
    const auto &tree = *source.placement->hierarchy;
    if (i >= tree.leafCount()) return 0.0f;
    const auto &p = tree.centres()[i];
    const auto along = [&](const std::array<float, 4> &row) {
      return row[0] * p.x + row[1] * p.y + row[2] * p.z + row[3];
    };
    for (const auto &side : source.rows.sides)
      if (along(side) < -tree.reaches()[i]) return 0.0f;
    const float depth = along(source.rows.depth);
    return depth > 0 ? tree.extents()[i] / depth : std::numeric_limits<float>::infinity();
  };
  // The bits of a nonnegative float order as the float does, so a key orders
  // nodes by diameter, then the lower number. The heap holds the nodes to
  // refine. No node counts as wider than its parent, so parents come first.
  const float pixels = std::clamp(static_cast<float>(view.pixels), std::numeric_limits<float>::min(),
                                  std::numeric_limits<float>::max());
  std::vector<std::uint64_t> heap;
  std::vector<std::uint32_t> kept;
  const auto push = [&](const Source &source, std::size_t i, float parent) {
    const float size = std::min(diameter(source, i), parent);
    const auto id = static_cast<std::uint32_t>(source.first + i);
    if (!(size > pixels)) {
      kept.push_back(id);
      return;
    }
    heap.push_back(std::uint64_t{std::bit_cast<std::uint32_t>(size)} << 32 | (UINT32_MAX - id));
    std::push_heap(heap.begin(), heap.end());
  };
  for (const auto &source : sources) push(source, 1, std::numeric_limits<float>::infinity());
  while (!heap.empty() && heap.size() + kept.size() < view.budget) {
    std::pop_heap(heap.begin(), heap.end());
    const auto key = heap.back();
    heap.pop_back();
    const float size = std::bit_cast<float>(static_cast<std::uint32_t>(key >> 32));
    const auto id = UINT32_MAX - static_cast<std::uint32_t>(key);
    const auto &source = sourceOf(id);
    const std::size_t i = id - source.first;
    push(source, 2 * i, size);
    push(source, 2 * i + 1, size);
  }

  for (const auto key : heap) kept.push_back(UINT32_MAX - static_cast<std::uint32_t>(key));
  std::sort(kept.begin(), kept.end());
  for (const auto id : kept) ++sourceOf(id).selected;
  for (const auto &source : sources) {
    auto &d = *source.out->splats;
    source.out->positions.reserve(source.selected);
    d.scales.reserve(source.selected);
    d.rotations.reserve(source.selected);
    d.opacities.reserve(source.selected);
    d.sh.reserve(source.selected * d.coefficientsPerSplat());
  }
  for (const auto id : kept) {
    const auto &source = sourceOf(id);
    const auto &tree = *source.placement->hierarchy;
    std::size_t i = id - source.first;
    // Selected leaves keep their authored values.
    const bool leaf = i >= tree.leafCount();
    if (leaf) i = tree.leaf(i - tree.leafCount());
    const MeshData &mesh = *source.placement->mesh;
    const SplatData &from = leaf ? *mesh.splats : tree.parents();
    auto &d = *source.out->splats;
    source.out->positions.push_back(leaf ? mesh.positions[i] : tree.centres()[i]);
    d.scales.push_back(from.scales[i]);
    d.rotations.push_back(from.rotations[i]);
    d.opacities.push_back(from.opacities[i]);
    const auto per = d.coefficientsPerSplat();
    const auto first = from.sh.begin() + static_cast<std::ptrdiff_t>(i * per);
    d.sh.insert(d.sh.end(), first, first + static_cast<std::ptrdiff_t>(per));
  }
  return result;
}

} // namespace x3d::runtime::extract
