#include "extract/scene_extractor/PlacementVisibility.hpp"
#include "HAnimSkin.hpp"
#include "ParticleSystemSim.hpp"
#include "Visibility.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace x3d::runtime::extract {

namespace {

// Transform the local intervals once for the entire batch. Keep the rounding
// allowance proportional to the input terms even when a translation cancels.
Aabb visibilityBounds(const Aabb &box, const Mat4 &model) {
  const float lo[]{box.min.x, box.min.y, box.min.z, 1};
  const float hi[]{box.max.x, box.max.y, box.max.z, 1};
  float lower[3], upper[3];
  for (int row = 0; row < 3; ++row) {
    double a = 0, b = 0, scale = 0;
    for (int col = 0; col < 4; ++col) {
      const double m = model.m[4 * col + row];
      a += m * (m < 0 ? hi[col] : lo[col]);
      b += m * (m < 0 ? lo[col] : hi[col]);
      scale += std::abs(m) * std::max(std::abs(lo[col]), std::abs(hi[col]));
    }
    if (!(scale < std::numeric_limits<float>::max() / 4)) return {};
    const double pad = 32 * std::numeric_limits<float>::epsilon() * scale;
    lower[row] = static_cast<float>(a - pad);
    upper[row] = static_cast<float>(b + pad);
  }
  return {{lower[0], lower[1], lower[2]}, {upper[0], upper[1], upper[2]}, false};
}

// A moment-matched parent's covariance is the weighted mean of its leaf
// covariances plus the variance of their centres. Bound the latter in every
// direction by the squared diagonal. Mip smoothing adds at most 20%.
double splatRadius(const MeshData &mesh, const Aabb &box) {
  double largest = 0;
  for (const auto &s : mesh.splats->scales) {
    if (!(std::isfinite(s.x) && std::isfinite(s.y) && std::isfinite(s.z)))
      return std::numeric_limits<double>::infinity();
    largest = std::max<double>(largest, std::max({s.x, s.y, s.z}));
  }
  const auto d = box.size();
  return 3 * std::sqrt(1.2) * std::hypot(largest, std::hypot(d.x, d.y, d.z));
}

// Bound the derivative of x/w and y/w over all possible parent centres.
// For a screen coordinate u the local derivative is (row_u - u row_w)/w.
// Keep the whole cloud when its centre interval reaches the eye plane.
bool splatsVisible(const Mat4 &view, const Mat4 &model, const Aabb &world, double radius,
                   unsigned width, unsigned height, bool glDepth) {
  const auto m = view * model;
  const auto norm = [&](int r) { return std::hypot(double(m.m[r]), m.m[r + 4], m.m[r + 8]); };
  const auto extent = [&](int row, bool minimum) {
    double value = view.m[row + 12];
    auto term = [minimum](double a, double b, double c) {
      return c * ((c < 0) == minimum ? b : a);
    };
    return value + term(world.min.x, world.max.x, view.m[row]) +
           term(world.min.y, world.max.y, view.m[row + 4]) +
           term(world.min.z, world.max.z, view.m[row + 8]);
  };
  const double w = extent(3, true);
  if (!(w > 0)) return true;
  auto side = [&](int r, unsigned size) {
    const double u = std::max(std::abs(extent(r, false)), std::abs(extent(r, true))) / w;
    // Three sigma of the 0.3 pixel-squared filter plus raster rounding.
    return 1 + radius * (norm(r) + u * norm(3)) / w + 6.0 / size;
  };
  const double x = side(0, width), y = side(1, height);
  return !std::isfinite(x + y) || Frustum(view, x, y, glDepth).visible(world);
}

} // namespace

void PlacementVisibility::Block::refit() {
  bounds = {};
  for (unsigned i = 0; i < size; ++i) {
    if (!(active & (1u << i))) continue;
    bounds.expand({float(low[0][i]), float(low[1][i]), float(low[2][i])});
    bounds.expand({float(high[0][i]), float(high[1][i]), float(high[2][i])});
  }
}

void PlacementVisibility::Block::query(const Frustum &frustum, unsigned bit,
                                       std::uint16_t *masks) const {
  // A union has at least each member's maximum and rounding allowance.
  // Conversely, a nonnegative minimum satisfies the plane for every member.
  unsigned crossing = 0;
  for (unsigned j = 0; j < frustum.count; ++j) {
    const auto &plane = frustum.planes[j];
    if (plane.outside(bounds)) return;
    const auto &c = plane.coefficient;
    const double minimum = c[0] * (c[0] < 0 ? bounds.max.x : bounds.min.x) +
                           c[1] * (c[1] < 0 ? bounds.max.y : bounds.min.y) +
                           c[2] * (c[2] < 0 ? bounds.max.z : bounds.min.z) + c[3];
    if (minimum < 0) crossing |= 1u << j;
  }

  std::array<unsigned, size> rejected{};
  while (crossing) {
    const auto &plane = frustum.planes[std::countr_zero(crossing)];
    crossing &= crossing - 1;
    const auto &c = plane.coefficient;
    const auto &s = plane.scale;
    const auto &x = c[0] < 0 ? low[0] : high[0];
    const auto &y = c[1] < 0 ? low[1] : high[1];
    const auto &z = c[2] < 0 ? low[2] : high[2];
    // Same term order and precision as ClipPlaneEquation::outside.
    for (unsigned i = 0; i < size; ++i) {
      const double maximum = c[0] * x[i] + c[1] * y[i] + c[2] * z[i] + c[3];
      const double magnitude = s[0] * extent[0][i] + s[1] * extent[1][i] + s[2] * extent[2][i] + s[3];
      rejected[i] |= ClipPlaneEquation::reject(maximum, magnitude);
    }
  }
  for (unsigned i = 0; i < size; ++i)
    masks[i] |= static_cast<std::uint16_t>(rejected[i] ? 0 : bit);
}

void PlacementVisibility::Cache::invalidate(RenderItemId id) {
  const auto index = id / Block::size;
  if (index >= blocks.size()) blocks.resize(index + 1);
  auto &block = blocks[index];
  if (!block.dirty) dirtyBlocks.push_back(index);
  block.dirty |= 1u << (id % Block::size);
}

void PlacementVisibility::refresh(const SceneExtractor &extractor,
                                  const std::unordered_set<RenderItemId> &live,
                                  bool posesDelivered) {
  constexpr auto size = Block::size;
  if (!cache_) {
    auto &cache = cache_.emplace(Cache{});
    cache.blocks.resize((extractor.itemCount() + size - 1) / size);
    for (auto id : live) cache.invalidate(id);
  }
  auto &cache = *cache_;
  const auto generation = extractor.context().tickGeneration();
  if (cache.generation != generation) {
    for (auto id : cache.particles) cache.invalidate(id);
    // Before delta(), joints already reflect the new tick but pose IDs do not.
    if (!posesDelivered)
      for (auto id : cache.skins) cache.invalidate(id);
  }
  for (auto index : cache.dirtyBlocks) {
    auto &block = cache.blocks[index];
    for (unsigned pending = block.dirty; pending; pending &= pending - 1) {
      const auto i = std::countr_zero(pending);
      const auto id = static_cast<RenderItemId>(index * size + i);
      const auto *previous = block.meshes[i];
      const auto *item = live.contains(id) ? &extractor.item(id) : nullptr;
      const auto *mesh = item && !item->shaderProgram && !item->volume && !item->skin && !item->particles
          ? item->mesh.get() : nullptr;
      Placement placement;
      const auto &owner = block.owners[i];
      if ((block.active & (1u << i)) && mesh && mesh == previous &&
          !owner.owner_before(item->mesh) && !item->mesh.owner_before(owner)) {
        // Same immutable triangle mesh. Only its world bounds can change.
        placement.world = visibilityBounds(block.local[i], item->worldTransform);
      } else {
        block.owners[i].reset();
        block.active &= ~(1u << i);
        cache.special.erase(id);
        cache.particles.erase(id);
        cache.skins.erase(id);
        if (!item || !item->skin) cache.skinBounds.erase(id);
        if (previous != mesh) {
          if (previous) {
            auto entry = cache.meshes.find(previous);
            if (--entry->second.users == 0) cache.meshes.erase(entry);
          }
          if (mesh) ++cache.meshes[mesh].users;
          block.meshes[i] = mesh;
        }
        if (!item) continue;
        if (item->particles) cache.particles.insert(id);
        if (item->skin) cache.skins.insert(id);
        placement = placementOf(extractor, id, *item);
        if (mesh && !placement.world.empty && !placement.pixels && !placement.splatRadius) {
          block.owners[i] = item->mesh;
          block.local[i] = cache.meshes.at(mesh).local;
        }
      }
      const auto &world = placement.world;
      if (world.empty || placement.pixels || placement.splatRadius) {
        block.active &= ~(1u << i);
        cache.special.emplace(id, placement);
        continue;
      }
      block.active |= 1u << i;
      block.low[0][i] = world.min.x;
      block.low[1][i] = world.min.y;
      block.low[2][i] = world.min.z;
      block.high[0][i] = world.max.x;
      block.high[1][i] = world.max.y;
      block.high[2][i] = world.max.z;
      for (unsigned axis = 0; axis < 3; ++axis)
        block.extent[axis][i] = std::max(std::abs(block.low[axis][i]), std::abs(block.high[axis][i]));
    }
    block.refit();
    block.dirty = 0;
  }
  cache.dirtyBlocks.clear();
  cache.generation = generation;
}

namespace {

bool finite(const SFVec3f &p) {
  return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

// Grow `box` by every weighted offset in `offsets`, including no offset.
void addOffsets(SFVec3f &low, SFVec3f &high, const Aabb &offsets, float weight) {
  if (offsets.empty) return;
  const auto axis = [weight](float &lo, float &hi, float a, float b) {
    lo += std::min({0.f, a * weight, b * weight});
    hi += std::max({0.f, a * weight, b * weight});
  };
  axis(low.x, high.x, offsets.min.x, offsets.max.x);
  axis(low.y, high.y, offsets.min.y, offsets.max.y);
  axis(low.z, high.z, offsets.min.z, offsets.max.z);
}

// Aabb::expand drops non-finite points, which would shrink a bound silently.
bool unionTransformed(Aabb &out, const Aabb &box, const Mat4 &matrix) {
  for (int i = 0; i < 8; ++i) {
    const SFVec3f p = matrix.transformPoint({(i & 1) ? box.max.x : box.min.x,
                                             (i & 2) ? box.max.y : box.min.y,
                                             (i & 4) ? box.max.z : box.min.z});
    if (!finite(p)) return false;
    out.expand(p);
  }
  return true;
}

} // namespace

// A skinned position is a convex combination (weights sum to 1) of its bind
// position under each influencing joint's palette matrix, so the union of the
// transformed per-joint boxes holds it. Humanoid displacers move the bind
// positions first and Joint displacers move the result (ADR-0055).
std::optional<Aabb> PlacementVisibility::posedBounds(RenderItemId id, const RenderItem &it,
                                                     const geo::GeoProjection &projection) {
  if (!it.skin->binding || it.skin->binding->empty()) return std::nullopt;
  const auto &binding = *it.skin->binding;
  const auto &mesh = *it.mesh;
  auto &cached = cache_->skinBounds[id];
  if (cached.binding.lock() != it.skin->binding || cached.mesh.lock() != it.mesh) {
    cached = {};
    cached.binding = it.skin->binding;
    cached.mesh = it.mesh;
    cached.usable = true;
    cached.joints.resize(binding.joints.size());
    const auto sources = binding.bindPositions.size();
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
      const bool skinned = i < mesh.sourceCoordIndex.size() && mesh.sourceCoordIndex[i] < sources;
      const std::size_t source = skinned ? mesh.sourceCoordIndex[i] : 0;
      const SFVec3f p = skinned ? binding.bindPositions[source] : mesh.positions[i];
      if (!finite(p)) cached.usable = false;
      if (!skinned) {
        cached.unskinned.expand(p);
        continue;
      }
      std::size_t first = 0, last = 0;
      if (source + 1 < binding.influenceOffset.size()) {
        first = binding.influenceOffset[source];
        last = binding.influenceOffset[source + 1];
      }
      if (first >= last || last > binding.influences.size()) {
        cached.unweighted.expand(p);
        continue;
      }
      for (std::size_t k = first; k < last; ++k) {
        const auto joint = binding.influences[k].joint;
        if (joint < cached.joints.size()) cached.joints[joint].expand(p);
        else cached.usable = false;
      }
    }
    for (const auto &displacer : binding.displacers) {
      Aabb offsets;
      for (const auto &v : displacer.displacement) {
        if (!finite(v)) cached.usable = false;
        offsets.expand(v);
      }
      cached.displacements.push_back(offsets);
    }
  }
  if (!cached.usable) return std::nullopt;

  const auto pose = hanim::evaluatePose(binding, projection);
  if (pose.palette.size() != cached.joints.size() ||
      pose.displacerWeight.size() != cached.displacements.size())
    return std::nullopt;
  SFVec3f bindLow{}, bindHigh{}, posedLow{}, posedHigh{};
  for (std::size_t d = 0; d < cached.displacements.size(); ++d) {
    const float weight = pose.displacerWeight[d];
    if (!std::isfinite(weight)) return std::nullopt;
    const auto joint = binding.displacers[d].joint;
    if (joint == hanim::JointDisplacer::kHumanoid) {
      addOffsets(bindLow, bindHigh, cached.displacements[d], weight);
    } else if (joint < pose.jointMatrix.size() && !cached.displacements[d].empty) {
      Mat4 linear = pose.jointMatrix[joint];
      linear.m[12] = linear.m[13] = linear.m[14] = 0;
      Aabb turned;
      if (!unionTransformed(turned, cached.displacements[d], linear)) return std::nullopt;
      addOffsets(posedLow, posedHigh, turned, weight);
    }
  }
  const auto grown = [](const Aabb &box, const SFVec3f &low, const SFVec3f &high) {
    return Aabb{vec3::add(box.min, low), vec3::add(box.max, high), false};
  };
  Aabb posed;
  for (std::size_t j = 0; j < cached.joints.size(); ++j)
    if (!cached.joints[j].empty &&
        !unionTransformed(posed, grown(cached.joints[j], bindLow, bindHigh), pose.palette[j]))
      return std::nullopt;
  if (!cached.unweighted.empty) posed.unionWith(grown(cached.unweighted, bindLow, bindHigh));
  if (!posed.empty) {
    // Leave room for the rounding of the blend itself.
    const float pad = 1e-5f * std::max({1.f, std::abs(posed.min.x), std::abs(posed.min.y),
                                        std::abs(posed.min.z), std::abs(posed.max.x),
                                        std::abs(posed.max.y), std::abs(posed.max.z)});
    posed = grown(grown(posed, posedLow, posedHigh), {-pad, -pad, -pad}, {pad, pad, pad});
    if (!finite(posed.min) || !finite(posed.max)) return std::nullopt;
  }
  posed.unionWith(cached.unskinned);
  return posed;
}

auto PlacementVisibility::placementOf(const SceneExtractor &extractor, RenderItemId id,
                                      const RenderItem &it) -> Placement {
  Placement placement;
  if (it.shaderProgram || it.volume) return placement;
  Aabb box;
  auto topology = it.mesh->topology;
  if (it.particles && it.particles->type == ParticleGeometry::Sprite) {
    const auto *frame = extractor.particleFrame(id);
    if (!frame) return placement;
    if (frame->sizes.size() != frame->size()) return placement;
    for (std::size_t i = 0; i < frame->size(); ++i) {
      // Both axes are normalized in local space, even for a shadow
      // rendered with a different colour camera.
      const auto size = frame->sizes[i];
      const float r = (std::abs(size.x) + std::abs(size.y)) * 0.5f;
      const auto c = frame->positions[i];
      if (!std::isfinite(std::max({std::abs(c.x), std::abs(c.y), std::abs(c.z)}) + r)) {
        box = {};
        break;
      }
      box.expand({c.x - r, c.y - r, c.z - r});
      box.expand({c.x + r, c.y + r, c.z + r});
    }
    topology = Topology::Triangles;
  } else if (const auto posed = it.skin && !it.particles
                 ? posedBounds(id, it, extractor.context().geoProjection()) : std::nullopt) {
    box = *posed;
  } else if (it.particles) {
    // Without expanding the particles into a mesh.
    const auto *sim = extractor.context().findSystem<ParticleSystemSim>();
    if (!sim || (it.particles->type == ParticleGeometry::Geometry && MeshBounds::compute(*it.mesh).empty))
      return placement;
    box = sim->bounds(it.particles->node);
    if (!finite(box.min) || !finite(box.max)) return placement;
    if (it.particles->type == ParticleGeometry::Point) topology = Topology::Points;
    else if (it.particles->type == ParticleGeometry::Line) topology = Topology::Lines;
    else if (it.particles->type != ParticleGeometry::Geometry) topology = Topology::Triangles;
  } else if (it.skin) {
    const auto mesh = extractor.deformedMesh(id);
    box = MeshBounds::compute(mesh);
    topology = mesh.topology;
  } else {
    auto &cache = *cache_;
    auto &cached = cache.meshes[it.mesh.get()];
    if (cached.owner.expired()) {
      cached.local = MeshBounds::compute(*it.mesh);
      if (it.mesh->splats) cached.radius = splatRadius(*it.mesh, cached.local);
      cached.owner = it.mesh;
    }
    box = cached.local;
    if (it.mesh->splats) placement.splatRadius = cached.radius;
  }
  if (box.empty) return placement;
  placement.world = visibilityBounds(box, it.worldTransform);
  if (topology == Topology::Points)
    placement.pixels = std::max({1.f, it.material.point.pointSizeMaxValue, it.material.point.pointSizeMinValue});
  if (topology == Topology::Lines)
    placement.pixels = std::max(1.f, it.material.line.linewidthScaleFactor);
  return placement;
}

void PlacementVisibility::query(const SceneExtractor &extractor,
                                const std::unordered_set<RenderItemId> &live, bool posesDelivered,
                                std::span<const ViewVolume> views, std::span<std::uint16_t> masks) {
  const auto itemCount = extractor.itemCount();
  if (views.empty() || views.size() > 16 || masks.size() < itemCount)
    throw std::invalid_argument("invalid visibility batch");
  std::fill_n(masks.begin(), itemCount, 0);
  std::vector<Frustum> frusta;
  frusta.reserve(views.size());
  const auto glDepth = [](const ViewVolume &view) { return view.depth == ClipDepth::MinusOneToOne; };
  for (const auto &view : views) frusta.emplace_back(view.worldToClip, 1, 1, glDepth(view));
  refresh(extractor, live, posesDelivered);
  const auto &cache = *cache_;
  constexpr unsigned size = Block::size;
  std::size_t first = 0;
  for (const auto &block : cache.blocks) {
    if (block.active) {
      std::array<std::uint16_t, size> results{};
      for (unsigned i = 0; i < views.size(); ++i) block.query(frusta[i], 1u << i, results.data());
      for (unsigned i = 0; i < size; ++i)
        if (block.active & (1u << i)) masks[first + i] = results[i];
    }
    first += size;
  }
  for (const auto &[id, placement] : cache.special) {
    const auto &[world, pixels, radius] = placement;
    auto &bits = masks[id];
    bits = 0;
    for (std::size_t i = 0; i < views.size(); ++i) {
      const auto &view = views[i];
      const auto [width, height] = view.pixels;
      bool visible = true;
      if (world.empty || width <= 0 || height <= 0) {
      } else if (radius) {
        visible = splatsVisible(view.worldToClip, extractor.item(id).worldTransform, world, *radius,
                                static_cast<unsigned>(width), static_cast<unsigned>(height),
                                glDepth(view));
      } else {
        // A pixel diameter D contributes D / viewportSize to the NDC radius.
        // Allow an extra pixel on each edge for rounding and sample positions.
        visible = Frustum(view.worldToClip, 1 + (pixels + 2) / width, 1 + (pixels + 2) / height,
                          glDepth(view)).visible(world);
      }
      if (visible) bits |= static_cast<std::uint16_t>(1u << i);
    }
  }
}

} // namespace x3d::runtime::extract
