#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DParticlePhysicsModelNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class BoundedPhysicsModel
 * @brief BoundedPhysicsModel provides user-defined geometrical boundaries for
 * particle motion.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/particleSystems.html#BoundedPhysicsModel
 */
class BoundedPhysicsModel : public virtual X3DParticlePhysicsModelNode {
public:
  BoundedPhysicsModel() noexcept;

  ~BoundedPhysicsModel();

  static SFNode getDefaultGeometry();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "physics"; }

  static std::string componentName() { return "ParticleSystems"; }

  static int componentLevel() { return 2; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained geometry node provides the geometry used
   * for each particle when the parent ParticleSystem node has
   * geometryType=GEOMETRY.
   */
  const SFNode &getGeometry() const { return _geometry; }

  /**
   * @details Permitted X3D node types: "X3DGeometryNode"
   */
  static const std::vector<std::string> &acceptableGeometryNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained geometry node provides the geometry used
   * for each particle when the parent ParticleSystem node has
   * geometryType=GEOMETRY.
   */
  void setGeometry(const SFNode &value);

  void setGeometry(SFNode &&value);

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
  SFNode _geometry;
};

} // namespace x3d::nodes
