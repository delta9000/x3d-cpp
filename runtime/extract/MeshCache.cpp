#include "extract/scene_extractor/MeshCache.hpp"
#include "TextExtract.hpp"
#include "TextureExtract.hpp"
#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/Cone.hpp"
#include "x3d/nodes/Cylinder.hpp"
#include "x3d/nodes/Sphere.hpp"
#include "x3d/nodes/Text.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstring>
#include <functional>
#include <string_view>

namespace x3d::runtime::extract {

const MeshRef &MeshPublication::finish() {
  if (pending_) {
    if (pending_->texcoords.empty()) mesh_detail::generateDefaultTexCoords(*pending_);
    mesh_detail::creaseSmoothNormals(*pending_, pending_->sourceCoordIndex, crease_);
    published_ = std::move(pending_);
  }
  return published_;
}

auto MeshCache::primitiveKey(const X3DNode &node) -> std::optional<PrimitiveKey> {
  enum Kind : std::uint32_t { Box, Sphere, Cone, Cylinder };
  const auto bits = [](float value) { return std::bit_cast<std::uint32_t>(value); };
  const auto &type = typeid(node);
  if (type == typeid(nodes::Box)) {
    const auto &box = x3d::core::nodeCast<const nodes::Box>(node);
    const auto &size = box.getSize();
    return PrimitiveKey{Box, bits(size.x), bits(size.y), bits(size.z), box.getSolid()};
  }
  if (type == typeid(nodes::Sphere)) {
    const auto &sphere = x3d::core::nodeCast<const nodes::Sphere>(node);
    return PrimitiveKey{Sphere, bits(sphere.getRadius()), 0, 0, sphere.getSolid()};
  }
  if (type == typeid(nodes::Cone)) {
    const auto &cone = x3d::core::nodeCast<const nodes::Cone>(node);
    const std::uint32_t flags = int{cone.getSolid()} | (cone.getSide() << 1) |
                                (cone.getBottom() << 2);
    return PrimitiveKey{Cone, bits(cone.getBottomRadius()), bits(cone.getHeight()), 0, flags};
  }
  if (type == typeid(nodes::Cylinder)) {
    const auto &cylinder = x3d::core::nodeCast<const nodes::Cylinder>(node);
    const std::uint32_t flags = int{cylinder.getSolid()} | (cylinder.getSide() << 1) |
                                (cylinder.getBottom() << 2) | (cylinder.getTop() << 3);
    return PrimitiveKey{Cylinder, bits(cylinder.getRadius()), bits(cylinder.getHeight()), 0, flags};
  }
  return std::nullopt;
}

MeshCache::Entry MeshCache::build(const X3DNode *geom, const X3DNode *owner,
                                  const BuildInputs &inputs, bool deferNormals) {
  const auto dropped = [] {
    static const MeshRef mesh = std::make_shared<const MeshData>(droppedMesh());
    return Entry{mesh, true};
  };
  if (geom && recognizedGeometryType(geom->nodeTypeName()) && budget_.refuses(geom, inputs.options))
    return dropped();
  MeshBudget::Charge charge;
  if (dynamic_cast<const nodes::Text *>(geom)) {
    TextLayoutResult layout;
    text_detail::GlyphDependencies glyphs;
    // TextSystem sends the §15.4.2 layout outputs from the same layout.
    MeshData built = buildTextMesh(*geom, inputs.options.fontMetrics, &layout, &glyphs,
                                   inputs.options.fontShaper);
    if (built.positions.size() > inputs.options.maxMeshVertices) {
      built = droppedMesh();
    }
    if (!budget_.charge(built.positions.size(), inputs.options.maxSceneVertices, charge))
      return dropped();
    if (!glyphs.atlases.empty()) glyphAtlases_.emplace(geom, std::move(glyphs.atlases));
    if (built.atlas) {
      auto revision = atlasRevisions_.find(*built.atlas);
      if (revision != atlasRevisions_.end()) built.atlasRevision = revision->second;
    }
    return {std::make_shared<const MeshData>(std::move(built)), true, glyphs.pending, {}, {},
            std::move(charge)};
  }

  MeshBuildOptions options = inputs.options;
  options.hanimCoordOwner = owner;
  if (auto set = inputs.nurbsSets.find(geom); set != inputs.nurbsSets.end())
    options.nurbsSet = set->second;
  bool recognized = false;
  float crease = 0.0f;
  MeshData built = mesh_detail::buildMesh(geom, inputs.projection, options, &recognized,
                                          deferNormals ? &crease : nullptr);
  if (!budget_.charge(built.positions.size(), inputs.options.maxSceneVertices, charge))
    return dropped();
  if (crease > 0.0f) {
    auto pending = std::make_shared<MeshData>(std::move(built));
    return {pending, recognized, false, std::make_shared<MeshPublication>(pending, crease), {},
            std::move(charge)};
  }
  return {std::make_shared<const MeshData>(std::move(built)), recognized, false, {}, {},
          std::move(charge)};
}

static bool sameContent(const X3DNode &a, const X3DNode &b) {
  if (const auto key = MeshCache::primitiveKey(a)) return key == MeshCache::primitiveKey(b);
  return geometry_content::equal(a, b);
}

std::optional<std::size_t> MeshCache::contentHash(const X3DNode &geom, const BuildInputs &inputs) {
  if (const auto key = primitiveKey(geom))
    return std::hash<std::string_view>{}(
        {reinterpret_cast<const char *>(key->data()), sizeof *key});
  // A member of a NurbsSet is tessellated with its neighbours.
  if (inputs.nurbsSets.count(&geom)) return std::nullopt;
  return geometry_content::hash(geom, valueHashes_);
}

const MeshCache::Entry &MeshCache::raw(const X3DNode *geom, const X3DNode *owner,
                                       const BuildInputs &inputs, bool deferNormals) {
  if (owner) {
    auto key = std::make_pair(geom, owner);
    auto it = displaced_.find(key);
    if (it == displaced_.end())
      it = displaced_.emplace(key, build(geom, owner, inputs, false)).first;
    return it->second;
  }
  if (const auto it = raw_.find(geom); it != raw_.end()) return it->second.entry;

  // Every geometry keeps its own version, dependencies and eviction key, so a
  // later write evicts and rebuilds only the written node's entry.
  const auto hash = geom ? contentHash(*geom, inputs) : std::nullopt;
  const auto key = std::pair{hash.value_or(0), inputs.fontScope};
  Slot slot;
  auto [hit, end] = hash ? contents_.equal_range(key) : std::pair{contents_.end(), contents_.end()};
  while (hit != end && !sameContent(*hit->second, *geom)) ++hit;
  if (hit != end) {
    slot.entry = raw_.at(hit->second).entry;
    if (const auto glyphs = glyphAtlases_.find(hit->second); glyphs != glyphAtlases_.end())
      glyphAtlases_.emplace(geom, std::unordered_set(glyphs->second));
  } else {
    slot.entry = build(geom, nullptr, inputs, deferNormals);
  }
  const auto it = raw_.emplace(geom, std::move(slot)).first;
  // A Text that waits for glyphs is rebuilt until the host has them.
  if (hash && !it->second.entry.pendingGlyphs) it->second.content = contents_.emplace(key, geom);
  return it->second.entry;
}

void MeshCache::withdraw(const X3DNode *geom) {
  const auto it = raw_.find(geom);
  if (it == raw_.end() || !it->second.content) return;
  contents_.erase(*it->second.content);
  it->second.content.reset();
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
                         const std::vector<TextureCoordinateBake> &plan,
                         std::size_t maxSceneVertices) {
  if (plan.empty()) return raw;
  auto &variants = baked_[geom][raw.get()];
  auto key = textureBakeKey(plan);
  auto it = variants.find(key);
  if (it != variants.end()) return it->second.mesh;

  auto &shared = sharedBakes_[{raw.get(), key}];
  MeshRef mesh = shared.raw.expired() ? nullptr : shared.baked.lock();
  MeshBudget::Charge charge = mesh ? shared.charge.lock() : nullptr;
  // A host can keep a mesh that every entry here has dropped: charge it again.
  if (!charge && !budget_.charge(raw->positions.size(), maxSceneVertices, charge)) return raw;
  if (!mesh) {
    // A baked variant needs the final normals and UVs before any raw item read.
    const auto slot = raw_.find(geom);
    if (slot != raw_.end() && slot->second.entry.mesh == raw && slot->second.entry.publication &&
        slot->second.entry.publication->pending())
      slot->second.entry.publication->finish();
    MeshData baked = *raw; // the one deliberate copy: one per distinct bake.
    bakeTextureCoordinates(baked, plan);
    mesh = std::make_shared<const MeshData>(std::move(baked));
  }
  if (auto [chart, inserted] = charts_.try_emplace(mesh); inserted) {
    chart->second.raw = raw;
    for (const auto &[source, transform] : plan)
      chart->second.mapping.emplace_back(source, transform);
    sweepCharts();
  }
  shared = {raw, mesh, charge};
  mesh = variants.emplace(std::move(key), Bake{std::move(mesh), std::move(charge)}).first->second.mesh;
  if (sharedBakes_.size() >= sharedBakesSweep_) {
    std::erase_if(sharedBakes_, [](const auto &bake) { return bake.second.baked.expired(); });
    sharedBakesSweep_ = std::max<std::size_t>(64, 2 * sharedBakes_.size());
  }
  return mesh;
}

void MeshCache::sweepCharts(bool force) {
  if (!force && charts_.size() < chartSweep_)
    return;
  std::erase_if(charts_, [](const auto &row) { return row.first.expired(); });
  std::unordered_set<const Frames *> seen;
  retainedFrames_ = 0;
  for (auto &[owner, chart] : charts_) {
    for (const auto &[channel, stream] : chart.channels)
      if (stream->data && seen.insert(stream->data.get()).second)
        retainedFrames_ += stream->data->size();
    // Only chart channels own the record. A reader holding just the
    // immutable coefficient data cannot make a dead record reusable.
    std::erase_if(chart.variants, [](const auto &row) { return row.second.expired(); });
  }
  chartSweep_ = std::max<std::size_t>(64, charts_.size() * 2);
}

namespace {
// Float products are exact in binary64. Error-free TwoSum preserves
// residuals through cancellation. Return the leading nonzero component
// (exact sign, double precision magnitude). Requires no reassociation.
template <std::size_t N>
double leading(const double (&terms)[N]) {
  double e[N];
  int n = 0;
  for (double q : terms) {
    int j = 0;
    for (int i = 0; i < n; ++i) {
      double x = e[i], s = q + x, h = s - q, r = (q - (s - h)) + (x - h);
      if (r != 0)
        e[j++] = r;
      q = s;
    }
    if (q != 0)
      e[j++] = q;
    n = j;
  }
  return n ? e[n - 1] : 0;
}

// Exact sign of the determinant of three finite binary32 pairs.
inline double area(double a, double b, double c, double u, double v, double w) {
  double left = (b - a) * (w - u), right = (c - a) * (v - u), d = left - right;
  if (std::abs(d) > 8 * std::numeric_limits<double>::epsilon() *
                        (std::abs(left) + std::abs(right)))
    return d;
  if ((a == b && u == v) || (a == c && u == w) || (b == c && v == w) ||
      (a == b && a == c) || (u == v && u == w))
    return 0;
  return leading({a * v, b * w, c * u, -a * w, -b * u, -c * v});
}

// Only the linear part affects the tangent. Compose differences before
// rounding the samples, even if translation moved both to the same float.
struct LinearMap {
  double c, d, orientation;
  static std::optional<LinearMap> of(const TextureTransform2DParams &p) {
    if (p.hasMatrix) {
      const auto &a = p.matrix;
      if (a[6] != 0 || a[7] != 0 || a[8] == 0)
        return {};
      // A common positive factor cancels on normalization. Keep only
      // the divisor sign so both coefficients are still binary32.
      const double sign = a[8] < 0 ? -1 : 1;
      return LinearMap{sign * a[3], sign * a[4],
                       double(a[0]) * a[4] - double(a[1]) * a[3]};
    }
    const double sign = p.scaleT < 0 ? -1 : 1;
    return LinearMap{sign * std::sin(p.rotation), sign * std::cos(p.rotation),
                     double(p.scaleS) * p.scaleT};
  }

  SFVec4f coefficients(SFVec2f p, SFVec2f q, SFVec2f r) const {
    const double det = area(p.x, q.x, r.x, p.y, q.y, r.y);
    if (!det || !orientation)
      return {};
    const double s = (det < 0) == (orientation < 0) ? 1 : -1;
    const auto delta = [&](SFVec2f a, SFVec2f b) {
      // Subtraction before rotation can lose the entire difference.
      if (c == 0) return d * (double(a.y) - b.y);
      if (d == 0) return c * (double(a.x) - b.x);
      return leading({c * a.x, d * a.y, -c * b.x, -d * b.y});
    };
    const double a = delta(r, p), b = delta(p, q);
    const double mag = std::max(std::abs(a), std::abs(b));
    if (!(mag > 0) || !std::isfinite(mag))
      return {};
    return {float(s * a / mag), float(s * b / mag), float(s), 0};
  }
};
} // namespace

NormalFrameStream
MeshCache::normalFrameStream(const MeshRef &mesh, std::size_t channel, std::size_t byteLimit) {
  channel = std::min(channel,
                     std::max<std::size_t>(mesh->texcoordSets.size(), 1) - 1);
  auto &chart = charts_[mesh];
  if (auto it = chart.channels.find(channel); it != chart.channels.end() && it->second->data) {
    const auto &stream = *it->second;
    return {stream.data, stream.data->size(), {}, stream.key};
  }
  sweepCharts();
  auto raw = mesh;
  auto source = channel;
  TextureTransform2DParams transform;
  if (!chart.mapping.empty()) {
    if (channel >= chart.mapping.size())
      return {};
    raw = chart.raw.lock();
    if (!raw)
      return {};
    std::tie(source, transform) = chart.mapping[channel];
  }
  const auto &uv =
      raw->texcoordSets.empty() ? raw->texcoords : raw->texcoordSets[source];
  const auto &weights = raw->texcoordSetWeights.empty()
                            ? raw->texcoordWeights
                            : raw->texcoordSetWeights[std::min(
                                  source, raw->texcoordSetWeights.size() - 1)];
  const auto map = LinearMap::of(transform);
  if (!map || !weights.empty() || uv.size() != raw->positions.size() ||
      raw->indices.empty() || raw->indices.size() % 3)
    return {};
  if (!std::isfinite(map->c) || !std::isfinite(map->d) ||
      !std::isfinite(map->orientation))
    return {};
  auto &variants = charts_[raw].variants;
  const int sign = (map->orientation > 0) - (map->orientation < 0);
  const Chart::Key key{source, map->c, map->d, sign};
  auto stream = variants[key].lock();
  if (!stream) {
    // Hosts can retain uploads across session replacement. Never use a
    // recyclable mesh or array address as their identity.
    static std::atomic<std::uint64_t> serial{1};
    stream = std::make_shared<Chart::Stream>();
    stream->key = serial.fetch_add(1, std::memory_order_relaxed);
    variants[key] = stream;
  }
  chart.channels[channel] = stream;
  if (stream->data)
    return {stream->data, stream->data->size(), {}, stream->key};

  const auto count = raw->indices.size() / 3;
  const auto limit = byteLimit / sizeof(SFVec4f);
  const auto coefficient = [raw, source, linear = *map](std::size_t i) {
    const auto &set = raw->texcoordSets.empty() ? raw->texcoords : raw->texcoordSets[source];
    const auto &indices = raw->indices;
    if (i >= indices.size() / 3) throw std::out_of_range("normal frame triangle");
    return linear.coefficients(set.at(indices[3 * i]), set.at(indices[3 * i + 1]),
                               set.at(indices[3 * i + 2]));
  };
  if (count <= limit && retainedFrames_ > limit - count) sweepCharts(true);
  if (count > limit || retainedFrames_ > limit - count)
    return {{}, count, coefficient, stream->key};
  auto frames = std::make_shared<Frames>();
  frames->reserve(count);
  for (std::size_t i = 0; i < count; ++i)
    frames->push_back(coefficient(i));
  stream->data = frames;
  retainedFrames_ += count;
  return {std::move(frames), count, {}, stream->key};
}

std::shared_ptr<MeshPublication> MeshCache::publish(const X3DNode *geom, MeshRef &mesh) const {
  const auto it = raw_.find(geom);
  if (it == raw_.end() || it->second.entry.mesh != mesh || !it->second.entry.publication) return nullptr;
  const auto &slot = it->second.entry.publication;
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
  if (it == raw_.end() || it->second.entry.mesh != mesh) return nullptr;
  // Derived only from this immutable mesh. Eviction drops both together.
  auto &cached = it->second.entry.skinNormals;
  if (!cached)
    cached = std::make_shared<const std::vector<SFVec3f>>(gatherSkinNormals(*mesh, sources));
  return cached->size() == sources ? cached.get() : nullptr;
}

void MeshCache::evict(const X3DNode *geom) {
  withdraw(geom);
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
  contents_.clear();
  valueHashes_.clear();
  charts_.clear();
  chartSweep_ = 64;
  retainedFrames_ = 0;
  sharedBakes_.clear();
  displaced_.clear();
  baked_.clear();
  glyphAtlases_.clear();
  invalidatedAtlases_.clear();
  budget_.startPass();
}

void MeshCache::invalidateGlyphs(GlyphAtlasId atlas) {
  ++atlasRevisions_[atlas];
  invalidatedAtlases_.insert(atlas);
}

} // namespace x3d::runtime::extract
