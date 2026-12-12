#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::SFBool;
using x3d::core::SFVec3f;

/**
 * @class X3DBoundedObject
 * @brief X3DBoundedObject indicates that bounding box values can be provided
 * (or computed) to encompass this node and any children.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/grouping.html#X3DBoundedObject
 */
class X3DBoundedObject {
public:
  X3DBoundedObject() noexcept;

  virtual ~X3DBoundedObject();

  static SFVec3f getDefaultBboxCenter();

  static SFBool getDefaultBboxDisplay();

  static SFVec3f getDefaultBboxSize();

  static SFBool getDefaultVisible();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Grouping"; }

  static int componentLevel() { return 1; }

  /**
   * SFVec3f; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFVec3f &getBboxCenter() const { return _bboxCenter; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setBboxCenterUnchecked(const SFVec3f &value) { _bboxCenter = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getBboxDisplay() const { return _bboxDisplay; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setBboxDisplay(const SFBool &value) { _bboxDisplay = value; }

  /**
   * SFVec3f; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFVec3f &getBboxSize() const { return _bboxSize; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setBboxSizeUnchecked(const SFVec3f &value) { _bboxSize = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getVisible() const { return _visible; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setVisible(const SFBool &value) { _visible = value; }

private:
  SFVec3f _bboxCenter;

  SFBool _bboxDisplay;

  SFVec3f _bboxSize;

  SFBool _visible;
};

} // namespace x3d::nodes
