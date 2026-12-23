#include "gltf/GltfWriterDetail.hpp"
#include "MaterialSystem.hpp"
#include "RenderPlacement.hpp"
#include "TextureExtract.hpp"
#include "X3DProtoClone.hpp"

#include <algorithm>
#include <cmath>

namespace x3d::runtime::extract::gltf_detail {

namespace {

constexpr int kFloat = 5126, kUint32 = 5125;
constexpr int kElementArrayBuffer = 34963;

} // namespace

void Writer::setMorphs(const std::vector<GltfMorph> &morphs) {
  for (const GltfMorph &m : morphs)
    if (m.geometry && !m.targets.empty()) morphs_[m.geometry] = &m;
}

// Return a copy with the animated fields applied for the morph sample.
std::shared_ptr<X3DNode>
Writer::textureAppearanceAt(const std::shared_ptr<X3DNode> &appearance,
                            const std::vector<GltfTextureFieldValue> &fields) {
  if (!appearance || fields.empty()) return appearance;
  std::unordered_map<const X3DNode *, std::shared_ptr<X3DNode>> cloneMap;
  const auto clone = deepClone(appearance, cloneMap);
  if (!clone) return appearance;
  for (const GltfTextureFieldValue &v : fields) {
    const auto node = cloneMap.find(v.node);
    if (node == cloneMap.end() || !node->second) continue;
    for (const FieldInfo &f : node->second->fields())
      if (f.x3dName == v.field && f.set) f.set(*node->second, v.value);
  }
  return clone;
}

// The morph targets of `item`'s mesh as glTF target objects: each a
// difference from the base mesh in the attributes the base mesh has. The
// base mesh has the placement's TextureTransform baked in, so each target
// gets it too, at that target's animated values.
const std::vector<std::string> &Writer::targetsFor(const RenderItem &item,
                                                   const GltfMorph &morph,
                                                   const MeshAccessors &acc) {
  std::shared_ptr<X3DNode> appearance;
  if (!item.path.empty() && item.path.back())
    appearance = sfNode(*item.path.back(), "appearance");
  const auto cacheKey = std::make_tuple(item.mesh.get(), appearance.get(), &morph);
  auto found = morphTargets_.find(cacheKey);
  if (found != morphTargets_.end()) return found->second;
  const MeshData &base = *item.mesh;
  const std::size_t n = base.positions.size();
  auto finite = [](float v) { return std::isfinite(v) ? v : 0.0f; };
  auto unitNormal = [](const SFVec3f &v) {
    const float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len > 1e-20f && std::isfinite(len))
      return SFVec3f{v.x / len, v.y / len, v.z / len};
    return SFVec3f{0, 0, 1};
  };
  std::vector<std::string> out;
  std::vector<float> flat;
  static const std::vector<GltfTextureFieldValue> kNoFields;
  for (std::size_t k = 0; k < morph.targets.size(); ++k) {
    MeshData target = morph.targets[k];
    const auto animatedAppearance = textureAppearanceAt(
        appearance, k < morph.textureFields.size() ? morph.textureFields[k] : kNoFields);
    auto material = materialOf(animatedAppearance.get());
    for (auto *side = &material; side; side = side->backMaterial.get())
      enrichTextureRefs(side->textures, morph.geometry, animatedAppearance.get());
    bakeTextureCoordinates(target,
        planTextureCoordinateBake(target, material, animatedAppearance.get()));
    std::vector<std::string> attrs;
    flat.clear();
    for (std::size_t i = 0; i < n; ++i) {
      const SFVec3f &a = base.positions[i], &b = target.positions[i];
      flat.insert(flat.end(), {finite(b.x) - finite(a.x), finite(b.y) - finite(a.y),
                               finite(b.z) - finite(a.z)});
    }
    // POSITION accessors, targets included, need bounds.
    attrs.push_back("\"POSITION\":" + std::to_string(floatAccessor(flat, 3, "VEC3", true)));
    if (acc.normal >= 0 && target.normals.size() == n) {
      flat.clear();
      for (std::size_t i = 0; i < n; ++i) {
        const SFVec3f a = unitNormal(base.normals[i]), b = unitNormal(target.normals[i]);
        flat.insert(flat.end(), {b.x - a.x, b.y - a.y, b.z - a.z});
      }
      attrs.push_back("\"NORMAL\":" + std::to_string(floatAccessor(flat, 3, "VEC3", false)));
    }
    for (std::size_t set = 0; set < acc.texcoords.size(); ++set) {
      const std::vector<SFVec2f> &a = set ? base.texcoordSets[set] : base.texcoords;
      const std::vector<SFVec2f> *b =
          set ? (set < target.texcoordSets.size() ? &target.texcoordSets[set] : nullptr)
              : &target.texcoords;
      if (!b || b->size() != n || a.size() != n) continue;
      flat.clear();
      for (std::size_t i = 0; i < n; ++i)
        // t is flipped to glTF's top-left origin, so its difference is too.
        flat.insert(flat.end(), {finite((*b)[i].x) - finite(a[i].x),
                                 finite(a[i].y) - finite((*b)[i].y)});
      attrs.push_back("\"TEXCOORD_" + std::to_string(set) +
                      "\":" + std::to_string(floatAccessor(flat, 2, "VEC2", false)));
    }
    out.push_back("{" + join(attrs) + "}");
  }
  return morphTargets_.emplace(cacheKey, std::move(out)).first->second;
}

int Writer::floatAccessor(std::span<const float> data, int components,
                          const char *type, bool bounds, int target) {
  const int v = view(data.data(), data.size() * sizeof(float), target);
  const std::size_t count = data.size() / static_cast<std::size_t>(components);
  std::string a = "{\"bufferView\":" + std::to_string(v) +
                  ",\"componentType\":" + std::to_string(kFloat) +
                  ",\"count\":" + std::to_string(count) + ",\"type\":\"" +
                  type + "\"";
  if (bounds && count && components == 3) {
    // Scan position rows once, keeping each component's bounds in registers.
    std::array<float, 3> lo{data[0], data[1], data[2]};
    auto hi = lo;
    for (std::size_t i = 1; i < count; ++i) {
      for (std::size_t c = 0; c < lo.size(); ++c) {
        const float x = data[i * 3 + c];
        lo[c] = std::min(lo[c], x);
        hi[c] = std::max(hi[c], x);
      }
    }
    a += ",\"min\":" + array({lo[0], lo[1], lo[2]}) +
         ",\"max\":" + array({hi[0], hi[1], hi[2]});
  } else if (bounds && count) {
    std::vector<std::string> lo, hi;
    for (int c = 0; c < components; ++c) {
      float mn = data[static_cast<std::size_t>(c)], mx = mn;
      for (std::size_t i = 0; i < count; ++i) {
        const float x = data[i * static_cast<std::size_t>(components) +
                             static_cast<std::size_t>(c)];
        mn = std::min(mn, x);
        mx = std::max(mx, x);
      }
      lo.push_back(num(mn));
      hi.push_back(num(mx));
    }
    a += ",\"min\":[" + join(lo) + "],\"max\":[" + join(hi) + "]";
  }
  accessors_.push_back(a + "}");
  return static_cast<int>(accessors_.size()) - 1;
}

const MeshAccessors &Writer::accessorsFor(const MeshRef &ref, bool unlit) {
  // Only the colours depend on it: other meshes keep sharing one entry.
  // Splats in the linear colour space are linear already.
  unlit = unlit && ref->hasColors && !(ref->splats && ref->splats->linearColor);
  auto found = meshAccessors_.find({ref.get(), unlit});
  if (found != meshAccessors_.end()) return found->second;
  const MeshData &mesh = *ref;
  const std::size_t n = mesh.positions.size();
  MeshAccessors acc;

  const bool normals = mesh.hasNormals && mesh.normals.size() == n;
  const bool tangents = normals && mesh.hasTangents && mesh.tangents.size() == n;
  const bool colors = mesh.hasColors && mesh.colors.size() == n;
  // Each attribute fills the scratch space before its bytes are copied.
  auto flat = std::make_unique_for_overwrite<float[]>(n * (tangents || colors ? 4 : 3));
  float *dst = flat.get();
  for (const SFVec3f &p : mesh.positions) {
    // Accessor values must be finite.
    *dst++ = std::isfinite(p.x) ? p.x : 0.0f;
    *dst++ = std::isfinite(p.y) ? p.y : 0.0f;
    *dst++ = std::isfinite(p.z) ? p.z : 0.0f;
  }
  acc.position = floatAccessor({flat.get(), n * 3}, 3, "VEC3", true);

  if (normals) {
    dst = flat.get();
    for (const SFVec3f &v : mesh.normals) {
      // glTF normals must be unit length.
      const float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
      if (len > 1e-20f && std::isfinite(len)) {
        *dst++ = v.x / len;
        *dst++ = v.y / len;
        *dst++ = v.z / len;
      } else {
        *dst++ = 0.0f;
        *dst++ = 0.0f;
        *dst++ = 1.0f;
      }
    }
    acc.normal = floatAccessor({flat.get(), n * 3}, 3, "VEC3", false);
  }

  // X3D 4.1 Tangent -> TANGENT: unit xyz, w = +-1. glTF allows TANGENT only
  // beside NORMAL; a degenerate tangent falls back to +X.
  if (tangents) {
    dst = flat.get();
    for (const SFVec4f &t : mesh.tangents) {
      const float len = std::sqrt(t.x * t.x + t.y * t.y + t.z * t.z);
      if (len > 1e-20f && std::isfinite(len)) {
        *dst++ = t.x / len;
        *dst++ = t.y / len;
        *dst++ = t.z / len;
      } else {
        *dst++ = 1.0f;
        *dst++ = 0.0f;
        *dst++ = 0.0f;
      }
      *dst++ = t.w < 0.0f ? -1.0f : 1.0f;
    }
    acc.tangent = floatAccessor({flat.get(), n * 4}, 4, "VEC4", false);
  }

  auto texcoords = [&](const std::vector<SFVec2f> &uv) {
    float *out = flat.get();
    for (const SFVec2f &t : uv) {
      *out++ = std::isfinite(t.x) ? t.x : 0.0f;
      // X3D puts t = 0 at the bottom of the image; glTF at the top.
      *out++ = std::isfinite(t.y) ? 1.0f - t.y : 0.0f;
    }
    acc.texcoords.push_back(floatAccessor({flat.get(), n * 2}, 2, "VEC2", false));
  };
  if (mesh.texcoords.size() == n) {
    texcoords(mesh.texcoords);
    // Further UV sets; set 0 is `texcoords`. Stop at the first set that
    // does not match, since TEXCOORD_n must be contiguous.
    for (std::size_t s = 1; s < mesh.texcoordSets.size(); ++s) {
      if (mesh.texcoordSets[s].size() != n) break;
      texcoords(mesh.texcoordSets[s]);
    }
  }

  if (colors) {
    dst = flat.get();
    // glTF colours are finite and in [0,1].
    const auto unit = [](float v) { return v > 0.0f ? std::min(v, 1.0f) : 0.0f; };
    for (const SFColorRGBA &c : mesh.colors) {
      for (const float v : {c.r, c.g, c.b}) *dst++ = unlit ? decodeSrgb(unit(v)) : unit(v);
      *dst++ = unit(c.a);
    }
    acc.color = floatAccessor({flat.get(), n * 4}, 4, "VEC4", false);
  }

  // Indices: drop any primitive that references a missing vertex, and turn
  // clockwise triangles round (glTF front faces are always CCW).
  const std::size_t per = mesh.topology == Topology::Triangles ? 3
                          : mesh.topology == Topology::Lines ? 2 : 1;
  const auto complete = std::span(mesh.indices).first(mesh.indices.size() / per * per);
  std::span<const std::uint32_t> idx = complete;
  const bool reverse = per == 3 && !mesh.ccw;
  std::vector<std::uint32_t> filtered;
  if (reverse || !std::all_of(complete.begin(), complete.end(),
                              [n](std::uint32_t index) { return index < n; })) {
    filtered.reserve(complete.size());
    for (std::size_t i = 0; i < complete.size(); i += per) {
      const auto primitive = complete.subspan(i, per);
      if (!std::all_of(primitive.begin(), primitive.end(),
                       [n](std::uint32_t index) { return index < n; }))
        continue;
      filtered.insert(filtered.end(), primitive.begin(), primitive.end());
      if (reverse)
        std::swap(filtered[filtered.size() - 1], filtered[filtered.size() - 2]);
    }
    idx = filtered;
  }
  const int v = view(idx.data(), idx.size_bytes(), kElementArrayBuffer);
  accessors_.push_back("{\"bufferView\":" + std::to_string(v) +
                       ",\"componentType\":" + std::to_string(kUint32) +
                       ",\"count\":" + std::to_string(idx.size()) +
                       ",\"type\":\"SCALAR\"}");
  acc.indices = static_cast<int>(accessors_.size()) - 1;
  acc.triangles = per == 3 ? idx.size() / 3 : 0;
  return meshAccessors_.emplace(std::pair(ref.get(), unlit), std::move(acc)).first->second;
}

} // namespace x3d::runtime::extract::gltf_detail
