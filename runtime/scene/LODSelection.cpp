#include "LODSelection.hpp"

#include "GeometryFields.hpp"
#include "Mat4.hpp"
#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/LOD.hpp"
#include "x3d/nodes/Switch.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <typeinfo>
#include <vector>

namespace x3d::runtime {

int lodSelectLevel(const x3d::nodes::X3DNode &lod, double distToCenter) {
  const auto range = geombounds::getField<std::vector<float>>(lod, "range", {});
  if (range.empty()) return 0;
  int level = 0;
  for (float r : range) { if (distToCenter >= static_cast<double>(r)) ++level; else break; }
  return level;
}

double lodDistance(const x3d::core::SFVec3f &eyeLocal, const x3d::core::SFVec3f &center) {
  const double dx = static_cast<double>(eyeLocal.x) - center.x;
  const double dy = static_cast<double>(eyeLocal.y) - center.y;
  const double dz = static_cast<double>(eyeLocal.z) - center.z;
  return std::sqrt(dx * dx + dy * dy + dz * dz);
}

int lodChildIndex(const x3d::nodes::LOD &lod, const Mat4 &world,
                  const x3d::core::SFVec3f &eyeWorld) {
  const auto &children = lod.getChildren();
  if (children.empty()) return -1;
  const auto eye = world.inverse().transformPoint(eyeWorld);
  const double distance = lodDistance(eye, lod.getCenter());
  int level = 0;
  for (float r : lod.getRange()) { if (distance >= static_cast<double>(r)) ++level; else break; }
  return std::min(level, static_cast<int>(children.size()) - 1);
}

int activeLodChildIndex(const x3d::nodes::LOD &lod, const Mat4 &world,
                       const x3d::core::SFVec3f &eye, const ForcedLodLevels *levels,
                       const extract::PathKey &path) {
  if (levels && lod.getForceTransitions()) {
    const auto level = levels->find(path);
    if (level != levels->end() && level->second >= 0 &&
        static_cast<std::size_t>(level->second) < lod.getChildren().size())
      return level->second;
  }
  return lodChildIndex(lod, world, eye);
}

std::shared_ptr<x3d::nodes::X3DNode> traversedChild(const x3d::nodes::X3DNode &node,
    const Mat4 &world, const x3d::core::SFVec3f &eyeWorld,
    const ForcedLodLevels *levels, const extract::PathKey &path) {
  // The typed accessors read the stored list in place (no MFNode copy).
  if (typeid(node) == typeid(x3d::nodes::LOD)) {
    const auto &lod = x3d::core::nodeCast<const x3d::nodes::LOD>(node);
    const auto &kids = lod.getChildren();
    const int choice = activeLodChildIndex(lod, world, eyeWorld, levels, path);
    return choice >= 0 && choice < static_cast<int>(kids.size()) ? kids[choice] : nullptr;
  }
  const auto kids = geombounds::getField<std::vector<std::shared_ptr<x3d::nodes::X3DNode>>>(
      node, "children", {});
  if (kids.empty()) return {};
  int choice = -1;
  if (dynamic_cast<const x3d::nodes::Switch *>(&node) != nullptr) {
    choice = geombounds::getField<int>(node, "whichChoice", -1);
  } else if (const auto *lod = dynamic_cast<const x3d::nodes::LOD *>(&node)) {
    choice = activeLodChildIndex(*lod, world, eyeWorld, levels, path);
  }
  return choice >= 0 && choice < static_cast<int>(kids.size()) ? kids[choice] : nullptr;
}

} // namespace x3d::runtime
