#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DBoundedObject.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class X3DVolumeDataNode
 * @brief The X3DVolumeDataNode abstract node type is the base type for all node
 * types that describe volumetric data to be rendered.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/volume.html#X3DVolumeDataNode
 */
class X3DVolumeDataNode : public virtual X3DChildNode,
                          public virtual X3DBoundedObject {
public:
  X3DVolumeDataNode() noexcept;

  virtual ~X3DVolumeDataNode();

  static SFVec3f getDefaultBboxCenter();

  static SFBool getDefaultBboxDisplay();

  static SFVec3f getDefaultBboxSize();

  static SFVec3f getDefaultDimensions();

  static SFBool getDefaultVisible();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "VolumeRendering"; }

  static int componentLevel() { return 1; }

  /**
   * SFVec3f; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFVec3f &getBboxCenter() const {
    return X3DBoundedObject::getBboxCenter();
  }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setBboxCenterUnchecked(const SFVec3f &value) {
    X3DBoundedObject::setBboxCenterUnchecked(value);
  }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getBboxDisplay() const {
    return X3DBoundedObject::getBboxDisplay();
  }

  /**
   * Access: inputOutput.
   * @details
   */
  void setBboxDisplay(const SFBool &value) {
    X3DBoundedObject::setBboxDisplay(value);
  }

  /**
   * SFVec3f; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFVec3f &getBboxSize() const { return X3DBoundedObject::getBboxSize(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setBboxSizeUnchecked(const SFVec3f &value) {
    X3DBoundedObject::setBboxSizeUnchecked(value);
  }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFVec3f &getDimensions() const { return _dimensions; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setDimensions(const SFVec3f &value);

  void setDimensions(SFVec3f &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setDimensions() for range validation.
   */

  void setDimensionsUnchecked(const SFVec3f &value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getVisible() const { return X3DBoundedObject::getVisible(); }

  /**
   * Access: inputOutput.
   * @details
   */
  void setVisible(const SFBool &value) { X3DBoundedObject::setVisible(value); }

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
  static void checkRangesDimensions(const SFVec3f &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

private:
  static void validateDimensions(const SFVec3f &value);

  SFVec3f _dimensions;
};

} // namespace x3d::nodes
