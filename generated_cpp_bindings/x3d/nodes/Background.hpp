#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DBackgroundNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class Background
 * @brief Background simulates ground and sky, using vertical arrays of
 * wraparound color values.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/environmentalEffects.html#Background
 */
class Background : public virtual X3DBackgroundNode {
public:
  Background();

  ~Background();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "EnvironmentalEffects"; }

  static int componentLevel() { return 1; }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details Image background panorama between ground/sky backdrop and scene's
   * geometry.
   */
  const MFString &getBackUrl() const { return _backUrl.get(); }

  /**
   * Access: inputOutput.
   * @details Image background panorama between ground/sky backdrop and scene's
   * geometry.
   */
  void setBackUrl(const MFString &value);

  void setBackUrl(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareBackUrl(const Background &source) { _backUrl = source._backUrl; }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details Image background panorama between ground/sky backdrop and scene's
   * geometry.
   */
  const MFString &getBottomUrl() const { return _bottomUrl.get(); }

  /**
   * Access: inputOutput.
   * @details Image background panorama between ground/sky backdrop and scene's
   * geometry.
   */
  void setBottomUrl(const MFString &value);

  void setBottomUrl(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareBottomUrl(const Background &source) {
    _bottomUrl = source._bottomUrl;
  }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details Image background panorama between ground/sky backdrop and scene's
   * geometry.
   */
  const MFString &getFrontUrl() const { return _frontUrl.get(); }

  /**
   * Access: inputOutput.
   * @details Image background panorama between ground/sky backdrop and scene's
   * geometry.
   */
  void setFrontUrl(const MFString &value);

  void setFrontUrl(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareFrontUrl(const Background &source) { _frontUrl = source._frontUrl; }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details Image background panorama between ground/sky backdrop and scene's
   * geometry.
   */
  const MFString &getLeftUrl() const { return _leftUrl.get(); }

  /**
   * Access: inputOutput.
   * @details Image background panorama between ground/sky backdrop and scene's
   * geometry.
   */
  void setLeftUrl(const MFString &value);

  void setLeftUrl(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareLeftUrl(const Background &source) { _leftUrl = source._leftUrl; }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details Image background panorama between ground/sky backdrop and scene's
   * geometry.
   */
  const MFString &getRightUrl() const { return _rightUrl.get(); }

  /**
   * Access: inputOutput.
   * @details Image background panorama between ground/sky backdrop and scene's
   * geometry.
   */
  void setRightUrl(const MFString &value);

  void setRightUrl(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareRightUrl(const Background &source) { _rightUrl = source._rightUrl; }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details Image background panorama between ground/sky backdrop and scene's
   * geometry.
   */
  const MFString &getTopUrl() const { return _topUrl.get(); }

  /**
   * Access: inputOutput.
   * @details Image background panorama between ground/sky backdrop and scene's
   * geometry.
   */
  void setTopUrl(const MFString &value);

  void setTopUrl(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareTopUrl(const Background &source) { _topUrl = source._topUrl; }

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
  SharedField<MFString> _backUrl;

  SharedField<MFString> _bottomUrl;

  SharedField<MFString> _frontUrl;

  SharedField<MFString> _leftUrl;

  SharedField<MFString> _rightUrl;

  SharedField<MFString> _topUrl;
};

} // namespace x3d::nodes
