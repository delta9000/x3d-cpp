#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DLayoutNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::LayoutAlignChoices;
using x3d::core::LayoutScaleModeChoices;
using x3d::core::LayoutUnitsChoices;
using x3d::core::MFFloat;
using x3d::core::NodeVisitor;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class Layout
 * @brief Layout node is used as layout field of LayoutLayer and LayoutGroup
 * nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/layout.html#Layout
 */
class Layout : public virtual X3DLayoutNode {
public:
  Layout();

  ~Layout();

  static std::vector<LayoutAlignChoices> getDefaultAlign();

  static MFFloat getDefaultOffset();

  static std::vector<LayoutUnitsChoices> getDefaultOffsetUnits();

  static std::vector<LayoutScaleModeChoices> getDefaultScaleMode();

  static MFFloat getDefaultSize();

  static std::vector<LayoutUnitsChoices> getDefaultSizeUnits();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "layout"; }

  static std::string componentName() { return "Layout"; }

  static int componentLevel() { return 1; }

  /**
   * std::vector<LayoutAlignChoices>; access: inputOutput. Borrows the stored
   * value.
   * @details The align field values align the sized rectangle to an edge or
   * center of the parent rectangle.
   */
  const std::vector<LayoutAlignChoices> &getAlign() const { return _align; }

  /**
   * Access: inputOutput.
   * @details The align field values align the sized rectangle to an edge or
   * center of the parent rectangle.
   */
  void setAlign(const std::vector<LayoutAlignChoices> &value);

  void setAlign(std::vector<LayoutAlignChoices> &&value);

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details The values of the offset field are used to translate the location
   * of this rectangle after the initial alignment.
   */
  const MFFloat &getOffset() const { return _offset.get(); }

  /**
   * Access: inputOutput.
   * @details The values of the offset field are used to translate the location
   * of this rectangle after the initial alignment.
   */
  void setOffset(const MFFloat &value);

  void setOffset(MFFloat &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareOffset(const Layout &source) { _offset = source._offset; }

  /**
   * std::vector<LayoutUnitsChoices>; access: inputOutput. Borrows the stored
   * value.
   * @details The offsetUnits field values are used to interprete the offset
   * values.
   */
  const std::vector<LayoutUnitsChoices> &getOffsetUnits() const {
    return _offsetUnits;
  }

  /**
   * Access: inputOutput.
   * @details The offsetUnits field values are used to interprete the offset
   * values.
   */
  void setOffsetUnits(const std::vector<LayoutUnitsChoices> &value);

  void setOffsetUnits(std::vector<LayoutUnitsChoices> &&value);

  /**
   * std::vector<LayoutScaleModeChoices>; access: inputOutput. Borrows the
   * stored value.
   * @details The scaleMode field specifies how the scale of the parent is
   * modified.
   */
  const std::vector<LayoutScaleModeChoices> &getScaleMode() const {
    return _scaleMode;
  }

  /**
   * Access: inputOutput.
   * @details The scaleMode field specifies how the scale of the parent is
   * modified.
   */
  void setScaleMode(const std::vector<LayoutScaleModeChoices> &value);

  void setScaleMode(std::vector<LayoutScaleModeChoices> &&value);

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details The two values in the size field define the width and height of
   * the layout rectangle.
   */
  const MFFloat &getSize() const { return _size.get(); }

  /**
   * Access: inputOutput.
   * @details The two values in the size field define the width and height of
   * the layout rectangle.
   */
  void setSize(const MFFloat &value);

  void setSize(MFFloat &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareSize(const Layout &source) { _size = source._size; }

  /**
   * std::vector<LayoutUnitsChoices>; access: inputOutput. Borrows the stored
   * value.
   * @details The sizeUnits field values are used to interprete the offset
   * values.
   */
  const std::vector<LayoutUnitsChoices> &getSizeUnits() const {
    return _sizeUnits;
  }

  /**
   * Access: inputOutput.
   * @details The sizeUnits field values are used to interprete the offset
   * values.
   */
  void setSizeUnits(const std::vector<LayoutUnitsChoices> &value);

  void setSizeUnits(std::vector<LayoutUnitsChoices> &&value);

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
  std::vector<LayoutAlignChoices> _align;

  SharedField<MFFloat> _offset;

  std::vector<LayoutUnitsChoices> _offsetUnits;

  std::vector<LayoutScaleModeChoices> _scaleMode;

  SharedField<MFFloat> _size;

  std::vector<LayoutUnitsChoices> _sizeUnits;
};

} // namespace x3d::nodes
