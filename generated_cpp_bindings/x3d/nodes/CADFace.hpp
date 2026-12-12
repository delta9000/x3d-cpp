#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DBoundedObject.hpp"
#include "x3d/nodes/X3DProductStructureChildNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class CADFace
 * @brief CADFace holds geometry representing one face in a Computer-Aided
 * Design (CAD) CADPart.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/CADGeometry.html#CADFace
 */
class CADFace : public virtual X3DProductStructureChildNode,
                public virtual X3DBoundedObject {
public:
  CADFace() noexcept;

  ~CADFace();

  static SFNode getDefaultShape();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "CADGeometry"; }

  static int componentLevel() { return 2; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Contained Shape for this CADPart.
   */
  const SFNode &getShape() const { return _shape; }

  /**
   * @details Permitted X3D node types: "Shape", "LOD", "Transform"
   */
  static const std::vector<std::string> &acceptableShapeNodeTypes();

  /**
   * Access: inputOutput.
   * @details Contained Shape for this CADPart.
   */
  void setShape(const SFNode &value);

  void setShape(SFNode &&value);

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
  SFNode _shape;
};

} // namespace x3d::nodes
