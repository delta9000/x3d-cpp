// A surface hit and its scene path, shared by picking, navigation and input.
#ifndef X3D_RUNTIME_PICK_RESULT_HPP
#define X3D_RUNTIME_PICK_RESULT_HPP

#include "x3d/core/X3Dtypes.hpp"

#include <cstdint>
#include <vector>

namespace x3d::runtime {

using x3d::core::SFVec2f;
using x3d::core::SFVec3f;
using x3d::nodes::X3DNode;

struct PickResult {
  bool hit = false;
  // The layer the hit belongs to (null = layer 0).
  const X3DNode *layer = nullptr;
  X3DNode *node = nullptr;
  SFVec3f point{0,0,0};
  float distance = 0.0f;
  // Root-to-hit path, world-space normal and texture coordinate at the hit.
  // Analytic primitives use §13 parameterization; meshes use barycentric interpolation.
  std::vector<const X3DNode *> path;
  SFVec3f normal{0,0,0};
  SFVec2f texCoord{0,0};
  // True if the pick walk hit maxVisits and stopped early — the result is a
  // partial best-so-far over a pathologically wide (acyclic "doubling DAG") scene.
  bool budgetExceeded = false;
  X3DNode *geometry = nullptr;
  // Triangle ordinal and weights in index-buffer order. Analytic and proxy
  // surfaces have no triangle.
  std::uint32_t triangleIndex = UINT32_MAX;
  SFVec3f barycentric{0,0,0};
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PICK_RESULT_HPP
