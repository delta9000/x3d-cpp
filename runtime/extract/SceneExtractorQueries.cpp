#include "extract/scene_extractor/SceneExtractorDetail.hpp"
#include "Billboard.hpp"
#include "FieldRead.hpp"
#include "GeoMetadataSummary.hpp"
#include "GeoNodes.hpp"
#include "GeometryBounds.hpp"
#include "GeometryFields.hpp"
#include "HAnimSkinImpl.hpp"
#include "InlineRuntimeSystem.hpp"
#include "LocalFogSystem.hpp"
#include "PackedMeshView.hpp"
#include "RenderedTextureSystem.hpp"
#include "Texture3D.hpp"
#include "TextureExtract.hpp"
#include "TransformSystem.hpp"
#include "UrlRefreshSystem.hpp"
#include "Volume.hpp"
#include "Visibility.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/nodes/Billboard.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/GeoMetadata.hpp"
#include "x3d/nodes/ImageTexture3D.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/TextureBackground.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace x3d::runtime::extract {

bool projectorApplies(const ProjectorDesc &p, const RenderItem &item) {
  // §18.4.7: a projector lights only the scene (main or RenderedTexture) it is in.
  if (p.renderedScene != item.renderedTexture) return false;
  if (p.global || !p.scopeRoot) return true;
  return p.scopePath.size() <= item.path.size() &&
      std::equal(p.scopePath.begin(), p.scopePath.end(), item.path.begin());
}

bool lightApplies(const LightDesc &L, const PathKey &path) {
  // §18.4.7: lights in a RenderedTexture's scene light only that scene.
  if (rendered::sceneOfPath(L.path) != rendered::sceneOfPath(path)) return false;
  // §35: a light illuminates only its own layer, global or not.
  if (L.node && layering::layerOfPath(L.path.empty() ? PathKey{L.node} : L.path) !=
                    layering::layerOfPath(path))
    return false;
  // §17.2.1.2: a root-level light has no enclosing group and is scene-wide.
  if (L.global || !L.scopeRoot) return true;
  // Match the complete enclosing placement, not only its node identity: USE
  // instances of one group can have differently transformed lights.
  return L.scopePath.size() <= path.size() &&
         std::equal(L.scopePath.begin(), L.scopePath.end(), path.begin());
}

bool lightApplies(const LightDesc &L, const RenderItem &item) {
  return lightApplies(L, item.path);
}

bool environmentLightApplies(const EnvironmentLightDesc &L, const RenderItem &item) {
  if (L.renderedScene != item.renderedTexture) return false;
  if (L.global || !L.scopeRoot) return true;
  return L.scopePath.size() <= item.path.size() &&
         std::equal(L.scopePath.begin(), L.scopePath.end(), item.path.begin());
}

bool GeoMetadataDesc::appliesToScene() const { return data.empty(); }

std::size_t SceneExtractor::itemCount() const { return impl_->items_.size(); }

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

void SceneExtractor::Impl::VisibilityBlock::refit() {
  bounds = {};
  for (unsigned i = 0; i < size; ++i) {
    if (!(active & (1u << i))) continue;
    bounds.expand({float(low[0][i]), float(low[1][i]), float(low[2][i])});
    bounds.expand({float(high[0][i]), float(high[1][i]), float(high[2][i])});
  }
}

void SceneExtractor::Impl::VisibilityBlock::query(const Frustum &frustum, unsigned bit,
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

void SceneExtractor::Impl::VisibilityCache::invalidate(RenderItemId id) {
  const auto index = id / VisibilityBlock::size;
  if (index >= blocks.size()) blocks.resize(index + 1);
  auto &block = blocks[index];
  if (!block.dirty) dirtyBlocks.push_back(index);
  block.dirty |= 1u << (id % VisibilityBlock::size);
}

void SceneExtractor::Impl::prepareVisibility(const SceneExtractor &extractor) {
  constexpr auto size = VisibilityBlock::size;
  if (!visibilityCache_) {
    auto &cache = visibilityCache_.emplace(VisibilityCache{});
    cache.blocks.resize((items_.size() + size - 1) / size);
    for (auto id : liveIds_) cache.invalidate(id);
  }
  auto &cache = *visibilityCache_;
  const auto generation = ctx_.tickGeneration();
  if (cache.generation != generation) {
    for (auto id : cache.particles) cache.invalidate(id);
    // Before delta(), joints already reflect the new tick but pose IDs do not.
    if (lastDeltaGen_ != generation)
      for (auto id : cache.skins) cache.invalidate(id);
  }
  for (auto index : cache.dirtyBlocks) {
    auto &block = cache.blocks[index];
    for (unsigned pending = block.dirty; pending; pending &= pending - 1) {
      const auto i = std::countr_zero(pending);
      const auto id = static_cast<RenderItemId>(index * size + i);
      const auto *previous = block.meshes[i];
      const bool live = liveIds_.contains(id);
      const auto *item = live ? &extractor.item(id) : nullptr;
      const auto *mesh = item && !item->shaderProgram && !item->volume && !item->skin && !item->particles
          ? item->mesh.get() : nullptr;
      VisibilityPlacement placement;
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
        placement = visibilityPlacement(extractor, id, *item);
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
std::optional<Aabb> SceneExtractor::Impl::posedBounds(RenderItemId id, const RenderItem &it) {
  if (!it.skin->binding || it.skin->binding->empty()) return std::nullopt;
  const auto &binding = *it.skin->binding;
  const auto &mesh = *it.mesh;
  auto &cached = visibilityCache_->skinBounds[id];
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

  const auto pose = hanim::evaluatePose(binding, ctx_.geoProjection());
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

auto SceneExtractor::Impl::visibilityPlacement(const SceneExtractor &extractor, RenderItemId id,
                                               const RenderItem &it) -> VisibilityPlacement {
  VisibilityPlacement placement;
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
  } else if (const auto posed = it.skin && !it.particles ? posedBounds(id, it) : std::nullopt) {
    box = *posed;
  } else if (it.skin || it.particles) {
    const auto mesh = it.skin ? extractor.deformedMesh(id) : extractor.particleMesh(id);
    box = MeshBounds::compute(mesh);
    topology = mesh.topology;
  } else {
    auto &cache = *visibilityCache_;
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

void SceneExtractor::visiblePlacements(std::span<const ViewVolume> views,
                                       std::span<std::uint16_t> masks) const {
  if (views.empty() || views.size() > 16 || masks.size() < itemCount())
    throw std::invalid_argument("invalid visibility batch");
  std::fill_n(masks.begin(), itemCount(), 0);
  std::vector<Frustum> frusta;
  frusta.reserve(views.size());
  const auto glDepth = [](const ViewVolume &view) { return view.depth == ClipDepth::MinusOneToOne; };
  for (const auto &view : views) frusta.emplace_back(view.worldToClip, 1, 1, glDepth(view));
  impl_->prepareVisibility(*this);
  const auto &cache = *impl_->visibilityCache_;
  constexpr unsigned size = Impl::VisibilityBlock::size;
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
        visible = splatsVisible(view.worldToClip, item(id).worldTransform, world, *radius,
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

const MeshBuildOptions &SceneExtractor::meshOptions() const { return impl_->meshOptions_; }

const std::vector<RenderItemId> &SceneExtractor::transformDepsOf(const X3DNode *n) const {
  return Impl::depsOf(impl_->transformDeps_, n);
}

const std::vector<RenderItemId> &SceneExtractor::geomDepsOf(const X3DNode *n) const {
  return Impl::depsOf(impl_->geomDeps_, n);
}

const std::vector<RenderItemId> &SceneExtractor::materialDepsOf(const X3DNode *n) const {
  return Impl::depsOf(impl_->materialDeps_, n);
}

const std::vector<std::size_t> &SceneExtractor::lightsOf(RenderItemId id) const {
  return impl_->items_.at(id).lights;
}

const std::vector<LightDesc> &SceneExtractor::snapshotLights() const { return impl_->lights_; }

std::shared_ptr<const LightFrame> SceneExtractor::lightFrame() { return impl_->lightFrame(); }

const std::vector<LocalFogDesc> &SceneExtractor::snapshotLocalFogs() const {
  return impl_->localFogs_;
}

const X3DExecutionContext &SceneExtractor::context() const { return impl_->ctx_; }
const Scene &SceneExtractor::scene() const { return impl_->scene_; }

static bool headlightOf(const X3DNode *nav) {
  return !nav || geombounds::getField<bool>(*nav, "headlight", true);
}

bool SceneExtractor::headlight() const { return headlightOf(context().boundNavigationInfo()); }

CameraDesc SceneExtractor::camera() const { return camera(context().activeLayer()); }
CameraDesc SceneExtractor::camera(const X3DNode *layer) const {
  return Impl::handOut(context().cameraOf(layer, impl_->viewIndex_.value_or(0)), impl_->handedCameras_[layer]);
}

std::vector<LightDesc> SceneExtractor::lights() const { return lights(nullptr); }
std::vector<LightDesc> SceneExtractor::lights(const X3DNode *texture) const {
  return impl_->lights(texture);
}

std::vector<ProjectorDesc> SceneExtractor::projectors() { return impl_->projectors(); }

std::vector<EnvironmentLightDesc> SceneExtractor::environmentLights() {
  return impl_->environmentLights();
}

FogDesc SceneExtractor::fog() const { return fog(context().activeLayer()); }
FogDesc SceneExtractor::fog(const X3DNode *layer) const {
  return Impl::handOut(impl_->currentFog(layer), impl_->handedFogs_[layer]);
}

std::vector<RenderedTextureDesc> SceneExtractor::renderedTextures() const {
  return impl_->renderedTextures();
}

std::vector<GeneratedCubeMapDesc> SceneExtractor::generatedCubeMaps() {
  return impl_->generatedCubeMaps();
}

CameraDesc SceneExtractor::renderedCamera(const X3DNode *texture) const {
  return impl_->renderedCamera(texture);
}

std::vector<BoundingBoxDisplayDesc> SceneExtractor::boundingBoxDisplays() const {
  return impl_->boundingBoxDisplays();
}

const std::map<std::string, int> &SceneExtractor::skippedGeometryCounts() const {
  return impl_->skippedGeometry_;
}

const std::map<std::string, int> &SceneExtractor::failedGeometryCounts() const {
  return impl_->failedGeometry_;
}

const std::unordered_map<const X3DNode *, ResourceDiagnostic> &
SceneExtractor::geometryDiagnostics() const {
  return impl_->geometryDiagnostics_;
}

bool SceneExtractor::budgetExceeded() const { return impl_->budgetExceeded(); }

std::size_t SceneExtractor::droppedForSize() const { return impl_->sizeDropped_.size(); }

std::vector<TextureLoad> SceneExtractor::takeTextureLoads() {
  std::vector<TextureLoad> out;
  out.swap(impl_->textureLoads_);
  return out;
}

std::optional<TextureResolveStatus> SceneExtractor::probeTextureDecode(
    const std::shared_ptr<X3DNode> &texture, const std::string &url) {
  auto &impl = *impl_;
  const bool withBase = static_cast<bool>(impl.textureResolverWithBase_);
  if (!texture || (!withBase && (!impl.textureResolver_ ||
                                 impl.textureResolver_.target<NullTextureDecoder>())))
    return std::nullopt;
  TextureRef ref;
  ref.sourceNode = texture;
  const bool volume = dynamic_cast<const x3d::nodes::ImageTexture3D *>(texture.get()) != nullptr;
  if (volume) ref.source = TextureRef::Source::Tex3D;
  impl.setTextureBase(ref);
  const auto usable = [&](const TexturePixelResult &r) {
    return r.ready() && (!volume || (r.pixels && detail_texture3d::isDecodedVolume(*r.pixels)));
  };
  const auto key = textureMemoKey(url, ref, withBase);
  if (const auto hit = impl.textureMemo_.find(key);
      hit != impl.textureMemo_.end() && usable(hit->second))
    return TextureResolveStatus::Ready;
  const TexturePixelResult result =
      withBase ? impl.textureResolverWithBase_(url, ref.baseUrl) : impl.textureResolver_(url);
  if (usable(result)) {
    impl.textureMemo_.emplace(key, result);
    return TextureResolveStatus::Ready;
  }
  return result.pending() ? TextureResolveStatus::Pending : TextureResolveStatus::Failed;
}

// A smooth mesh can use the same source-order pass as authored skin normals.
// Reject splits (including signed zeros) and coordinates outside the binding.
static std::vector<SFVec3f> gatherSkinNormals(const MeshData &mesh, std::size_t count) {
  std::vector<SFVec3f> normals(count);
  std::vector<bool> seen(count);
  for (std::size_t i = 0; i < mesh.normals.size(); ++i) {
    const auto coord = mesh.sourceCoordIndex[i];
    if (coord >= count) return {};
    if (seen[coord] && std::memcmp(&normals[coord], &mesh.normals[i], sizeof(SFVec3f)) != 0)
      return {};
    normals[coord] = mesh.normals[i];
    seen[coord] = true;
  }
  return normals;
}

// Which normals a skin item deforms (ADR-0055). `sourceNormals` names one
// normal per binding source when every corner of a source shares it, so the
// CPU path skins sources and gathers; otherwise each corner is skinned.
struct SceneExtractor::SkinNormals {
  bool skin = false;
  bool authored = false;
  const std::vector<SFVec3f> *sourceNormals = nullptr;
};

SceneExtractor::SkinNormals SceneExtractor::skinNormalsOf(const RenderItem &rec) const {
  const auto &mesh = *rec.mesh;
  const auto &binding = *rec.skin->binding;
  SkinNormals result;
  result.authored = !binding.bindNormals.empty() &&
                    mesh.sourceNormalIndex.size() == mesh.positions.size();
  result.skin = mesh.normals.size() == mesh.positions.size() &&
                mesh.sourceCoordIndex.size() == mesh.positions.size() &&
                (result.authored || mesh.hasNormals);
  const auto count = binding.bindPositions.size();
  if (result.skin && count < mesh.normals.size()) {
    if (result.authored) {
      if (binding.bindNormals.size() == count && mesh.sourceNormalIndex == mesh.sourceCoordIndex)
        result.sourceNormals = &binding.bindNormals;
    } else if (auto raw = impl_->rawMeshCache_.find(rec.geometry.node);
               raw != impl_->rawMeshCache_.end() && raw->second.mesh == rec.mesh) {
      // Derived only from this immutable mesh. Eviction drops both together.
      auto &cached = raw->second.skinNormals;
      if (!cached)
        cached = std::make_shared<const std::vector<SFVec3f>>(gatherSkinNormals(mesh, count));
      if (cached->size() == count) result.sourceNormals = cached.get();
    }
  }
  return result;
}

MeshData SceneExtractor::deformedMesh(RenderItemId id) const {
  const RenderItem &rec = item(id);
  const auto &mesh = *rec.mesh;
  MeshData out = mesh;
  if (!rec.skin) return out;
  const auto &binding = *rec.skin->binding;
  if (binding.empty()) return out;
  const auto pose = hanim::evaluatePose(binding, context().geoProjection());
  const auto [skinNormals, authored, sourceNormals] = skinNormalsOf(rec);
  std::vector<SFVec3f> positions, normals;
  if (sourceNormals) normals = *sourceNormals;
  hanim::detail::deformSources(binding, pose, positions, sourceNormals ? &normals : nullptr);
  for (std::size_t i = 0; i < out.positions.size() && i < mesh.sourceCoordIndex.size(); ++i) {
    const auto coord = mesh.sourceCoordIndex[i];
    if (coord >= positions.size()) continue;
    out.positions[i] = positions[coord];
    if (sourceNormals) out.normals[i] = normals[coord];
  }
  // Remaining corner normals follow the influences of the corner's
  // coordinate, even when two corners share a normal (ADR-0055).
  if (skinNormals && !sourceNormals) {
    std::vector<Mat4> inversePalette;
    inversePalette.reserve(pose.palette.size());
    for (const auto &matrix : pose.palette) inversePalette.push_back(matrix.inverse());
    for (std::size_t i = 0; i < out.normals.size(); ++i) {
      if (authored && mesh.sourceNormalIndex[i] < binding.bindNormals.size())
        out.normals[i] = hanim::detail::deformCornerNormal(
            binding, inversePalette, mesh.sourceCoordIndex[i], mesh.sourceNormalIndex[i]);
      else
        out.normals[i] = hanim::detail::deformNormalWithCoordinate(
            binding, inversePalette, mesh.sourceCoordIndex[i], mesh.normals[i]);
    }
  }
  // Tangents (X3D 4.1) follow the surface: skinned by the palette itself,
  // keeping the authored bitangent sign in w.
  if (out.hasTangents && mesh.sourceCoordIndex.size() == out.tangents.size()) {
    for (std::size_t i = 0; i < out.tangents.size(); ++i) {
      const SFVec4f &t = mesh.tangents[i];
      const SFVec3f d = hanim::detail::deformTangentWithCoordinate(
          binding, pose.palette, mesh.sourceCoordIndex[i], SFVec3f{t.x, t.y, t.z});
      out.tangents[i] = SFVec4f{d.x, d.y, d.z, t.w};
    }
  }
  return out;
}

SceneExtractor::SkinStream SceneExtractor::skinStream(RenderItemId id) const {
  const RenderItem &rec = item(id);
  SkinStream out;
  if (!rec.skin || !rec.mesh || rec.skin->binding->empty()) return out;
  out.binding = rec.skin->binding;
  const auto &mesh = *rec.mesh;
  const auto &binding = *out.binding;
  const auto [skinNormals, authored, sourceNormals] = skinNormalsOf(rec);
  const auto count = binding.bindPositions.size();
  out.cornerSource.assign(mesh.positions.size(), kKeepCorner);
  for (std::size_t i = 0; i < mesh.positions.size() && i < mesh.sourceCoordIndex.size(); ++i)
    if (mesh.sourceCoordIndex[i] < count) out.cornerSource[i] = mesh.sourceCoordIndex[i];
  if (!skinNormals) return out;
  // The same normal each branch of deformedMesh skins for the corner.
  out.cornerNormal = mesh.normals;
  for (std::size_t i = 0; i < out.cornerNormal.size(); ++i) {
    const auto coord = mesh.sourceCoordIndex[i];
    if (sourceNormals) {
      if (coord < count) out.cornerNormal[i] = (*sourceNormals)[coord];
    } else if (authored && mesh.sourceNormalIndex[i] < binding.bindNormals.size()) {
      out.cornerNormal[i] = binding.bindNormals[mesh.sourceNormalIndex[i]];
    }
  }
  return out;
}

SceneExtractor::SkinFrame SceneExtractor::skinFrame(RenderItemId id) const {
  const RenderItem &rec = item(id);
  SkinFrame out;
  if (!rec.skin || rec.skin->binding->empty()) return out;
  const auto &binding = *rec.skin->binding;
  auto pose = hanim::evaluatePose(binding, context().geoProjection());
  out.normalPalette.reserve(pose.palette.size());
  for (const auto &matrix : pose.palette) {
    const Mat4 inverse = matrix.inverse();
    Mat4 transposed;
    for (int col = 0; col < 4; ++col)
      for (int row = 0; row < 4; ++row) transposed.m[col * 4 + row] = inverse.m[row * 4 + col];
    out.normalPalette.push_back(transposed);
  }
  if (!binding.displacers.empty()) {
    const auto count = binding.bindPositions.size();
    out.preOffset.assign(count, SFVec3f{0, 0, 0});
    out.postOffset.assign(count, SFVec3f{0, 0, 0});
    for (std::size_t d = 0; d < binding.displacers.size() && d < pose.displacerWeight.size(); ++d) {
      const auto &item = binding.displacers[d];
      const bool humanoid = item.joint == hanim::JointDisplacer::kHumanoid;
      if (!humanoid && item.joint >= pose.jointMatrix.size()) continue;
      for (std::size_t k = 0; k < item.index.size() && k < item.displacement.size(); ++k) {
        if (item.index[k] >= count) continue;
        if (humanoid)
          out.preOffset[item.index[k]] = vec3::add(
              out.preOffset[item.index[k]], vec3::scale(item.displacement[k], pose.displacerWeight[d]));
        else
          out.postOffset[item.index[k]] = vec3::add(
              out.postOffset[item.index[k]],
              vec3::scale(pose.jointMatrix[item.joint].transformDirection(item.displacement[k]),
                          pose.displacerWeight[d]));
      }
    }
  }
  hanim::detail::deformSources(binding, pose, out.posedPositions, nullptr);
  out.palette = std::move(pose.palette);
  return out;
}

Mat4 SceneExtractor::entryMatrixOf(const X3DNode *n) const {
  auto it = impl_->entryMatrix_.find(n);
  return it == impl_->entryMatrix_.end() ? Mat4::identity() : it->second;
}

std::shared_ptr<const LightFrame> SceneExtractor::Impl::lightFrame() {
  if (lightFrame_ && !lightFrameDirty_) return lightFrame_;
  lightFrameDirty_ = false;
  auto frame = std::make_shared<LightFrame>();
  frame->lights = lights_;
  frame->setOf.assign(items_.size(), LightFrame::kNoSet);
  std::map<std::vector<std::uint32_t>, std::uint32_t> index;
  for (RenderItemId id = 0; id < items_.size(); ++id) {
    if (!liveIds_.count(id)) continue;
    std::vector<std::uint32_t> set;
    set.reserve(items_[id].lights.size());
    for (std::size_t li : items_[id].lights) set.push_back(static_cast<std::uint32_t>(li));
    auto [it, inserted] =
        index.try_emplace(std::move(set), static_cast<std::uint32_t>(frame->sets.size()));
    if (inserted) frame->sets.push_back(it->first);
    frame->setOf[id] = it->second;
  }
  if (lightFrame_ && lightFrame_->lights == frame->lights &&
      lightFrame_->sets == frame->sets && lightFrame_->setOf == frame->setOf)
    return lightFrame_;
  frame->revision = ++lightFrameRevision_;
  lightFrame_ = std::move(frame);
  return lightFrame_;
}

std::vector<LightDesc> SceneExtractor::Impl::lights(const X3DNode *renderedTexture) const {
  LightSystem ls = lightSystem();
  std::vector<LightDesc> out = ls.collect(scene_, ctx_.geoProjection(), eyeWorld(),
                                          upWorld());
  out.erase(std::remove_if(out.begin(), out.end(), [&](const LightDesc &light) {
    return rendered::sceneOfPath(light.path) != renderedTexture;
  }), out.end());
  return out;
}

std::vector<ProjectorDesc> SceneExtractor::Impl::projectors() {
  LightSystem ls = lightSystem();
  WalkBudget budget(meshOptions_.maxWalkVisits);
  std::vector<ProjectorDesc> out = ls.collectProjectors(
      scene_, ctx_.geoProjection(), budget, eyeWorld(),
      upWorld());
  for (ProjectorDesc &p : out) {
    std::vector<TextureRef> refs{std::move(p.texture)};
    resolveTextures(refs);
    recordTextureLoads(refs); // ImageTexture width/height -> aspectRatio output
    p.texture = std::move(refs.front());
    if (p.texture.resolvedPixels.ready()) {
      const TexturePixels &px = *p.texture.resolvedPixels.pixels;
      if (px.width > 0 && px.height > 0) {
        p.aspectRatio = static_cast<float>(px.width) / static_cast<float>(px.height);
        p.updateProjection();
      }
    }
  }
  return out;
}

std::vector<EnvironmentLightDesc> SceneExtractor::Impl::environmentLights() {
  LightSystem ls = lightSystem();
  WalkBudget budget(meshOptions_.maxWalkVisits);
  std::vector<EnvironmentLightDesc> out = ls.collectEnvironmentLights(
      scene_, ctx_.geoProjection(), budget, eyeWorld(), upWorld());
  for (EnvironmentLightDesc &L : out) {
    std::vector<TextureRef> refs{std::move(L.diffuseTexture), std::move(L.specularTexture)};
    resolveTextures(refs);
    L.diffuseTexture = std::move(refs[0]);
    L.specularTexture = std::move(refs[1]);
  }
  return out;
}

BackgroundDesc SceneExtractor::background() const {
  BackgroundDesc out = currentBackground();
  impl_->handedBackgroundRevision_ = out.revision;
  return out;
}

BackgroundDesc SceneExtractor::currentBackground() const {
  const std::uint64_t revision = impl_->refreshBackground();
  BackgroundDesc out = impl_->publishedBackground_;
  out.revision = revision;
  out.backgroundChanged = revision != impl_->handedBackgroundRevision_;
  return out;
}

BackgroundDesc SceneExtractor::background(const X3DNode *layer) const {
  if (layer == context().activeLayer()) return background();
  return Impl::handOut(impl_->computeBackground(layer), impl_->handedBackgrounds_[layer]);
}

std::uint64_t SceneExtractor::Impl::refreshBackground() const {
  BackgroundDesc bg = computeBackground(ctx_.activeLayer());
  if (backgroundRevision_ == 0 || !bg.sameValue(publishedBackground_)) {
    publishedBackground_ = std::move(bg);
    ++backgroundRevision_;
  }
  return backgroundRevision_;
}

BackgroundDesc SceneExtractor::Impl::computeBackground(const X3DNode *layer) const {
  const X3DNode *b = ctx_.boundBackground(layer);
  return backgroundOf(b, b ? ctx_.worldTransformAny(b) : Mat4::identity());
}

BackgroundDesc SceneExtractor::Impl::backgroundOf(const X3DNode *b, Mat4 world) const {
  BackgroundDesc bg;
  if (b) {
    bg.node = b;
    if (orthonormalizeRotation(world)) {
      world.m[3] = world.m[7] = world.m[11] = 0.0f;
      world.m[12] = world.m[13] = world.m[14] = 0.0f;
      world.m[15] = 1.0f;
      bg.orientation = world;
    }
    bg.skyColor = geombounds::getField<std::vector<SFColor>>(*b, "skyColor", {});
    bg.skyAngle = geombounds::getField<std::vector<float>>(*b, "skyAngle", {});
    bg.groundColor =
        geombounds::getField<std::vector<SFColor>>(*b, "groundColor", {});
    bg.groundAngle =
        geombounds::getField<std::vector<float>>(*b, "groundAngle", {});
    bg.transparency = geombounds::getField<float>(*b, "transparency", 0.0f);
    // Panorama faces (§24.4.1 *Url lists, §24.4.5 *Texture nodes).
    const bool textured = dynamic_cast<const x3d::nodes::TextureBackground *>(b) != nullptr;
    TextureRef *faces[] = {&bg.front, &bg.back, &bg.left, &bg.right, &bg.top, &bg.bottom};
    const char *names[] = {"front", "back", "left", "right", "top", "bottom"};
    const std::string backgroundBase = textured ? baseUrl_ : baseUrlOf(b);
    for (int i = 0; i < 6; ++i) {
      if (textured) {
        *faces[i] = matsys::refOf(geombounds::getNode(*b, (std::string(names[i]) + "Texture").c_str()),
                          TextureRef::Slot::BaseColor);
      } else {
        faces[i]->source = TextureRef::Source::Url;
        faces[i]->url = geombounds::getField<MFString>(*b, (std::string(names[i]) + "Url").c_str(), {});
      }
      setTextureBase(*faces[i]);
      if (!textured) faces[i]->baseUrl = backgroundBase;
    }
    std::vector<TextureRef> refs;
    refs.reserve(6);
    for (TextureRef *face : faces) refs.push_back(std::move(*face));
    // Faces already carry their base: a Background's own provenance, or a
    // TextureBackground child's. Skip resolveTextures(), which would
    // overwrite the Background base with its face nodes' (none).
    configureTextureRefresh();
    applyTextureRefresh(refs);
    resolveTextureRefs(refs, textureResolver_, &textureMemo_, textureResolverWithBase_,
                       &staleTextures_, ctx_.findSystem<UrlRefreshSystem>());
    recordTextureLoads(refs);
    for (int i = 0; i < 6; ++i) *faces[i] = std::move(refs[i]);
  }
  return bg;
}

std::vector<RenderedTextureDesc> SceneExtractor::Impl::renderedTextures() const {
  std::vector<RenderedTextureDesc> out;
  const auto *schedule = ctx_.findSystem<RenderedTextureSystem>();
  for (auto it = renderedTextureNodes_.rbegin(); it != renderedTextureNodes_.rend(); ++it) {
    const X3DNode *t = *it;
    RenderedTextureDesc d;
    d.node = t;
    d.width = std::max(1, geombounds::getField<int>(*t, "width", 128));
    d.height = std::max(1, geombounds::getField<int>(*t, "height", 128));
    d.colorDepth = std::clamp(geombounds::getField<int>(*t, "colorDepth", 4), 1, 4);
    // §18.4.7 dimensions (width, height, components) replaces the three fields
    // above once it differs from its default [128 128 4].
    const auto dims = geombounds::getField<std::vector<int>>(*t, "dimensions", {128, 128, 4});
    if (dims != std::vector<int>{128, 128, 4}) {
      if (dims.size() > 0) d.width = std::max(1, dims[0]);
      if (dims.size() > 1) d.height = std::max(1, dims[1]);
      if (dims.size() > 2) d.colorDepth = std::clamp(dims[2], 1, 4);
    }
    d.depthMap = geombounds::getField<bool>(*t, "depthMap", false);
    d.camera = renderedCamera(t);
    if (auto bg = findInRenderedScene(t, [](const X3DNode &n) {
          return x3d::nodes::X3DInterfaceRegistry::nodeImplements(
              &n, x3d::nodes::InterfaceId::X3DBackgroundNode);
        }))
      d.background = backgroundOf(bg->back(), frameAlong(*bg));
    d.background = handOut(std::move(d.background), handedBackgrounds_[t]);
    if (auto f = findInRenderedScene(t, [](const X3DNode &n) { return n.nodeTypeName() == "Fog"; }))
      d.fog = fogOf(f->back(), frameAlong(*f));
    d.fog = handOut(d.fog, handedFogs_[t]);
    if (auto nav = findInRenderedScene(
            t, [](const X3DNode &n) { return n.nodeTypeName() == "NavigationInfo"; }))
      d.headlight = headlightOf(nav->back());
    RenderedTextureSystem::Capture capture;
    if (schedule) capture = schedule->capture(t);
    else capture.render = geombounds::getField<bool>(*t, "enabled", true);
    d.render = capture.render;
    if (capture.write) {
      d.output.write = true;
      d.output.frame = capture.frame;
      d.output.baseUrl = baseUrlOf(t);
      const bool numbered = !geombounds::getField<bool>(*t, "replaceImage", true);
      for (const std::string &url : geombounds::getField<MFString>(*t, "url", {}))
        d.output.urls.push_back(numbered ? numberedUrl(url, capture.frame) : url);
    }
    out.push_back(std::move(d));
  }
  return out;
}

std::vector<GeneratedCubeMapDesc> SceneExtractor::Impl::generatedCubeMaps() {
  std::vector<GeneratedCubeMapDesc> out;
  const auto entry = [&](const TextureRef::GeneratedCube &g) -> GeneratedCubeMapDesc * {
    for (GeneratedCubeMapDesc &d : out)
      if (d.node == g.node) return &d;
    GeneratedCubeMapDesc d;
    d.node = g.node;
    d.update = g.update;
    d.size = g.size;
    d.render = g.update != "NONE";
    out.push_back(std::move(d));
    return nullptr;
  };
  // EnvironmentLights draw their cubes from their own origin.
  {
    LightSystem ls = lightSystem();
    WalkBudget budget(meshOptions_.maxWalkVisits);
    for (const EnvironmentLightDesc &L : ls.collectEnvironmentLights(
             scene_, ctx_.geoProjection(), budget, eyeWorld(), upWorld()))
      for (const TextureRef *r : {&L.diffuseTexture, &L.specularTexture})
        if (r->generatedCube.node && !entry(r->generatedCube)) out.back().worldOrigin = L.worldOrigin;
  }
  std::vector<RenderItemId> ids(liveIds_.begin(), liveIds_.end());
  std::sort(ids.begin(), ids.end());
  for (RenderItemId id : ids) {
    const RenderItem &it = items_.at(id);
    std::vector<const X3DNode *> sampled;
    const std::function<void(const std::vector<TextureRef> &)> scan =
        [&](const std::vector<TextureRef> &refs) {
          for (const TextureRef &r : refs) {
            if (r.generatedCube.node &&
                std::find(sampled.begin(), sampled.end(), r.generatedCube.node) == sampled.end()) {
              sampled.push_back(r.generatedCube.node);
              GeneratedCubeMapDesc *d = entry(r.generatedCube);
              if (!d) {
                d = &out.back();
                d->worldOrigin = it.worldTransform.transformPoint({0.0f, 0.0f, 0.0f});
              }
              d->users.push_back(id);
            }
            scan(r.multiStages);
          }
        };
    scan(it.material.textures);
    if (it.material.backMaterial) scan(it.material.backMaterial->textures);
    if (it.shaderProgram)
      for (const auto &field : it.shaderProgram->fields) scan(field.textures);
  }
  return out;
}

std::vector<FontLibraryDesc> SceneExtractor::fontLibraries() const {
  std::vector<FontLibraryDesc> out;
  for (const X3DNode *n : impl_->fontLibraryNodes_) {
    if (!geombounds::getField<bool>(*n, "load", true)) continue;
    FontLibraryDesc d;
    d.node = n;
    d.family = geombounds::getField<std::string>(*n, "family", {});
    d.urls = geombounds::getField<MFString>(*n, "url", {});
    d.baseUrl = impl_->baseUrlOf(n);
    if (const auto *refresh = context().findSystem<UrlRefreshSystem>())
      d.refreshGeneration = refresh->generation(n);
    out.push_back(std::move(d));
  }
  return out;
}

std::vector<GeoMetadataDesc> SceneExtractor::geoMetadata() const {
  std::vector<GeoMetadataDesc> result;
  x3d::runtime::detail::forEachNode(scene(), [&](X3DNode *node) {
    const auto *metadata = dynamic_cast<const nodes::GeoMetadata *>(node);
    if (!metadata) return;
    GeoMetadataDesc entry;
    entry.node = metadata;
    entry.description = metadata->getDescription();
    entry.urls = metadata->getUrl();
    entry.load = metadata->getLoad();
    entry.baseUrl = impl_->baseUrlOf(metadata);
    for (const auto &target : metadata->getData())
      if (target) entry.data.push_back(target.get());

    entry.summary = geo::metadataSummary(*metadata);
    result.push_back(std::move(entry));
  });
  return result;
}

AssetResult SceneExtractor::resolveGeoMetadata(const nodes::GeoMetadata &metadata,
                                               std::size_t *chosen) const {
  const auto &urls = metadata.getUrl();
  if (chosen) *chosen = urls.size();
  if (urls.empty()) return AssetResult::makeFailed();
  if (!metadata.getLoad() || !impl_->resourceResolver_) return AssetResult::makePending();
  return resolveCandidates(*impl_->resourceResolver_, urls,
                           {{}, impl_->baseUrlOf(&metadata), AssetKind::Metadata, &metadata, "url"},
                           chosen);
}

std::string SceneExtractor::numberedUrl(const std::string &url, int frame) {
  const std::size_t slash = url.find_last_of('/');
  const std::size_t dot = url.find_last_of('.');
  const std::size_t cut =
      dot != std::string::npos && (slash == std::string::npos || dot > slash) ? dot : url.size();
  return url.substr(0, cut) + std::to_string(frame) + url.substr(cut);
}

CameraDesc SceneExtractor::Impl::renderedCamera(const X3DNode *texture) const {
  auto found = findInRenderedScene(texture, [](const X3DNode &n) {
    return x3d::nodes::X3DInterfaceRegistry::nodeImplements(
        &n, x3d::nodes::InterfaceId::X3DViewpointNode);
  });
  if (!found) return handOut(ctx_.cameraOf(ctx_.activeLayer()), handedCameras_[texture]);
  const X3DNode *vp = found->back();
  const auto nav = findInRenderedScene(
      texture, [](const X3DNode &n) { return n.nodeTypeName() == "NavigationInfo"; });
  CameraDesc cam;
  cam.viewMatrix = (frameAlong(*found) * ctx_.viewpointLocalPose(*vp)).inverse();
  X3DExecutionContext::applyViewpointProjection(cam, vp, nav ? nav->back() : nullptr);
  return handOut(cam, handedCameras_[texture]);
}

Mat4 SceneExtractor::Impl::frameAlong(const PathKey &path) const {
  Mat4 world = Mat4::identity();
  for (const X3DNode *n : path)
    if (TransformSystem::isTransform(n))
      world = world * TransformSystem::localMatrix(n, ctx_.geoProjection());
  return world;
}

LightSystem SceneExtractor::Impl::lightSystem() const {
  LightSystem ls;
  ls.forcedLodLevels = &ctx_.forcedLodLevels(viewIndex_);
  ls.renderedView = [this](const X3DNode *texture) {
    return std::make_pair(eyeWorld(texture), upWorld(texture));
  };
  if (selectedEye_ && ctx_.layerIndex().layerSet())
    ls.placementView = [this](const PathKey &path) { return std::pair{eyeWorld(path), upWorld(path)}; };
  if (census_.valid && census_.revision == ctx_.sceneTopologyRevision()) {
    if (census_.lights) ls.lightPaths = &census_.lightOrFogSubtrees;
    ls.renderedTextures = census_.renderedTextures;
  }
  return ls;
}

LocalFogSystem SceneExtractor::Impl::localFogSystem() const {
  LocalFogSystem fog;
  fog.renderedEye = [this](const X3DNode *texture) { return eyeWorld(texture); };
  fog.forcedLodLevels = &ctx_.forcedLodLevels(viewIndex_);
  if (selectedEye_)
    fog.placementView = [this](const PathKey &path) { return std::pair{eyeWorld(path), upWorld(path)}; };
  return fog;
}

FogDesc SceneExtractor::Impl::fogOf(const X3DNode *n, const Mat4 &world) const {
  FogDesc f;
  if (n) {
    f.color = geombounds::getField<SFColor>(*n, "color", SFColor{1.0f, 1.0f, 1.0f});
    // fogType is an SFEnum; read its token to stay decoupled from the
    // generated enum-class type (enumToken in FieldRead.hpp).
    const std::string tok = enumToken(*n, "fogType", "LINEAR");
    f.fogType = (tok == "EXPONENTIAL") ? FogDesc::Type::Exponential
                                       : FogDesc::Type::Linear;
    f.visibilityRange =
        geombounds::getField<float>(*n, "visibilityRange", 0.0f);
    LocalFogSystem::resolveDistanceFrame(world, f.visibilityRange, f.worldToFogDistance);
  }
  return f;
}

FogDesc SceneExtractor::Impl::currentFog(const X3DNode *layer) const {
  const X3DNode *n = ctx_.boundFog(layer);
  return fogOf(n, n ? ctx_.worldTransformAny(n) : Mat4::identity());
}

CameraDesc SceneExtractor::Impl::handOut(CameraDesc value, std::optional<CameraDesc> &last) {
  value.cameraChanged = !last || !value.sameValue(*last);
  last = value;
  return value;
}

FogDesc SceneExtractor::Impl::handOut(FogDesc value, std::optional<FogDesc> &last) {
  value.fogChanged = !last || !value.sameValue(*last);
  last = value;
  return value;
}

BackgroundDesc SceneExtractor::Impl::handOut(BackgroundDesc value, std::optional<BackgroundDesc> &last) {
  value.backgroundChanged = !last || !value.sameValue(*last);
  last = value;
  return value;
}

template <class Mesh>
const Aabb &SceneExtractor::Impl::boxOf(const std::shared_ptr<const Mesh> &mesh) {
  if (meshBoxes_.size() >= meshBoxSweep_) {
    std::erase_if(meshBoxes_, [](const auto &entry) { return entry.second.owner.expired(); });
    meshBoxSweep_ = std::max<std::size_t>(256, 2 * meshBoxes_.size());
  }
  auto [entry, inserted] = meshBoxes_.try_emplace(mesh.get());
  auto &[owner, box] = entry->second;
  if (inserted || owner.expired()) {
    if constexpr (std::is_same_v<Mesh, PackedMesh>)
      box = PackedMeshView(*mesh).computeBounds();
    else
      box = MeshBounds::compute(*mesh);
    owner = mesh;
  }
  return box;
}

Aabb SceneExtractor::localBounds(RenderItemId id) const {
  const RenderItem &it = item(id);
  if (it.particles) return context().localBounds(it.path.back());
  if (it.geometry_ext.is_packed()) {
    // A resolver may fill PackedMesh::bounds; otherwise read the slab.
    const PackedMeshRef &packed = it.geometry_ext.packed;
    return packed->bounds.empty ? impl_->boxOf(packed) : packed->bounds;
  }
  return impl_->boxOf(it.mesh);
}

Aabb SceneExtractor::sceneWorldBounds() const {
  Aabb out; // empty == union identity.
  for (RenderItemId id : liveIds_) {
    const RenderItem &it = impl_->items_[id];
    if (it.renderedTexture) continue; // drawn into a texture, not the world
    // Not the live particles: they move every tick, and so would a fitted camera.
    const Aabb local = it.particles ? impl_->boxOf(it.mesh) : localBounds(id);
    if (!local.empty) out.unionWith(local.transformed(it.worldTransform));
  }
  return out;
}

bool SceneExtractor::visitVisiblePlacements(const VisiblePlacementVisitor &visit) const {
  return Impl::visitVisiblePlacements(context(), visit, &scene(),
                                      WalkBudget(meshOptions().maxWalkVisits, &meshOptions().budget),
                                      impl_.get());
}

bool SceneExtractor::Impl::visitVisiblePlacements(const X3DExecutionContext &ctx,
                                            const VisiblePlacementVisitor &visit,
                                            const Scene *scene, WalkBudget budget, const Impl *feed) {
  PathKey path;
  auto peers = scene ? protoPeersInSceneOrder(*scene) : ProtoPeersByPrimary{};
  if (scene)
    if (const auto *inlines = ctx.findSystem<InlineRuntimeSystem>())
      inlines->visitActiveGeoLodTiles([&](const auto *, const Scene &tile) {
        peers.merge(protoPeersInSceneOrder(tile));
      });
  const auto withPeers = [&](auto &self, const X3DNode *node, auto &seen,
                             const auto &emit, std::size_t depth = 0) -> void {
    if (!node || !seen.insert(node).second || budget.tripped) return;
    if (depth >= kMaxNestingDepth) { budget.tripped = true; return; }
    emit(node);
    if (const auto found = peers.find(node); found != peers.end())
      for (const auto *peer : found->second) self(self, peer, seen, emit, depth + 1);
  };
  std::unordered_map<const X3DNode *, SFVec3f> eyes;
  const auto &levels = ctx.forcedLodLevels(feed ? feed->viewIndex_ : std::nullopt);
  const auto walk = [&](auto &self, const X3DNode *node, Mat4 here, const X3DNode *layer,
                        bool inSkin, bool inLayout) -> void {
    if (scene && node && path.size() >= kMaxNestingDepth) { budget.tripped = true; return; }
    if (!node || !budget.spend() || path.size() >= kMaxNestingDepth ||
        std::find(path.begin(), path.end(), node) != path.end() ||
        !geombounds::getField<bool>(*node, "visible", true) || zeroScale(node))
      return;

    path.push_back(node);
    auto [view, firstOnLayer] = eyes.try_emplace(layer);
    const auto *selected = feed && feed->selectedEye_ && layer == ctx.activeLayer()
        ? &*feed->selectedEye_ : nullptr;
    if (firstOnLayer) view->second = selected ? selected->position : ctx.cameraWorldPosition(layer);
    const SFVec3f eye = view->second;
    inLayout = inLayout || layout::isLayoutFrame(node);
    if (inLayout) {
      here = ctx.layoutPathFrame(path, node, selected);
    } else if (TransformSystem::isTransform(node)) {
      here = here * TransformSystem::localMatrix(node, ctx.geoProjection());
    } else if (const auto *billboard = dynamic_cast<const x3d::nodes::Billboard *>(node)) {
      here = here * billboardLocalMatrix(here, eye, selected ? selected->up : ctx.cameraWorldUp(layer),
                                         billboard->getAxisOfRotation());
    }

    if (visit(path, here, layer, inSkin)) {
      std::unordered_set<const X3DNode *> siblings;
      visitPlacementChildren(*node, here, path, eye, levels, false, ctx.inlineScenes(),
          [&](const X3DNode *child, PlacementBranch branch) {
            const auto *childLayer = path.size() == 1 && layering::isLayerSet(node)
                ? child : layer;
            const auto emit = [&](const X3DNode *sibling) {
              self(self, sibling, here, childLayer, inSkin || branch == PlacementBranch::Skin, inLayout);
            };
            if (scene) withPeers(withPeers, child, siblings, emit);
            else emit(child);
          });
    }
    path.pop_back();
  };

  const auto *layerSet = ctx.layerIndex().layerSet();
  const bool drawLayerZero = layering::rendered(layerSet, nullptr);
  const auto emitRoot = [&](const X3DNode *root) {
    if (root == layerSet || drawLayerZero) walk(walk, root, Mat4::identity(), nullptr, false, false);
  };
  if (scene) {
    std::unordered_set<const X3DNode *> roots;
    for (const auto &root : scene->rootNodes) withPeers(withPeers, root.get(), roots, emitRoot);
  } else {
    for (const X3DNode *root : ctx.sceneRoots()) emitRoot(root);
  }
  return !budget.tripped;
}

Aabb SceneExtractor::visibleGeometryBounds(const X3DExecutionContext &ctx) {
  Aabb result;
  std::map<std::pair<const X3DNode *, const X3DNode *>, Aabb> boundsByGeometry;
  const auto boundsOf = [&](const X3DNode *geom, const PathKey &path) -> const Aabb & {
    const auto *owner = Impl::displacingCoordOwner(geom, path);
    auto [entry, inserted] = boundsByGeometry.try_emplace({geom, owner});
    Aabb &bounds = entry->second;
    if (!inserted) return bounds;
    if (!owner) {
      bounds = dynamic_cast<const x3d::nodes::Text *>(geom)
          ? ctx.localBounds(geom) : localGeometryBounds(geom, ctx.geoProjection());
    }
    if (bounds.empty) {
      MeshBuildOptions options;
      options.hanimCoordOwner = owner;
      const auto mesh = buildLocalMesh(geom, ctx.geoProjection(), options);
      for (const auto &point : mesh.positions) bounds.expand(point);
    }
    return bounds;
  };

  Impl::visitVisiblePlacements(ctx, [&](const PathKey &path, const Mat4 &here, const X3DNode *, bool inSkin) {
    const auto *node = path.back();
    if (dynamic_cast<const x3d::nodes::ParticleSystem *>(node)) {
      result.unionWith(ctx.localBounds(node).transformed(here));
      return false;
    }
    const auto geometry = geombounds::sfGeometry(*node);
    const bool directSkinGeometry = inSkin && recognizedGeometryType(node->nodeTypeName()) &&
        std::none_of(path.begin(), path.end() - 1, [](const X3DNode *ancestor) {
          return dynamic_cast<const x3d::nodes::Shape *>(ancestor) != nullptr;
        });
    if (geometry) result.unionWith(boundsOf(geometry.get(), path).transformed(here));
    else if (isVolumeData(node) || dynamic_cast<const x3d::nodes::GaussianSplats *>(node) ||
             directSkinGeometry)
      result.unionWith(boundsOf(node, path).transformed(here));
    return true;
  });
  return result;
}

X3DExecutionContext::SoundPlacements SceneExtractor::visibleSoundPlacements(const X3DExecutionContext &ctx) {
  X3DExecutionContext::SoundPlacements result;
  Impl::visitVisiblePlacements(ctx, [&](const PathKey &path, const Mat4 &here, const X3DNode *layer, bool) {
    const auto *node = path.back();
    if (dynamic_cast<const x3d::nodes::Sound *>(node)) {
      result.try_emplace(node, X3DExecutionContext::SoundPlacement{here, layer});
      return false;
    }
    return !dynamic_cast<const x3d::nodes::ParticleSystem *>(node);
  });
  return result;
}

std::vector<X3DExecutionContext::SoundInstance>
SceneExtractor::visibleSoundInstances(const X3DExecutionContext &ctx) {
  std::vector<X3DExecutionContext::SoundInstance> result;
  Impl::visitVisiblePlacements(ctx, [&](const PathKey &path, const Mat4 &here, const X3DNode *layer, bool) {
    const auto *node = path.back();
    if (dynamic_cast<const x3d::nodes::Sound *>(node) ||
        dynamic_cast<const x3d::nodes::SpatialSound *>(node)) {
      result.push_back({path, {here, layer}});
      return false;
    }
    return !dynamic_cast<const x3d::nodes::ParticleSystem *>(node);
  });
  return result;
}

std::vector<BoundingBoxDisplayDesc> SceneExtractor::Impl::boundingBoxDisplays() const {
  struct Entry {
    BoundingBoxDisplayDesc desc;
    Aabb computed;
  };
  std::vector<Entry> entries;
  PathKey path;
  std::vector<Mat4> localFrames;
  std::vector<std::size_t> computedScopes;
  WalkBudget budget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
  std::map<std::pair<const X3DNode *, const X3DNode *>, Aabb> hiddenBounds;

  const auto meshBounds = [](const MeshData &mesh) {
    Aabb bounds;
    for (const SFVec3f &point : mesh.positions) bounds.expand(point);
    return bounds;
  };
  const auto boundsAt = [&](const X3DNode *node, bool inSkin) -> Aabb {
    if (dynamic_cast<const x3d::nodes::ParticleSystem *>(node))
      return ctx_.localBounds(node);

    const auto item = findPath(path, PathKeyHash{}(path));
    if (item != index_.end() && liveIds_.contains(item->second)) {
      const auto &record = items_[item->second];
      if (record.geometry_ext.is_packed()) {
        const PackedMesh &packed = *record.geometry_ext.packed;
        return packed.bounds.empty ? PackedMeshView(packed).computeBounds() : packed.bounds;
      }
      return meshBounds(*record.mesh);
    }

    const auto geometry = geombounds::sfGeometry(*node);
    const X3DNode *geom = geometry.get();
    const bool directSkinGeometry = inSkin && recognizedGeometryType(node->nodeTypeName()) &&
        std::none_of(path.begin(), path.end() - 1, [](const X3DNode *ancestor) {
          return dynamic_cast<const x3d::nodes::Shape *>(ancestor) != nullptr;
        });
    if (!geom && (isVolumeData(node) ||
                  dynamic_cast<const x3d::nodes::GaussianSplats *>(node) || directSkinGeometry))
      geom = node;
    if (!geom) return {};

    const X3DNode *owner = displacingCoordOwner(geom, path);
    auto [slot, first] = hiddenBounds.try_emplace({geom, owner});
    if (first) {
      slot->second = ctx_.localBounds(geom);
      if ((slot->second.empty || owner) && !dynamic_cast<const x3d::nodes::Text *>(geom)) {
        MeshBuildOptions options = meshOptions_;
        options.hanimCoordOwner = owner;
        if (const auto set = nurbsSetOf_.find(geom); set != nurbsSetOf_.end())
          options.nurbsSet = set->second;
        const auto mesh = buildLocalMesh(geom, ctx_.geoProjection(), options, nullptr);
        if (!mesh.positions.empty()) slot->second = meshBounds(mesh);
      }
    }
    return slot->second;
  };

  const auto walkBoxes = [&](auto &self, const X3DNode *node, const Mat4 &parent,
                             bool inSkin) -> void {
    if (!node || !budget.spend() || path.size() >= kMaxNestingDepth ||
        std::find(path.begin(), path.end(), node) != path.end())
      return;

    Mat4 local;
    const Mat4 here = placementFrame(node, parent, path, local);
    path.push_back(node);
    localFrames.push_back(local);
    const std::size_t scopeMark = computedScopes.size();
    if (geombounds::getField<bool>(*node, "bboxDisplay", false)) {
      auto &desc = entries.emplace_back().desc;
      desc.node = node;
      desc.path = path;
      desc.world = here;
      desc.layer = layerOrdinalOf(path);
      desc.renderedTexture = rendered::sceneOfPath(path);
      const auto size = geombounds::getField<SFVec3f>(*node, "bboxSize", {-1, -1, -1});
      desc.authored = size.x >= 0 && size.y >= 0 && size.z >= 0;
      if (desc.authored) {
        desc.size = size;
        desc.center = geombounds::getField<SFVec3f>(*node, "bboxCenter", {});
      } else {
        computedScopes.push_back(entries.size() - 1);
      }
    }

    if (!computedScopes.empty()) {
      const Aabb bounds = boundsAt(node, inSkin);
      if (!bounds.empty) {
        // Compose only the frames below each scope. This also works under a
        // singular ancestor, where there is no world-to-local inverse.
        Mat4 relative = Mat4::identity();
        std::size_t depth = path.size();
        for (auto scope = computedScopes.rbegin(); scope != computedScopes.rend(); ++scope) {
          auto &entry = entries[*scope];
          while (depth > entry.desc.path.size()) relative = localFrames[--depth] * relative;
          entry.computed.unionWith(bounds.transformed(relative));
        }
      }
    }
    if (!dynamic_cast<const x3d::nodes::ParticleSystem *>(node)) {
      visitPlacementChildren(*node, here, path, [&](const X3DNode *child, PlacementBranch branch) {
        if (child && child->nodeTypeName() != "ClipPlane")
          self(self, child, here, inSkin || branch == PlacementBranch::Skin);
      });
    }
    computedScopes.resize(scopeMark);
    localFrames.pop_back();
    path.pop_back();
  };

  const X3DNode *layerSet = rootLayerSet();
  const bool layerZeroRendered = !layerSet || layerSetOrderLists(*layerSet, 0);
  std::unordered_set<const X3DNode *> seen;
  for (const auto &root : scene_.rootNodes)
    if (root && (root.get() == layerSet || layerZeroRendered) && seen.insert(root.get()).second)
      walkBoxes(walkBoxes, root.get(), Mat4::identity(), false);
  for (const X3DNode *texture : renderedTextureNodes_) {
    path = {texture};
    localFrames = {Mat4::identity()};
    seen.clear();
    for (const auto &child : geombounds::getField<layering::NodeList>(*texture, "children", {}))
      if (child && seen.insert(child.get()).second)
        walkBoxes(walkBoxes, child.get(), Mat4::identity(), false);
  }

  std::vector<BoundingBoxDisplayDesc> out;
  out.reserve(entries.size());
  for (auto &entry : entries) {
    if (!entry.desc.authored) {
      if (entry.computed.empty) continue;
      entry.desc.center = entry.computed.center();
      entry.desc.size = entry.computed.size();
    }
    out.push_back(std::move(entry.desc));
  }
  return out;
}

std::vector<DisPduVisualDesc> SceneExtractor::disPduVisuals() const {
  std::vector<DisPduVisualDesc> out;
  for (const PathKey &path : impl_->disPduPaths_) {
    const X3DNode *n = path.back();
    const int which = geombounds::getField<int>(*n, "whichGeometry", 1);
    if (which < 0) continue; // -1: no geometry
    DisPduVisualDesc d;
    d.node = n;
    d.path = path;
    d.world = impl_->frameAlong(path);
    // §28.4.4-28.4.6: non-zero geoCoords place the radio on the globe in its
    // geoSystem, as for EspduTransform; the box is in that tangent frame.
    const SFVec3d coords = geo::fieldOf<SFVec3d>(*n, "geoCoords", {0, 0, 0});
    Mat4 tangent;
    if ((coords.x != 0 || coords.y != 0 || coords.z != 0) &&
        geo::tangentFrameOf(*n, coords, tangent, context().geoProjection()))
      d.world = d.world * tangent;
    d.whichGeometry = which;
    d.bboxCenter = geombounds::getField<SFVec3f>(*n, "bboxCenter", SFVec3f{0.0f, 0.0f, 0.0f});
    d.bboxSize = geombounds::getField<SFVec3f>(*n, "bboxSize", SFVec3f{-1.0f, -1.0f, -1.0f});
    out.push_back(std::move(d));
  }
  return out;
}

std::vector<LayerDesc> SceneExtractor::layers() const {
  std::vector<LayerDesc> out;
  const X3DNode *set = impl_->rootLayerSet();
  const X3DNode *active = context().activeLayer();
  auto describe = [&](const X3DNode *layer, int ordinal) {
    LayerDesc d;
    d.node = layer;
    d.ordinal = ordinal;
    d.active = layer == active;
    d.pickable = layering::pickable(layer);
    if (layer)
      if (auto vp = geombounds::getNode(*layer, "viewport")) d.viewport = Impl::viewportFractionsOf(*vp);
    d.camera = camera(layer);
    d.background = background(layer);
    d.fog = fog(layer);
    d.navigationInfo = context().boundNavigationInfo(layer);
    d.headlight = headlightOf(d.navigationInfo);
    return d;
  };
  if (!set) {
    out.push_back(describe(nullptr, 0));
    return out;
  }
  for (int ordinal : geombounds::getField<std::vector<int>>(*set, "order", {0})) {
    const X3DNode *layer = layering::layerAt(set, ordinal);
    if (ordinal != 0 && !layer) continue; // out of range, negative or empty slot
    if (layer && !layering::read<bool>(*layer, "visible", true)) continue;
    out.push_back(describe(layer, ordinal));
  }
  return out;
}

} // namespace x3d::runtime::extract
