#include "HAnimSkinImpl.hpp"

#include "CoreTypes.hpp"
#include "HAnimSkin.hpp"
#include "TransformSystem.hpp"
#include "Vec3.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/CoordinateDouble.hpp"
#include "x3d/nodes/Normal.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <cstring>
#include <memory>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace x3d::runtime::hanim {

using nodes::Coordinate;
using nodes::CoordinateDouble;
using nodes::HAnimDisplacer;
using nodes::HAnimHumanoid;
using nodes::HAnimJoint;
using nodes::Normal;
using nodes::X3DNode;

namespace {

using Ptr = std::shared_ptr<X3DNode>;
std::vector<Ptr> fieldNodes(const X3DNode &n, const char *name) {
  for (const auto &f : n.fields())
    if (f.x3dName == name && f.get && f.type == X3DFieldType::MFNode)
      return std::any_cast<std::vector<Ptr>>(f.get(n));
  return {};
}
Ptr node(const X3DNode &n, const char *name) {
  for (const auto &f : n.fields())
    if (f.x3dName == name && f.get && f.type == X3DFieldType::SFNode)
      return std::any_cast<Ptr>(f.get(n));
  return {};
}
std::vector<SFVec3f> points(const Ptr &n) {
  if (auto *c = dynamic_cast<const Coordinate *>(n.get())) return c->getPoint();
  std::vector<SFVec3f> out;
  if (auto *c = dynamic_cast<const CoordinateDouble *>(n.get()))
    for (const auto &p : c->getPoint()) out.push_back({float(p.x), float(p.y), float(p.z)});
  return out;
}
SFVec3f unit(SFVec3f a, SFVec3f fallback) {
  float length = std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z);
  return length > 0 && std::isfinite(length) ? vec3::scale(a,1/length) : fallback;
}

// Weights that miss 1 by no more than this add to 1: float sums round.
constexpr float kWeightRounding = 1e-5f;

// The blend adds three-component columns. The compiler's vector type keeps
// them in one register where the target has them. Compilers do not find this
// themselves in the loops below, and an array of four floats runs slower than
// scalars. Both forms do the same arithmetic in the same order: the GPU
// skinners match it bit for bit (ADR-0055).
#if defined(__GNUC__) && (defined(__SSE__) || defined(__ARM_NEON) || defined(__wasm_simd128__))
using Column = float __attribute__((vector_size(16)));
inline Column column(const float *p) {
  Column c;
  std::memcpy(&c, p, sizeof c);
  return c;
}
inline SFVec3f vec(const Column &c) { return {c[0], c[1], c[2]}; }
#else
using Column = SFVec3f;
inline Column column(const float *p) { return {p[0], p[1], p[2]}; }
inline Column operator+(const Column &a, const Column &b) { return vec3::add(a, b); }
inline Column operator*(const Column &a, float s) { return vec3::scale(a, s); }
inline SFVec3f vec(const Column &c) { return c; }
#endif

// As Mat4::transformPoint and Mat4::transformDirection.
inline Column directionColumn(const Mat4 &m, const SFVec3f &d) {
  const float *c = m.m.data();
  return column(c) * d.x + column(c + 4) * d.y + column(c + 8) * d.z;
}
inline Column pointColumn(const Mat4 &m, const SFVec3f &p) {
  return directionColumn(m, p) + column(m.m.data() + 12);
}

} // namespace

namespace detail {

bool usesSkinNormal(const X3DNode &humanoid, const X3DNode &geometry) {
  const auto skinNormal = node(humanoid, "skinNormal");
  return !skinNormal || skinNormal == node(geometry, "normal");
}

// Skin one bind-pose direction with the influences of source coordinate
// `coordinate`: normalize(sum w * (M_j)3x3 * d).
SFVec3f deformDirectionWithCoordinate(const SkinBinding &b, const std::vector<Mat4> &matrices,
                                      std::uint32_t coordinate, SFVec3f bind) {
  const std::size_t source = coordinate;
  if (source + 1 >= b.influenceOffset.size()) return bind;
  const auto first = b.influenceOffset[source];
  const auto last = b.influenceOffset[source + 1];
  if (first >= last || last > b.influences.size()) return bind;
  const Influence *influence = b.influences.data() + first;
  const Influence *end = b.influences.data() + last;
  const Mat4 *joints = matrices.data();
  const std::size_t jointCount = matrices.size();
  Column sum{};
  for (; influence != end; ++influence)
    if (influence->joint < jointCount)
      sum = sum + directionColumn(joints[influence->joint], bind) * influence->weight;
  return unit(vec(sum), bind);
}

} // namespace detail

SkinBinding compileBinding(const X3DNode &humanoid,
                            const geo::GeoProjection &projection) {
  SkinBinding b;
  b.humanoid = &humanoid;
  auto *h = dynamic_cast<const HAnimHumanoid *>(&humanoid);
  if (!h) { b.influenceOffset={0}; return b; }
  // X3D §26.3.2 / 19774-1 §6.2: authored binding sources take precedence.
  auto sourceCoord=node(*h,"skinCoord"), bindCoord=node(*h,"skinBindingCoords");
  b.bindPositions=points(bindCoord ? bindCoord : sourceCoord);
  auto sourceNormal=node(*h,"skinNormal"), bindNormal=node(*h,"skinBindingNormals");
  auto *normal=dynamic_cast<const Normal *>((bindNormal ? bindNormal : sourceNormal).get());
  if (normal) b.bindNormals=normal->getVector();
  if (bindCoord && b.bindPositions.size()!=points(sourceCoord).size())
    b.diagnostics.push_back("skinBindingCoords length mismatch");
  if (bindNormal) {
    auto *src=dynamic_cast<const Normal *>(sourceNormal.get());
    if (src && b.bindNormals.size()!=src->getVector().size())
      b.diagnostics.push_back("skinBindingNormals length mismatch");
  }
  std::unordered_set<const X3DNode *> seen;
  for (const auto &n : h->getJoints())
    if (dynamic_cast<const HAnimJoint *>(n.get()) && seen.insert(n.get()).second)
      b.joints.push_back(n.get());
  std::unordered_set<const X3DNode *> visited;
  auto walk = [&](auto &&self, const Ptr &n) -> void {
    if (!n || !visited.insert(n.get()).second) return;
    if (auto *j=dynamic_cast<const HAnimJoint *>(n.get()))
      if (!j->getSkinCoordIndex().empty() && seen.insert(n.get()).second) b.joints.push_back(n.get());
    for (const auto &c : fieldNodes(*n,"children")) self(self,c);
  };
  for (const auto &n : h->getSkeleton()) walk(walk,n);
  const auto &bp=h->getJointBindingPositions();
  const auto &br=h->getJointBindingRotations();
  const auto &bs=h->getJointBindingScales();
  const bool authoredBinding=!bp.empty() || !br.empty() || !bs.empty();
  // 19774-1 §6.2: the binding values are applied "to the corresponding Joint
  // objects", i.e. they replace each Joint's own translation/rotation/scale, so
  // a Joint's bind matrix composes with its skeleton parents' bind matrices. A
  // single value applies to all; otherwise by position in the joints list.
  auto localBind=[&](const X3DNode *n) {
    auto *joint=dynamic_cast<const HAnimJoint *>(n);
    if (!joint) return TransformSystem::isTransform(n)
        ? TransformSystem::localMatrix(n, projection) : Mat4::identity();
    auto it=std::find_if(h->getJoints().begin(),h->getJoints().end(),
                         [&](const auto &p){return p.get()==n;});
    size_t slot=it==h->getJoints().end() ? h->getJoints().size() : size_t(it-h->getJoints().begin());
    auto value=[slot](const auto &a, const auto &fallback) {
      return a.empty() ? fallback : a.size()==1 ? a.front() : slot<a.size() ? a[slot] : fallback;
    };
    return transformMatrix(value(bp,SFVec3f{0,0,0}),value(br,SFRotation{0,0,1,0}),
                           value(bs,SFVec3f{1,1,1}),joint->getCenter(),joint->getScaleOrientation());
  };
  std::unordered_map<const X3DNode *,Mat4> bindWorld;
  if (authoredBinding) {
    std::unordered_set<const X3DNode *> bound;
    auto bindWalk=[&](auto &&self,const Ptr &n,const Mat4 &parent)->void {
      if (!n || !bound.insert(n.get()).second) return;
      Mat4 m=parent*localBind(n.get());
      bindWorld.emplace(n.get(),m);
      for (const auto &c : fieldNodes(*n,"children")) self(self,c,m);
    };
    for (const auto &n : h->getSkeleton()) bindWalk(bindWalk,n,Mat4::identity());
  }
  for (const auto *joint : b.joints) {
    if (!authoredBinding) { b.inverseBind.push_back(Mat4::identity()); continue; }
    auto it=bindWorld.find(joint);
    b.inverseBind.push_back((it==bindWorld.end() ? localBind(joint) : it->second).inverse());
  }
  for (const auto &[name,count] : {std::pair{"jointBindingPositions",bp.size()},
                                   {"jointBindingRotations",br.size()},
                                   {"jointBindingScales",bs.size()}})
    if (count>1 && count!=h->getJoints().size())
      b.diagnostics.push_back(std::string(name)+" length mismatch");
  std::vector<std::vector<Influence>> perVertex(b.bindPositions.size());
  for (size_t j=0;j<b.joints.size();++j) {
    auto *joint=dynamic_cast<const HAnimJoint *>(b.joints[j]);
    const auto &ids=joint->getSkinCoordIndex();
    const auto &weights=joint->getSkinCoordWeight();
    if (ids.size()!=weights.size()) b.diagnostics.push_back("skinCoordIndex/skinCoordWeight length mismatch");
    for (size_t k=0;k<std::min(ids.size(),weights.size());++k) {
      if (ids[k]<0 || size_t(ids[k])>=perVertex.size()) {
        b.diagnostics.push_back("skinCoordIndex out of range"); continue;
      }
      if (weights[k]<0 || !std::isfinite(weights[k])) {
        // Reported and left out: a negative or non-finite weight would
        // normalize into an influence outside [0,1].
        b.diagnostics.push_back("invalid skinCoordWeight"); continue;
      }
      perVertex[ids[k]].push_back({std::uint32_t(j),weights[k]});
    }
    for (const auto &n : joint->getDisplacers()) {
      auto *d=dynamic_cast<const HAnimDisplacer *>(n.get());
      if (!d) continue;
      JointDisplacer out; out.node=n.get(); out.joint=std::uint32_t(j);
      const auto &di=d->getCoordIndex();
      const auto &ds=d->getDisplacements();
      if (di.size()!=ds.size()) b.diagnostics.push_back("displacer index/displacement length mismatch");
      for (size_t k=0;k<std::min(di.size(),ds.size());++k) {
        if (di[k]<0 || size_t(di[k])>=perVertex.size()) {
          b.diagnostics.push_back("displacer index out of range"); continue;
        }
        out.index.push_back(std::uint32_t(di[k])); out.displacement.push_back(ds[k]);
      }
      b.displacers.push_back(std::move(out));
    }
  }
  // X3D 4.1: displacers on the Humanoid itself act on skinCoord directly.
  for (const auto &n : h->getDisplacers()) {
    auto *d=dynamic_cast<const HAnimDisplacer *>(n.get());
    if (!d) continue;
    JointDisplacer out; out.node=n.get(); out.joint=JointDisplacer::kHumanoid;
    const auto &di=d->getCoordIndex();
    const auto &ds=d->getDisplacements();
    if (di.size()!=ds.size()) b.diagnostics.push_back("displacer index/displacement length mismatch");
    for (size_t k=0;k<std::min(di.size(),ds.size());++k) {
      if (di[k]<0 || size_t(di[k])>=perVertex.size()) {
        b.diagnostics.push_back("displacer index out of range"); continue;
      }
      out.index.push_back(std::uint32_t(di[k])); out.displacement.push_back(ds[k]);
    }
    b.displacers.push_back(std::move(out));
  }
  b.influenceOffset.push_back(0);
  for (auto &v : perVertex) {
    if (!v.empty()) {
      float sum=0; for (const auto &in : v) sum+=in.weight;
      if (!(sum>0) || !std::isfinite(sum)) {
        b.diagnostics.push_back("non-positive influence sum"); v.clear();
      } else if (sum < 1 - kWeightRounding) {
        // 19774-1 §4.4: a joint moves a vertex by the factor of its weight.
        // What the weights leave of a vertex stays at the bind position.
        v.push_back({std::uint32_t(b.joints.size()), 1 - sum});
        b.hasRest = true;
      } else for (auto &in : v) in.weight/=sum;
    }
    b.influences.insert(b.influences.end(),v.begin(),v.end());
    b.influenceOffset.push_back(std::uint32_t(b.influences.size()));
  }
  return b;
}

SkinPose evaluatePose(const SkinBinding &b,
                      const geo::GeoProjection &projection) {
  SkinPose pose;
  std::unordered_map<const X3DNode *,Mat4> matrices;
  matrices.reserve(b.joints.size());
  auto walk=[&](auto &&self,const Ptr &n,const Mat4 &parent)->void {
    if (!n) return;
    auto [it, first] = matrices.try_emplace(n.get());
    if (!first) return; // First skeleton path wins, including for shared joints.
    Mat4 &m = it->second;
    // Only exact generated joints have fixed field accessors. Read the live
    // transform and children directly without copying the child list.
    const auto &node = *n;
    if (typeid(node) == typeid(HAnimJoint)) {
      const auto &joint = x3d::core::nodeCast<const HAnimJoint>(node);
      m = parent * transformMatrix(joint.getTranslation(), joint.getRotation(), joint.getScale(),
                                   joint.getCenter(), joint.getScaleOrientation());
      for (const auto &c : joint.getChildren()) self(self, c, m);
      return;
    }
    m=TransformSystem::isTransform(n.get())
        ? parent*TransformSystem::localMatrix(n.get(), projection) : parent;
    for (const auto &c : fieldNodes(*n,"children")) self(self,c,m);
  };
  if (auto *h=dynamic_cast<const HAnimHumanoid *>(b.humanoid)) for (const auto &n : h->getSkeleton())
    walk(walk,n,Mat4::identity()); // Humanoid's own TRS is excluded.
  pose.jointMatrix.reserve(b.joints.size());
  pose.palette.reserve(b.paletteSize());
  for (size_t j=0;j<b.joints.size();++j) {
    auto it=matrices.find(b.joints[j]);
    Mat4 m=it==matrices.end()
        ? TransformSystem::localMatrix(b.joints[j], projection) : it->second;
    pose.jointMatrix.push_back(m);
    pose.palette.push_back(m*b.inverseBind[j]);
  }
  if (b.hasRest) pose.palette.push_back(Mat4::identity());
  for (const auto &d : b.displacers) {
    auto *n=dynamic_cast<const HAnimDisplacer *>(d.node);
    pose.displacerWeight.push_back(n ? n->getWeight() : 0);
  }
  return pose;
}

namespace detail {

Mat4 inverseTranspose(const Mat4 &m) {
  const Mat4 inverse = m.inverse();
  Mat4 out;
  for (int col = 0; col < 4; ++col)
    for (int row = 0; row < 4; ++row) out.m[col*4+row] = inverse.m[row*4+col];
  return out;
}

void deformSources(const SkinBinding &b,const SkinPose &pose,std::vector<SFVec3f> &positions,
                   std::vector<SFVec3f> *normals) {
  // Humanoid displacers reshape the bind mesh before skinning.
  positions=b.bindPositions;
  for (size_t d=0;d<b.displacers.size() && d<pose.displacerWeight.size();++d) {
    const auto &item=b.displacers[d];
    if (item.joint!=JointDisplacer::kHumanoid || pose.displacerWeight[d]==0) continue;
    for (size_t k=0;k<item.index.size();++k)
      if (item.index[k]<positions.size())
        positions[item.index[k]]=vec3::add(positions[item.index[k]],
          vec3::scale(item.displacement[k],pose.displacerWeight[d]));
  }
  std::vector<Mat4> inverse;
  if (normals) {
    inverse.reserve(pose.palette.size());
    for (const auto &m : pose.palette) inverse.push_back(inverseTranspose(m));
  }
  const auto *palette = pose.palette.data();
  const auto *normalPalette = inverse.data();
  const auto jointCount = pose.palette.size();
  for (size_t i = 0; i < positions.size() && i + 1 < b.influenceOffset.size(); ++i) {
    const auto first = b.influenceOffset[i], last = b.influenceOffset[i + 1];
    if (first >= last || last > b.influences.size()) continue;
    const SFVec3f source = positions[i];
    const bool hasNormal = normals && i < normals->size();
    const SFVec3f bindNormal = hasNormal ? (*normals)[i] : SFVec3f{};
    Column p{}, n{};
    const auto *end = b.influences.data() + last;
    for (auto *in = b.influences.data() + first; in != end; ++in) {
      if (in->joint >= jointCount) continue;
      p = p + pointColumn(palette[in->joint], source) * in->weight;
      if (hasNormal) n = n + directionColumn(normalPalette[in->joint], bindNormal) * in->weight;
    }
    positions[i] = vec(p);
    if (hasNormal) (*normals)[i] = unit(vec(n), bindNormal);
  }
  // 19774-1 §6.6: Joint offsets follow skinning and use joint-local directions.
  for (size_t d=0;d<b.displacers.size() && d<pose.displacerWeight.size();++d) {
    const auto &item=b.displacers[d];
    if (pose.displacerWeight[d]==0) continue;
    if (item.joint>=pose.jointMatrix.size()) continue; // incl. kHumanoid, applied above
    for (size_t k=0;k<item.index.size();++k)
      if (item.index[k]<positions.size())
        positions[item.index[k]]=vec3::add(positions[item.index[k]],
          vec3::scale(pose.jointMatrix[item.joint].transformDirection(item.displacement[k]),pose.displacerWeight[d]));
  }
}

} // namespace detail

void deform(const SkinBinding &b,const SkinPose &pose,std::vector<SFVec3f> &positions,
            std::vector<SFVec3f> *normals) {
  if (normals) *normals=b.bindNormals;
  detail::deformSources(b,pose,positions,normals);
}

} // namespace x3d::runtime::hanim
