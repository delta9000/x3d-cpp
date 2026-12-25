#include "gltf/GltfWriterDetail.hpp"
#include "FieldRead.hpp"
#include "GeometryFields.hpp"
#include "HAnimSkin.hpp"
#include "HAnimSkinImpl.hpp"
#include "RecursionLimits.hpp"
#include "RenderPlacement.hpp"
#include "TransformSystem.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

namespace x3d::runtime::extract::gltf_detail {

// Keep the humanoid and palette joints of every skinned item as glTF
// nodes, before any item is placed, so rigid parts and skins hang from
// the same joint nodes.
void Writer::prepareSkins(const std::vector<const RenderItem *> &items) {
  for (const RenderItem *item : items) {
    if (!item || !item->skin || !item->skin->binding) continue;
    const hanim::SkinBinding &b = *item->skin->binding;
    if (b.empty() || !b.humanoid) continue;
    keptTransforms_.insert(b.humanoid);
    keptTransforms_.insert(b.joints.begin(), b.joints.end());
    // Any Transform inside skin is part of this placement's frame, shared
    // by the rigid vertices and the real joints.
    auto humanoid = std::find(item->path.begin(), item->path.end(), b.humanoid);
    for (auto p = humanoid; p != item->path.end(); ++p)
      if (TransformSystem::isTransform(*p)) keptTransforms_.insert(*p);
  }
}

// Every node below `humanoid`'s skeleton, as the chain from the skeleton
// root down to it (the path the extractor walks; the first chain wins).
const std::unordered_map<const X3DNode *, PathKey> &
Writer::skeletonOf(const X3DNode *humanoid) {
  if (const auto found = skeletons_.find(humanoid); found != skeletons_.end())
    return found->second;
  auto &out = skeletons_[humanoid];
  PathKey chain;
  std::function<void(const X3DNode *)> rec = [&](const X3DNode *n) {
    if (!n || chain.size() >= kMaxNestingDepth || out.count(n)) return;
    chain.push_back(n);
    out.emplace(n, chain);
    forEachChildNode(*n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
      if (f.x3dName == "children") rec(c.get());
    });
    chain.pop_back();
  };
  forEachChildNode(*humanoid, [&](const FieldInfo &f,
                                  const std::shared_ptr<X3DNode> &c) {
    if (f.x3dName == "skeleton") rec(c.get());
  });
  return out;
}

const std::string &Writer::jointName(const HAnimJoint &joint) {
  return joint.getName().empty() ? joint.getDEF() : joint.getName();
}

// The glTF skin of one placement of a humanoid's skin (`frame`: the
// shape's ancestors). Joint 0 is a node with the frame's world matrix and
// an identity inverse bind, for what no joint weights: whole vertices and
// the binding's rest entry. Joint j+1 is
// palette joint j with B_j^-1 from the binding.
int Writer::skinFor(const hanim::SkinBinding &b, const PathKey &frame) {
  const auto key = std::make_pair(&b, frame);
  if (const auto found = skinIndex_.find(key); found != skinIndex_.end())
    return found->second;
  Mat4 below = Mat4::identity();
  const int anchor = contentParent(frame, below);
  auto &marker = skinMarkers_[anchor];
  marker.humanoid = dynamic_cast<const HAnimHumanoid *>(b.humanoid);
  std::vector<std::string> joints{std::to_string(anchor)};
  const Mat4 identity = Mat4::identity();
  std::vector<float> inverse(identity.m.begin(), identity.m.end());
  const auto &skeleton = skeletonOf(b.humanoid);
  for (std::size_t j = 0; j < b.joints.size(); ++j) {
    PathKey path = frame;
    if (const auto chain = skeleton.find(b.joints[j]); chain != skeleton.end())
      path.insert(path.end(), chain->second.begin(), chain->second.end());
    else
      path.push_back(b.joints[j]); // posed alone, as evaluatePose does
    const int node = contentParent(path, below);
    joints.push_back(std::to_string(node));
    marker.jointNames.emplace(node, jointName(dynamic_cast<const HAnimJoint &>(*b.joints[j])));
    const Mat4 &m = j < b.inverseBind.size() ? b.inverseBind[j] : Mat4::identity();
    inverse.insert(inverse.end(), m.m.begin(), m.m.end());
  }
  std::string json = "{";
  if (!b.humanoid->getDEF().empty())
    json += "\"name\":" + quote(b.humanoid->getDEF()) + ",";
  json += "\"skeleton\":" + std::to_string(anchor) +
          ",\"joints\":[" + join(joints) + "],\"inverseBindMatrices\":" +
          std::to_string(floatAccessor(inverse, 16, "MAT4", false, 0)) + "}";
  skins_.push_back(json);
  report_.skins = skins_.size();
  return skinIndex_.emplace(key, static_cast<int>(skins_.size()) - 1).first->second;
}

// A skinned item as a glTF skinned mesh: the binding's bind-pose
// coordinates and normals, JOINTS_n/WEIGHTS_n from its influences (every
// influence, four per set), and its Joint displacers as morph targets.
// glTF composes joint world * inverse bind, which is the humanoid's world
// matrix times D_j = C_j B_j^-1, so the posed mesh matches deformedMesh().
// False when the corners do not map to skin coordinates.
bool Writer::addSkinned(const RenderItem &item) {
  const hanim::SkinBinding &b = *item.skin->binding;
  const MeshData &mesh = *item.mesh;
  const std::size_t n = mesh.positions.size();
  if (item.path.size() < 2) return false;
  const auto leaf = item.path.end() - 1;
  const auto humanoid = std::find(item.path.begin(), leaf, b.humanoid);
  if (mesh.sourceCoordIndex.size() != n || !dynamic_cast<const HAnimHumanoid *>(b.humanoid) ||
      b.influenceOffset.size() != b.bindPositions.size() + 1 ||
      humanoid == leaf ||
      std::any_of(b.joints.begin(), b.joints.end(), [](const X3DNode *joint) {
        return !dynamic_cast<const HAnimJoint *>(joint);
      }))
    return false;
  for (std::uint32_t source : mesh.sourceCoordIndex)
    if (source >= b.bindPositions.size()) return false;

  // Match the full instance path used by contentParent, including groups
  // above the last transform. Sibling shapes in that frame share one skin.
  auto end = leaf;
  while (end > humanoid + 1 && !TransformSystem::isTransform(*(end - 1))) --end;
  const PathKey frame(item.path.begin(), end);
  const int skin = skinFor(b, frame);
  const auto meshKey = std::make_pair(item.mesh.get(), &b);
  auto bound = skinMeshes_.find(meshKey);
  if (bound == skinMeshes_.end()) {
    auto bind = std::make_shared<MeshData>(mesh);
    for (std::size_t i = 0; i < n; ++i)
      bind->positions[i] = b.bindPositions[mesh.sourceCoordIndex[i]];
    if (!b.bindNormals.empty() && mesh.sourceNormalIndex.size() == n &&
        bind->normals.size() == n && item.geometry.node &&
        hanim::detail::usesSkinNormal(*b.humanoid, *item.geometry.node))
      for (std::size_t i = 0; i < n; ++i)
        if (mesh.sourceNormalIndex[i] < b.bindNormals.size())
          bind->normals[i] = b.bindNormals[mesh.sourceNormalIndex[i]];
    bound = skinMeshes_.emplace(meshKey, SkinMesh{MeshRef(std::move(bind)), {}, {}}).first;
    SkinMesh &sm = bound->second;
    sm.attributes = skinAttributes(b, mesh.sourceCoordIndex);
    sm.targets = displacerTargets(b, mesh.sourceCoordIndex);
  }
  const SkinMesh &sm = bound->second;
  const MeshAccessors &acc = accessorsFor(sm.mesh, unlitSurface(item.material, *sm.mesh));
  const int material = materialFor(item.material, *sm.mesh, acc, materialNodeOf(item));
  const auto key = std::make_tuple(sm.mesh.get(), material);
  auto found = skinMeshIndex_.find(key);
  if (found == skinMeshIndex_.end()) {
    std::vector<std::string> attrs{"\"POSITION\":" + std::to_string(acc.position)};
    if (acc.normal >= 0) attrs.push_back("\"NORMAL\":" + std::to_string(acc.normal));
    if (acc.tangent >= 0) attrs.push_back("\"TANGENT\":" + std::to_string(acc.tangent));
    for (std::size_t i = 0; i < acc.texcoords.size(); ++i)
      attrs.push_back("\"TEXCOORD_" + std::to_string(i) +
                      "\":" + std::to_string(acc.texcoords[i]));
    if (acc.color >= 0) attrs.push_back("\"COLOR_0\":" + std::to_string(acc.color));
    attrs.insert(attrs.end(), sm.attributes.begin(), sm.attributes.end());
    const int mode = sm.mesh->topology == Topology::Triangles ? 4
                     : sm.mesh->topology == Topology::Lines ? 1 : 0;
    std::string targets, weights;
    if (!sm.targets.empty()) {
      targets = ",\"targets\":[" + join(sm.targets) + "]";
      std::vector<std::string> w;
      w.reserve(b.displacers.size());
      for (const hanim::JointDisplacer &d : b.displacers)
        w.push_back(num(geombounds::getField<float>(*d.node, "weight", 0.0f)));
      weights = ",\"weights\":[" + join(w) + "]";
    }
    meshes_.push_back("{\"primitives\":[{\"attributes\":{" + join(attrs) +
                      "},\"indices\":" + std::to_string(acc.indices) +
                      ",\"material\":" + std::to_string(material) +
                      ",\"mode\":" + std::to_string(mode) + targets + "}]" +
                      weights + nameMember(geometryNodeOf(item)) + "}");
    found = skinMeshIndex_.emplace(key, static_cast<int>(meshes_.size()) - 1).first;
  }

  // glTF ignores a skinned mesh node's transform. Keep the scope if it
  // carries a LocalFog, even though the mesh pose comes from its joints.
  std::string node = "{\"mesh\":" + std::to_string(found->second) +
                     ",\"skin\":" + std::to_string(skin);
  std::string name;
  for (const X3DNode *p : item.path)
    if (p && !p->getDEF().empty()) name = p->getDEF();
  if (!name.empty()) node += ",\"name\":" + quote(name);
  int parent = -1;
  if (!fogScopes_.empty()) {
    PathKey scope = item.path;
    while (!scope.empty() && !fogScopes_.count(scope)) scope.pop_back();
    if (!scope.empty()) {
      Mat4 below;
      parent = contentParent(scope, below);
    }
  }
  const int index = attach(parent, node);
  if (!sm.targets.empty()) {
    skinMeshNodes_[b.humanoid].push_back(index);
    for (std::size_t d = 0; d < b.displacers.size(); ++d)
      skinDisplacers_[b.displacers[d].node] = {&b, d};
  }
  ++itemNodes_;
  report_.triangles += acc.triangles;
  return true;
}

// JOINTS_n / WEIGHTS_n attributes ("NAME":accessor) for corners mapped to
// skin coordinates by `sources`. Joint 0 holds unweighted vertices and what is
// left of partly weighted ones.
std::vector<std::string> Writer::skinAttributes(const hanim::SkinBinding &b,
                                                const std::vector<std::uint32_t> &sources) {
  std::size_t width = 1;
  for (std::uint32_t s : sources)
    width = std::max<std::size_t>(width, b.influenceOffset[s + 1] - b.influenceOffset[s]);
  const std::size_t sets = (width + 3) / 4;
  const bool wide = b.joints.size() + 1 > 256;
  std::vector<std::string> out;
  for (std::size_t set = 0; set < sets; ++set) {
    std::vector<std::uint16_t> joints;
    std::vector<float> weights;
    for (std::uint32_t s : sources) {
      const std::uint32_t begin = b.influenceOffset[s], end = b.influenceOffset[s + 1];
      for (std::size_t k = 0; k < 4; ++k) {
        const std::size_t at = set * 4 + k;
        if (begin == end) {
          joints.push_back(0);
          weights.push_back(at == 0 ? 1.0f : 0.0f);
        } else if (begin + at < end && b.influences[begin + at].joint < b.paletteSize()) {
          const std::uint32_t joint = b.influences[begin + at].joint;
          joints.push_back(static_cast<std::uint16_t>(joint < b.joints.size() ? joint + 1 : 0));
          weights.push_back(b.influences[begin + at].weight);
        } else {
          joints.push_back(0);
          weights.push_back(0.0f);
        }
      }
    }
    int v;
    if (wide) {
      v = view(joints.data(), joints.size() * sizeof(std::uint16_t), kArrayBuffer);
    } else {
      std::vector<std::uint8_t> narrow;
      narrow.reserve(joints.size());
      for (std::uint16_t j : joints) narrow.push_back(static_cast<std::uint8_t>(j));
      v = view(narrow.data(), narrow.size(), kArrayBuffer);
    }
    accessors_.push_back("{\"bufferView\":" + std::to_string(v) +
                         ",\"componentType\":" + (wide ? "5123" : "5121") +
                         ",\"count\":" + std::to_string(sources.size()) +
                         ",\"type\":\"VEC4\"}");
    out.push_back("\"JOINTS_" + std::to_string(set) +
                  "\":" + std::to_string(accessors_.size() - 1));
    out.push_back("\"WEIGHTS_" + std::to_string(set) + "\":" +
                  std::to_string(floatAccessor(weights, 4, "VEC4", false)));
  }
  return out;
}

// One morph target per Joint displacer. X3D adds weight * C_owner *
// displacement after skinning; a glTF target is added before, so the
// offset is stored as B_owner * displacement, which skinning turns into
// C_owner * displacement for a vertex the owning joint fully weights.
std::vector<std::string> Writer::displacerTargets(const hanim::SkinBinding &b,
                                                  const std::vector<std::uint32_t> &sources) {
  std::vector<std::string> out;
  for (const hanim::JointDisplacer &d : b.displacers) {
    std::vector<SFVec3f> offset(b.bindPositions.size(), SFVec3f{0, 0, 0});
    const Mat4 bind = d.joint < b.inverseBind.size() ? b.inverseBind[d.joint].inverse()
                                                     : Mat4::identity();
    for (std::size_t k = 0; k < d.index.size() && k < d.displacement.size(); ++k) {
      if (d.index[k] >= offset.size()) continue;
      const SFVec3f v = bind.transformDirection(d.displacement[k]);
      SFVec3f &o = offset[d.index[k]];
      o = {o.x + v.x, o.y + v.y, o.z + v.z};
    }
    std::vector<float> flat;
    for (std::uint32_t s : sources) {
      const SFVec3f &o = offset[s];
      flat.insert(flat.end(), {std::isfinite(o.x) ? o.x : 0.0f,
                               std::isfinite(o.y) ? o.y : 0.0f,
                               std::isfinite(o.z) ? o.z : 0.0f});
    }
    out.push_back("{\"POSITION\":" +
                  std::to_string(floatAccessor(flat, 3, "VEC3", true)) + "}");
  }
  return out;
}

} // namespace x3d::runtime::extract::gltf_detail
