#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DParticlePhysicsModelNode.hpp"
#include <string>
#include <utility>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class ForcePhysicsModel
 * @brief ForcePhysicsModel applies a constant force value to the particles.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/particleSystems.html#ForcePhysicsModel
 */
class ForcePhysicsModel : public virtual X3DParticlePhysicsModelNode {
public:
  ForcePhysicsModel() noexcept;

  ~ForcePhysicsModel();

  static SFVec3f getDefaultForce();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "physics"; }

  static std::string componentName() { return "ParticleSystems"; }

  static int componentLevel() { return 1; }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details force field indicates strength and direction of the propelling
   * force on the particles (for example, default is Earth's gravity).
   */
  const SFVec3f &getForce() const { return _force; }

  /**
   * Access: inputOutput.
   * @details force field indicates strength and direction of the propelling
   * force on the particles (for example, default is Earth's gravity).
   */
  void setForce(const SFVec3f &value) { _force = value; }

  void setForce(SFVec3f &&value) { _force = std::move(value); }

  std::string nodeTypeName() const override;

  /**
   * Parent field used when an X3D-XML element omits containerField.
   */
  std::string defaultContainerField() const override;

  /**
   * Earliest X3D version that defines this node type (ADR-0077).
   */
  X3DVersion introducedIn() const override;

  /**
   * Own and inherited fields; the table lives for the lifetime of the program.
   */
  const FieldTable &fields() const override;

  void accept(NodeVisitor &visitor) const override;

private:
  SFVec3f _force;
};

} // namespace x3d::nodes
