#include "extract/scene_extractor/MeshCache.hpp"
#include "TextExtract.hpp"
#include "TextureExtract.hpp"
#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/Cone.hpp"
#include "x3d/nodes/Cylinder.hpp"
#include "x3d/nodes/Sphere.hpp"
#include "x3d/nodes/Text.hpp"

#include <bit>
#include <cstring>

namespace x3d::runtime::extract {

const MeshRef &MeshPublication::finish(const MeshRef &raw) {
  if (!published_) {
    if (pending_) {
      if (pending_->texcoords.empty()) mesh_detail::generateDefaultTexCoords(*pending_);
      mesh_detail::creaseSmoothNormals(*pending_, pending_->sourceCoordIndex, crease_);
      published_ = std::move(pending_);
    } else {
      published_ = std::make_shared<const MeshData>(*raw);
    }
  }
  return published_;
}

auto MeshCache::SnapshotMemo::keyOf(const X3DNode &node) -> std::optional<Key> {
  enum Kind : std::uint32_t { Box, Sphere, Cone, Cylinder };
  const auto bits = [](float value) { return std::bit_cast<std::uint32_t>(value); };
  const auto &type = typeid(node);
  if (type == typeid(nodes::Box)) {
    const auto &box = x3d::core::nodeCast<const nodes::Box>(node);
    const auto &size = box.getSize();
    return Key{Box, bits(size.x), bits(size.y), bits(size.z), box.getSolid()};
  }
  if (type == typeid(nodes::Sphere)) {
    const auto &sphere = x3d::core::nodeCast<const nodes::Sphere>(node);
    return Key{Sphere, bits(sphere.getRadius()), 0, 0, sphere.getSolid()};
  }
  if (type == typeid(nodes::Cone)) {
    const auto &cone = x3d::core::nodeCast<const nodes::Cone>(node);
    const std::uint32_t flags = cone.getSolid() | (cone.getSide() << 1) |
                                (cone.getBottom() << 2);
    return Key{Cone, bits(cone.getBottomRadius()), bits(cone.getHeight()), 0, flags};
  }
  if (type == typeid(nodes::Cylinder)) {
    const auto &cylinder = x3d::core::nodeCast<const nodes::Cylinder>(node);
    const std::uint32_t flags = cylinder.getSolid() | (cylinder.getSide() << 1) |
                                (cylinder.getBottom() << 2) | (cylinder.getTop() << 3);
    return Key{Cylinder, bits(cylinder.getRadius()), bits(cylinder.getHeight()), 0, flags};
  }
  return std::nullopt;
}

MeshCache::Entry MeshCache::build(const X3DNode *geom, const X3DNode *owner,
                                  const BuildInputs &inputs, bool deferNormals) {
  if (dynamic_cast<const nodes::Text *>(geom)) {
    TextLayoutResult layout;
    text_detail::GlyphDependencies glyphs;
    // TextSystem sends the §15.4.2 layout outputs from the same layout.
    MeshData built = buildTextMesh(*geom, inputs.options.fontMetrics, &layout, &glyphs,
                                   inputs.options.fontShaper);
    if (built.positions.size() > inputs.options.maxMeshVertices) {
      built = {};
      built.droppedForSize = true;
    }
    if (!glyphs.atlases.empty()) glyphAtlases_.emplace(geom, std::move(glyphs.atlases));
    if (built.atlas) {
      auto revision = atlasRevisions_.find(*built.atlas);
      if (revision != atlasRevisions_.end()) built.atlasRevision = revision->second;
    }
    return {std::make_shared<const MeshData>(std::move(built)), true, glyphs.pending};
  }

  MeshBuildOptions options = inputs.options;
  options.hanimCoordOwner = owner;
  if (auto set = inputs.nurbsSets.find(geom); set != inputs.nurbsSets.end())
    options.nurbsSet = set->second;
  bool recognized = false;
  float crease = 0.0f;
  MeshData built = mesh_detail::buildMesh(geom, inputs.projection, options, &recognized,
                                          deferNormals ? &crease : nullptr);
  if (crease > 0.0f) {
    auto pending = std::make_shared<MeshData>(std::move(built));
    return {pending, recognized, false, std::make_shared<MeshPublication>(pending, crease)};
  }
  return {std::make_shared<const MeshData>(std::move(built)), recognized};
}

const MeshCache::Entry &MeshCache::raw(const X3DNode *geom, const X3DNode *owner,
                                       const BuildInputs &inputs, SnapshotMemo *memo) {
  if (owner) {
    auto key = std::make_pair(geom, owner);
    auto it = displaced_.find(key);
    if (it == displaced_.end())
      it = displaced_.emplace(key, build(geom, owner, inputs, false)).first;
    return it->second;
  }
  if (const auto it = raw_.find(geom); it != raw_.end()) return it->second;

  const auto buildShared = [&] { return build(geom, nullptr, inputs, memo != nullptr); };
  const auto key = memo ? SnapshotMemo::keyOf(*geom) : std::nullopt;
  Entry entry;
  if (key) {
    auto &entries = memo->primitives_;
    if (const auto cached = entries.find(*key); cached != entries.end()) {
      entry = cached->second;
      entry.publication = std::make_shared<MeshPublication>();
    } else {
      entry = buildShared();
      if (entries.size() < SnapshotMemo::maxPrimitives) entries.emplace(*key, entry);
    }
  } else if (const auto hash = memo && !inputs.nurbsSets.count(geom)
                                   ? geometry_content::hash(*geom, memo->valueHashes_)
                                   : std::nullopt) {
    // Equal geometry (PROTO instances, Inline copies) shares one mesh. A
    // later write evicts only the written node's entry and rebuilds it.
    auto &contents = memo->contents_;
    auto [hit, end] = contents.equal_range(*hash);
    while (hit != end && !geometry_content::equal(*hit->second.node, *geom)) ++hit;
    if (hit != end) {
      entry = hit->second.entry;
    } else {
      entry = buildShared();
      contents.emplace(*hash, SnapshotMemo::Built{geom, entry});
    }
  } else {
    entry = buildShared();
  }
  // Every geometry keeps its own version, dependencies and eviction key.
  return raw_.emplace(geom, std::move(entry)).first->second;
}

// Field by field: TextureTransform2DParams has padding that a memcpy would read.
static std::string textureBakeKey(const std::vector<TextureCoordinateBake> &plan) {
  std::string k;
  k.reserve(plan.size() * (sizeof(std::size_t) + 7 * sizeof(float) + 1));
  const auto put = [&k](const auto &value) {
    k.append(reinterpret_cast<const char *>(&value), sizeof(value));
  };
  for (const auto &[source, p] : plan) {
    put(source);
    for (float v : {p.centerS, p.centerT, p.rotation, p.scaleS, p.scaleT,
                    p.translationS, p.translationT})
      put(v);
    k.push_back(p.hasMatrix ? '\1' : '\0');
    if (p.hasMatrix)
      for (float v : p.matrix) put(v);
  }
  return k;
}

MeshRef MeshCache::baked(const X3DNode *geom, MeshRef raw,
                         const std::vector<TextureCoordinateBake> &plan, SnapshotMemo *memo) {
  if (plan.empty()) return raw;
  auto &variants = baked_[geom][raw.get()];
  auto key = textureBakeKey(plan);
  auto it = variants.find(key);
  if (it != variants.end()) return it->second;

  MeshRef mesh;
  const auto shared = memo ? memo->bakes_.find({raw.get(), key}) : decltype(memo->bakes_.end()){};
  if (memo && shared != memo->bakes_.end()) {
    mesh = shared->second.baked;
  } else {
    // A baked variant needs the final normals and UVs before any raw item read.
    const auto entry = raw_.find(geom);
    if (entry != raw_.end() && entry->second.mesh == raw && entry->second.publication &&
        entry->second.publication->pending())
      entry->second.publication->finish(raw);
    MeshData baked = *raw; // the one deliberate copy: one per distinct bake.
    bakeTextureCoordinates(baked, plan);
    mesh = std::make_shared<const MeshData>(std::move(baked));
    if (memo) memo->bakes_.emplace(std::pair{raw.get(), key}, SnapshotMemo::Bake{raw, mesh});
  }
  return variants.emplace(std::move(key), std::move(mesh)).first->second;
}

std::shared_ptr<MeshPublication> MeshCache::publish(const X3DNode *geom, MeshRef &mesh) const {
  const auto it = raw_.find(geom);
  if (it == raw_.end() || it->second.mesh != mesh || !it->second.publication) return nullptr;
  const auto &slot = it->second.publication;
  if (!slot->published()) return slot;
  mesh = slot->published();
  return nullptr;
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

const std::vector<SFVec3f> *MeshCache::skinNormals(const X3DNode *geom, const MeshRef &mesh,
                                                   std::size_t sources) {
  const auto it = raw_.find(geom);
  if (it == raw_.end() || it->second.mesh != mesh) return nullptr;
  // Derived only from this immutable mesh. Eviction drops both together.
  auto &cached = it->second.skinNormals;
  if (!cached)
    cached = std::make_shared<const std::vector<SFVec3f>>(gatherSkinNormals(*mesh, sources));
  return cached->size() == sources ? cached.get() : nullptr;
}

void MeshCache::evict(const X3DNode *geom) {
  raw_.erase(geom);
  glyphAtlases_.erase(geom);
  auto lo = displaced_.lower_bound({geom, nullptr});
  auto hi = lo;
  while (hi != displaced_.end() && hi->first.first == geom) ++hi;
  displaced_.erase(lo, hi);
  baked_.erase(geom);
}

void MeshCache::clear() {
  raw_.clear();
  displaced_.clear();
  baked_.clear();
  glyphAtlases_.clear();
  invalidatedAtlases_.clear();
}

void MeshCache::invalidateGlyphs(GlyphAtlasId atlas) {
  ++atlasRevisions_[atlas];
  invalidatedAtlases_.insert(atlas);
}

} // namespace x3d::runtime::extract
