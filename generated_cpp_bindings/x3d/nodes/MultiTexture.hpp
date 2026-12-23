#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DTextureNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFColor;
using x3d::core::SFFloat;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class MultiTexture
 * @brief MultiTexture applies several individual textures to a single geometry
 * node, enabling a variety of visual effects that include light mapping and
 * environment mapping.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/texturing.html#MultiTexture
 */
class MultiTexture : public virtual X3DTextureNode {
public:
  MultiTexture() noexcept;

  ~MultiTexture();

  static SFFloat getDefaultAlpha();

  static SFColor getDefaultColor();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "texture"; }

  static std::string componentName() { return "Texturing"; }

  static int componentLevel() { return 3; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details The alpha field defines the alpha (1-transparency) base value for
   * mode operations.
   */
  const SFFloat &getAlpha() const { return _alpha; }

  /**
   * Access: inputOutput.
   * @details The alpha field defines the alpha (1-transparency) base value for
   * mode operations.
   */
  void setAlpha(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setAlpha() for range validation.
   */

  void setAlphaUnchecked(const SFFloat &value);

  /**
   * SFColor; access: inputOutput. Borrows the stored value.
   * @details The color field defines the RGB base values for mode operations.
   */
  const SFColor &getColor() const { return _color; }

  /**
   * Access: inputOutput.
   * @details The color field defines the RGB base values for mode operations.
   */
  void setColor(const SFColor &value);

  void setColor(SFColor &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setColor() for range validation.
   */

  void setColorUnchecked(const SFColor &value);

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details function operators COMPLEMENT or ALPHA_REPLICATE can be applied
   * after the mode blending operation.
   */
  const MFString &getFunction() const { return _function.get(); }

  /**
   * Access: inputOutput.
   * @details function operators COMPLEMENT or ALPHA_REPLICATE can be applied
   * after the mode blending operation.
   */
  void setFunction(const MFString &value);

  void setFunction(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareFunction(const MultiTexture &source) {
    _function = source._function;
  }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details mode field indicates the type of blending operation, both for
   * color and for alpha channel.
   */
  const MFString &getMode() const { return _mode.get(); }

  /**
   * Access: inputOutput.
   * @details mode field indicates the type of blending operation, both for
   * color and for alpha channel.
   */
  void setMode(const MFString &value);

  void setMode(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareMode(const MultiTexture &source) { _mode = source._mode; }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details source field determines whether each image source is treated as
   * DIFFUSE, SPECULAR or a multiplicative FACTOR.
   */
  const MFString &getSource() const { return _source.get(); }

  /**
   * Access: inputOutput.
   * @details source field determines whether each image source is treated as
   * DIFFUSE, SPECULAR or a multiplicative FACTOR.
   */
  void setSource(const MFString &value);

  void setSource(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareSource(const MultiTexture &source) { _source = source._source; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details Contained texture nodes (ImageTexture, MovieTexture, PixelTexture)
   * that map image(s) to surface geometry, defining each of the different
   * texture channels.
   */
  const MFNode &getTexture() const { return _texture; }

  /**
   * @details Permitted X3D node types: "X3DSingleTextureNode"
   */
  static const std::vector<std::string> &acceptableTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details Contained texture nodes (ImageTexture, MovieTexture, PixelTexture)
   * that map image(s) to surface geometry, defining each of the different
   * texture channels.
   */
  void setTexture(const MFNode &value);

  void setTexture(MFNode &&value);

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
  static void checkRangesAlpha(const SFFloat &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesColor(const SFColor &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

private:
  static void validateAlpha(const SFFloat &value);

  static void validateColor(const SFColor &value);

  SFFloat _alpha;

  SFColor _color;

  SharedField<MFString> _function;

  SharedField<MFString> _mode;

  SharedField<MFString> _source;

  MFNode _texture;
};

} // namespace x3d::nodes
