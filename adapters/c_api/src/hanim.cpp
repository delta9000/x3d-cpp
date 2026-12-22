// H-Anim (§26): the HAnim 2.0 name tables, humanoid mass properties and
// joint-chain inverse kinematics.
#include "c_api_internal.hpp"

#include "HAnimIK.hpp"
#include "HAnimMass.hpp"
#include "HAnimNames.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"

#include <cmath>
#include <span>

using namespace x3d::c_api;
namespace hanim = x3d::runtime::hanim;

namespace {

std::span<const hanim::HAnimName> table(x3d_hanim_table which) {
  switch (which) {
  case X3D_HANIM_JOINTS: return hanim::standardJointNames();
  case X3D_HANIM_SEGMENTS: return hanim::standardSegmentNames();
  case X3D_HANIM_SITES: return hanim::standardSiteNames();
  default: throw Error{X3D_ERR_ARGUMENT, "unknown H-Anim name table"};
  }
}

bool finite3(const float *v) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }

} // namespace

extern "C" {

x3d_status x3d_hanim_name_count(x3d_hanim_table which, size_t *out) {
  return boundary([&] {
    auto &count = output(out);
    count = table(which).size();
  });
}

x3d_status x3d_hanim_name_at(x3d_hanim_table which, size_t index, x3d_hanim_name *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto names = table(which);
    require(index < names.size(), X3D_ERR_NOT_FOUND, "name index is out of range");
    const auto &n = names[index];
    result = {viewOf(n.name), viewOf(n.parent), n.loa};
  });
}

x3d_status x3d_session_hanim_mass(const x3d_session *pointer, const x3d_node *handle,
                                  x3d_mass_properties *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    require(dynamic_cast<const x3d::nodes::HAnimHumanoid *>(node.get()) != nullptr, X3D_ERR_TYPE,
            "node is not an HAnimHumanoid");
    const auto mass = hanim::humanoidMassProperties(session.runtime->context(), *node);
    result.mass = mass.mass;
    copy3(result.center_of_mass, mass.centerOfMass);
    std::copy(mass.inertia.begin(), mass.inertia.end(), result.inertia);
    result.segments = mass.segments;
  });
}

x3d_status x3d_session_hanim_ik(const x3d_session *pointer, const x3d_node *const *chain, size_t count,
                                const float effector[3], const float target[3], int32_t iterations,
                                float tolerance, float *rotations) {
  return boundary([&] {
    const auto &session = checkedSession(pointer);
    require(count > 0 && chain && effector && target && rotations, X3D_ERR_ARGUMENT,
            "chain, effector, target and rotations are required");
    require(count <= 4096, X3D_ERR_LIMIT, "joint chain is longer than 4096");
    require(finite3(effector) && finite3(target) && !std::isnan(tolerance), X3D_ERR_ARGUMENT,
            "effector, target and tolerance must be finite");
    std::vector<std::shared_ptr<sdk::X3DNode>> held;
    std::vector<const sdk::X3DNode *> joints;
    held.reserve(count);
    joints.reserve(count);
    for (size_t i = 0; i < count; ++i) {
      held.push_back(checkedNode(session, chain[i]));
      joints.push_back(held.back().get());
    }
    hanim::IkOptions options;
    if (iterations > 0) options.iterations = iterations;
    if (tolerance >= 0) options.tolerance = tolerance;
    const auto solved = hanim::solveJointChainIK(session.runtime->context(), joints,
                                                 {effector[0], effector[1], effector[2]},
                                                 {target[0], target[1], target[2]}, options);
    for (size_t i = 0; i < solved.size() && i < count; ++i) {
      const auto &r = solved[i].rotation;
      rotations[4 * i] = r.x;
      rotations[4 * i + 1] = r.y;
      rotations[4 * i + 2] = r.z;
      rotations[4 * i + 3] = r.angle;
    }
  });
}

} // extern "C"
