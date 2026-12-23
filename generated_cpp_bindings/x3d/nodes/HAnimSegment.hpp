#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DGroupingNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::SFNode;
using x3d::core::SFString;
using x3d::core::SFVec3f;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class HAnimSegment
 * @brief HAnimSegment node contains Shape geometry for each body segment,
 * providing a visual representation of the skeleton segment.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/hanim.html#HAnimSegment
 */
class HAnimSegment : public virtual X3DGroupingNode {
public:
  HAnimSegment();

  ~HAnimSegment();

  static SFVec3f getDefaultCenterOfMass();

  static SFNode getDefaultCoord();

  static SFFloat getDefaultMass();

  static MFFloat getDefaultMomentsOfInertia();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "HAnim"; }

  static int componentLevel() { return 1; }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details Location within segment of center of mass.
   */
  const SFVec3f &getCenterOfMass() const { return _centerOfMass; }

  /**
   * Access: inputOutput.
   * @details Location within segment of center of mass.
   */
  void setCenterOfMass(const SFVec3f &value) { _centerOfMass = value; }

  void setCenterOfMass(SFVec3f &&value) { _centerOfMass = std::move(value); }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details the coord field is used for HAnimSegment objects that have
   * deformable meshes and shall contain coordinates referenced from the
   * IndexedFaceSet for the parent HAnimSegment object.
   */
  const SFNode &getCoord() const { return _coord; }

  /**
   * @details Permitted X3D node types: "Coordinate", "CoordinateDouble"
   */
  static const std::vector<std::string> &acceptableCoordNodeTypes();

  /**
   * Access: inputOutput.
   * @details the coord field is used for HAnimSegment objects that have
   * deformable meshes and shall contain coordinates referenced from the
   * IndexedFaceSet for the parent HAnimSegment object.
   */
  void setCoord(const SFNode &value);

  void setCoord(SFNode &&value);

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
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details the displacers field stores HAnimDisplacer objects for a
   * particular HAnimSegment object.
   */
  const MFNode &getDisplacers() const { return _displacers; }

  /**
   * @details Permitted X3D node types: "HAnimDisplacer"
   */
  static const std::vector<std::string> &acceptableDisplacersNodeTypes();

  /**
   * Access: inputOutput.
   * @details the displacers field stores HAnimDisplacer objects for a
   * particular HAnimSegment object.
   */
  void setDisplacers(const MFNode &value);

  void setDisplacers(MFNode &&value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Total mass of the segment, 0 if not available, defined in mass
   * base units (default is kilograms).
   */
  const SFFloat &getMass() const { return _mass; }

  /**
   * Access: inputOutput.
   * @details Total mass of the segment, 0 if not available, defined in mass
   * base units (default is kilograms).
   */
  void setMass(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setMass() for range validation.
   */

  void setMassUnchecked(const SFFloat &value);

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details 3x3 moments of inertia matrix.
   */
  const MFFloat &getMomentsOfInertia() const { return _momentsOfInertia.get(); }

  /**
   * Access: inputOutput.
   * @details 3x3 moments of inertia matrix.
   */
  void setMomentsOfInertia(const MFFloat &value);

  void setMomentsOfInertia(MFFloat &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setMomentsOfInertia() for range validation.
   */

  void setMomentsOfInertiaUnchecked(const MFFloat &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareMomentsOfInertia(const HAnimSegment &source) {
    _momentsOfInertia = source._momentsOfInertia;
  }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Unique name attribute must be defined so that HAnimSegment node
   * can be identified at run time for animation purposes.
   */
  const SFString &getName() const { return _name; }

  /**
   * Access: inputOutput.
   * @details Unique name attribute must be defined so that HAnimSegment node
   * can be identified at run time for animation purposes.
   */
  void setName(const SFString &value);

  void setName(SFString &&value);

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

protected:
  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesMass(const SFFloat &value, const std::string &nodeType,
                              const std::string &defName,
                              std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesMomentsOfInertia(const MFFloat &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out);

private:
  static void validateMass(const SFFloat &value);

  static void validateMomentsOfInertia(const MFFloat &value);

  SFVec3f _centerOfMass;

  SFNode _coord;

  SFString _description;

  MFNode _displacers;

  SFFloat _mass;

  SharedField<MFFloat> _momentsOfInertia;

  SFString _name;
};

} // namespace x3d::nodes
