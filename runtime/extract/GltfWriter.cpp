// Export entry points and render-item primitives, including KHR_gaussian_splatting.
#include "gltf/GltfWriterDetail.hpp"
#include "GeometryFields.hpp"
#include "SceneExtractor.hpp"

#include <algorithm>

namespace x3d::runtime::extract::gltf_detail {

// An SFNode field's value, or null when `n` has no SFNode field `name` (some
// nodes have an MFNode field of that name, e.g. RigidBody.geometry).
std::shared_ptr<X3DNode> sfNode(const X3DNode &n, const char *name) {
  for (const FieldInfo &f : n.fields())
    if (f.x3dName == name && f.type == X3DFieldType::SFNode && f.get)
      return geombounds::getNode(n, name);
  return nullptr;
}

Writer::Writer(const GltfWriteOptions &options, GltfWriteReport &report)
    : options_(options), report_(report) {}

// The X3D material node of an item's shape, or null.
const X3DNode *Writer::materialNodeOf(const RenderItem &item) {
  if (item.path.empty() || !item.path.back()) return nullptr;
  const auto appearance = sfNode(*item.path.back(), "appearance");
  if (!appearance) return nullptr;
  return sfNode(*appearance, "material").get();
}

const X3DNode *Writer::geometryNodeOf(const RenderItem &item) {
  if (item.path.empty() || !item.path.back()) return nullptr;
  return sfNode(*item.path.back(), "geometry").get();
}

void Writer::add(const RenderItem &item) {
  if (item.geometry_ext.kind == Geometry::Kind::Packed) {
    ++report_.skippedPacked;
    return;
  }
  // §41 volumes have no glTF form; their box mesh is not content.
  if (item.volume) {
    ++report_.skippedVolumes;
    return;
  }
  // §40 particles change every tick; a static file has no form for them.
  if (item.particles) {
    ++report_.skippedParticles;
    return;
  }
  const MeshData &mesh = *item.mesh;
  if (mesh.positions.empty() || mesh.indices.empty()) {
    ++report_.skippedEmpty;
    return;
  }
  if (item.shaderProgram) ++report_.droppedShaders;
  if (item.skin && item.skin->binding && !item.skin->binding->empty()) {
    if (addSkinned(item)) return;
    ++report_.staticSkins;
  }

  const MeshAccessors &acc = accessorsFor(item.mesh, unlitSurface(item.material, mesh));
  const int material =
      materialFor(item.material, mesh, acc, materialNodeOf(item));
  // Morph targets of an animated geometry, when they fit this mesh.
  const X3DNode *geometry = geometryNodeOf(item);
  const GltfMorph *morph = nullptr;
  if (const auto m = morphs_.find(geometry);
      m != morphs_.end() &&
      m->second->targets.front().positions.size() == mesh.positions.size() &&
      (!m->second->segment ||
       std::find(item.path.begin(), item.path.end(), m->second->segment) !=
           item.path.end()))
    morph = m->second;
  // Morph targets carry this placement's TextureTransform, which lives on
  // the appearance, so a morphed mesh is only shared by one appearance.
  const X3DNode *appearance = nullptr;
  if (morph && !item.path.empty() && item.path.back())
    appearance = sfNode(*item.path.back(), "appearance").get();
  // Equal geometry nodes share one mesh, so their morph targets tell them apart.
  const auto key = std::make_tuple(item.mesh.get(), material, appearance, morph);
  auto found = meshIndex_.find(key);
  if (found == meshIndex_.end()) {
    std::vector<std::string> attrs{"\"POSITION\":" +
                                   std::to_string(acc.position)};
    if (acc.normal >= 0)
      attrs.push_back("\"NORMAL\":" + std::to_string(acc.normal));
    if (acc.tangent >= 0)
      attrs.push_back("\"TANGENT\":" + std::to_string(acc.tangent));
    for (std::size_t i = 0; i < acc.texcoords.size(); ++i)
      attrs.push_back("\"TEXCOORD_" + std::to_string(i) +
                      "\":" + std::to_string(acc.texcoords[i]));
    if (acc.color >= 0)
      attrs.push_back("\"COLOR_0\":" + std::to_string(acc.color));
    const int mode = mesh.topology == Topology::Triangles ? 4
                     : mesh.topology == Topology::Lines ? 1 : 0;
    std::string targets, weights;
    if (mesh.splats) {
      const std::vector<std::string> &splat = splatAttributes(item.mesh);
      attrs.insert(attrs.end(), splat.begin(), splat.end());
      targets = ",\"extensions\":{\"KHR_gaussian_splatting\":{\"kernel\":\"ellipse\","
                "\"colorSpace\":\"" +
                std::string(mesh.splats->linearColor ? "lin_rec709_display"
                                                     : "srgb_rec709_display") +
                "\"}}";
      usesSplats_ = true;
      ++report_.splats;
    }
    if (morph) {
      const std::vector<std::string> &t = targetsFor(item, *morph, acc);
      targets = ",\"targets\":[" + join(t) + "]";
      std::vector<std::string> w(t.size(), "0");
      if (morph->weights.size() == t.size())
        for (std::size_t k = 0; k < t.size(); ++k) w[k] = num(morph->weights[k]);
      weights = ",\"weights\":[" + join(w) + "]";
    }
    meshes_.push_back("{\"primitives\":[{\"attributes\":{" + join(attrs) +
                      "},\"indices\":" + std::to_string(acc.indices) +
                      ",\"material\":" + std::to_string(material) +
                      ",\"mode\":" + std::to_string(mode) + targets + "}]" +
                      weights + nameMember(geometry) + "}");
    found = meshIndex_.emplace(key, static_cast<int>(meshes_.size()) - 1)
                .first;
  }

  std::string node = "{\"mesh\":" + std::to_string(found->second);
  std::string name;
  for (const X3DNode *n : item.path)
    if (n && !n->getDEF().empty()) name = n->getDEF();
  if (!name.empty()) node += ",\"name\":" + quote(name);

  // Without an animated Transform above it the item is a root carrying its
  // world matrix. Under one, it hangs off that Transform's node with
  // whatever is left of its world matrix, so the composed matrix is still
  // exactly item.worldTransform at export time.
  Mat4 below = Mat4::identity();
  int parent = contentParent(item.path, below);
  const Mat4 local =
      parent < 0 ? item.worldTransform : below.inverse() * item.worldTransform;
  if (!isIdentity(local)) node += "," + placement(parent, local);
  const int index = attach(parent, node);
  if (morph) morphNodes_[geometry].push_back(index);
  ++itemNodes_;
  report_.triangles += acc.triangles;
}

// KHR_gaussian_splatting attributes ("NAME":accessor) of a splat mesh:
// SCALE, ROTATION, OPACITY and the coefficients of every complete degree.
const std::vector<std::string> &Writer::splatAttributes(const MeshRef &mesh) {
  auto found = splatAttributes_.find(mesh.get());
  if (found != splatAttributes_.end()) return found->second;
  const SplatData &s = *mesh->splats;
  const std::string prefix = "\"KHR_gaussian_splatting:";
  std::vector<std::string> attrs;
  std::vector<float> data;
  for (const SFVec3f &v : s.scales) data.insert(data.end(), {v.x, v.y, v.z});
  attrs.push_back(prefix + "SCALE\":" + std::to_string(floatAccessor(data, 3, "VEC3", false)));
  data.clear();
  for (const SFVec4f &q : s.rotations) data.insert(data.end(), {q.x, q.y, q.z, q.w});
  attrs.push_back(prefix + "ROTATION\":" +
                  std::to_string(floatAccessor(data, 4, "VEC4", false)));
  attrs.push_back(prefix + "OPACITY\":" +
                  std::to_string(floatAccessor(s.opacities, 1, "SCALAR", false)));
  const std::size_t per = s.coefficientsPerSplat();
  for (int l = 0; l <= s.shDegree; ++l)
    for (int n = 0; n <= 2 * l; ++n) {
      const std::size_t k = static_cast<std::size_t>(l * l + n);
      data.clear();
      for (std::size_t i = 0; i < s.count(); ++i) {
        const SFVec3f &c = s.sh[i * per + k];
        data.insert(data.end(), {c.x, c.y, c.z});
      }
      attrs.push_back(prefix + "SH_DEGREE_" + std::to_string(l) + "_COEF_" +
                      std::to_string(n) + "\":" +
                      std::to_string(floatAccessor(data, 3, "VEC3", false)));
    }
  return splatAttributes_.emplace(mesh.get(), std::move(attrs)).first->second;
}

} // namespace x3d::runtime::extract::gltf_detail

namespace x3d::runtime::extract {

using gltf_detail::Writer;

std::string writeGlb(const std::vector<const RenderItem *> &shown,
                     const GltfSceneExtras &extras,
                     const GltfWriteOptions &options, GltfWriteReport *report) {
  std::vector<const RenderItem *> items = shown;
  for (const RenderItem &item : extras.zeroScaleItems) items.push_back(&item);
  GltfWriteReport local;
  GltfWriteReport &r = report ? *report : local;
  // gltfExtrasFrom reports what it skipped before the writer runs; keep it.
  const std::size_t skippedRoutes = report ? r.skippedAnimationRoutes : 0;
  const std::size_t skippedMotions = report ? r.skippedMotions : 0;
  std::vector<const X3DNode *> skippedRouteNodes;
  if (report) skippedRouteNodes = std::move(r.skippedRouteNodes);
  r = GltfWriteReport{};
  r.skippedAnimationRoutes = skippedRoutes;
  r.skippedMotions = skippedMotions;
  r.skippedRouteNodes = std::move(skippedRouteNodes);
  Writer writer(options, r);
  writer.setMorphs(extras.morphs);
  writer.setAnimations(extras.animations);
  writer.prepareSkins(items);
  writer.setEnvironment(extras);
  const auto overCap = [&](std::size_t bytes) {
    if (options.maxBytes && bytes > options.maxBytes)
      throw ParseResourceLimitError("glTF: maxBytes limit exceeded (" +
                                    std::to_string(options.maxBytes) + ")");
  };
  for (const RenderItem *item : items) {
    options.budget.check("writeGlb");
    if (item) writer.add(*item);
    overCap(writer.binaryBytes());
  }
  for (const LightDesc &light : extras.lights) {
    options.budget.check("writeGlb");
    writer.add(light);
  }
  for (const GltfCamera &camera : extras.cameras) {
    options.budget.check("writeGlb");
    writer.add(camera);
  }
  writer.addFogScopes(extras.localFogs);
  std::string glb = writer.finish();
  overCap(glb.size());
  return glb;
}

std::string writeGlb(const SceneExtractor &extractor,
                     const std::vector<RenderItemId> &ids,
                     const GltfWriteOptions &options, GltfWriteReport *report) {
  options.budget.check("writeGlb");
  std::vector<const RenderItem *> items;
  items.reserve(ids.size());
  // §18.4.7: a RenderedTexture's scene is drawn into the texture, which glTF
  // cannot express; only the main scene is written.
  for (RenderItemId id : ids)
    if (!extractor.item(id).renderedTexture) items.push_back(&extractor.item(id));
  GltfWriteReport local;
  GltfWriteReport &r = report ? *report : local;
  const GltfSceneExtras extras = gltfExtrasFrom(extractor, &r);
  return writeGlb(items, extras, options, &r);
}

} // namespace x3d::runtime::extract
