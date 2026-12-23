#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DGeometricPropertyNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFInt32;
using x3d::core::MFVec3f;
using x3d::core::NodeVisitor;
using x3d::core::SFFloat;
using x3d::core::SFString;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class HAnimDisplacer
 * @brief HAnimDisplacer nodes alter the shape of coordinate-based geometry
 * within HAnim nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/hanim.html#HAnimDisplacer
 */
class HAnimDisplacer : public virtual X3DGeometricPropertyNode {
public:
  HAnimDisplacer() noexcept;

  ~HAnimDisplacer();

  static SFFloat getDefaultWeight();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "displacers"; }

  static std::string componentName() { return "HAnim"; }

  static int componentLevel() { return 1; }

  /**
   * MFInt32; access: inputOutput. Borrows the stored value.
   * @details Defines index values into the parent HAnimJoint or ancestor
   * HAnimHumanoid coordinate array for the mesh of vertices affected by this
   * HAnimDisplacer.
   */
  const MFInt32 &getCoordIndex() const { return _coordIndex.get(); }

  /**
   * Access: inputOutput.
   * @details Defines index values into the parent HAnimJoint or ancestor
   * HAnimHumanoid coordinate array for the mesh of vertices affected by this
   * HAnimDisplacer.
   */
  void setCoordIndex(const MFInt32 &value);

  void setCoordIndex(MFInt32 &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareCoordIndex(const HAnimDisplacer &source) {
    _coordIndex = source._coordIndex;
  }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Author-provided prose that describes intended purpose of this
   * node.
   */
  const SFString &getDescription() const { return _description; }

  /**
   * Access: inputOutput.
   * @details Author-provided prose that describes intended purpose of this
   * node.
   */
  void setDescription(const SFString &value);

  void setDescription(SFString &&value);

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details displacements are a set of SFVec3f values added to neutral/resting
   * position of each of the corresponding HAnimSegment vertices (or
   * HAnimJoint/HAnimHumanoid vertices) referenced by coordIndex field.
   */
  const MFVec3f &getDisplacements() const { return _displacements.get(); }

  /**
   * Access: inputOutput.
   * @details displacements are a set of SFVec3f values added to neutral/resting
   * position of each of the corresponding HAnimSegment vertices (or
   * HAnimJoint/HAnimHumanoid vertices) referenced by coordIndex field.
   */
  void setDisplacements(const MFVec3f &value);

  void setDisplacements(MFVec3f &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareDisplacements(const HAnimDisplacer &source) {
    _displacements = source._displacements;
  }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Unique name attribute must be defined so that HAnimDisplacer node
   * can be identified at run time for animation purposes.
   */
  const SFString &getName() const { return _name; }

  /**
   * Access: inputOutput.
   * @details Unique name attribute must be defined so that HAnimDisplacer node
   * can be identified at run time for animation purposes.
   */
  void setName(const SFString &value);

  void setName(SFString &&value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details The weigh factor has typical range [0,1] and defines the scale
   * factor applied to displacement values before adding them to neutral vertex
   * positions.
   */
  const SFFloat &getWeight() const { return _weight; }

  /**
   * Access: inputOutput.
   * @details The weigh factor has typical range [0,1] and defines the scale
   * factor applied to displacement values before adding them to neutral vertex
   * positions.
   */
  void setWeight(const SFFloat &value) { _weight = value; }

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
  SharedField<MFInt32> _coordIndex;

  SFString _description;

  SharedField<MFVec3f> _displacements;

  SFString _name;

  SFFloat _weight;
};

} // namespace x3d::nodes
