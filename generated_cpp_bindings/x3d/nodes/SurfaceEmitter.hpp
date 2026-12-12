#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DParticleEmitterNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class SurfaceEmitter
 * @brief SurfaceEmitter generates particles from the surface of an object.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/particleSystems.html#SurfaceEmitter
 */
class SurfaceEmitter : public virtual X3DParticleEmitterNode {
public:
  SurfaceEmitter() noexcept;

  ~SurfaceEmitter();

  static SFNode getDefaultSurface();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "emitter"; }

  static std::string componentName() { return "ParticleSystems"; }

  static int componentLevel() { return 2; }

  /**
   * SFNode; access: initializeOnly. Borrows the stored value.
   * @details The geometry node provides geometry used as the emitting surface.
   */
  const SFNode &getSurface() const { return _surface; }

  /**
   * @details Permitted X3D node types: "X3DGeometryNode"
   */
  static const std::vector<std::string> &acceptableSurfaceNodeTypes();

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setSurfaceUnchecked(const SFNode &value);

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

  void validateRanges(std::vector<RangeDiagnostic> &out) const override;

private:
  SFNode _surface;
};

} // namespace x3d::nodes
