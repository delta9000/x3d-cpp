#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DTexture2DNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFImage;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class PixelTexture
 * @brief PixelTexture creates a 2D-image texture map using a numeric array of
 * pixel values.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/texturing.html#PixelTexture
 */
class PixelTexture : public virtual X3DTexture2DNode {
public:
  PixelTexture() noexcept;

  ~PixelTexture();

  static SFImage getDefaultImage();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "texture"; }

  static std::string componentName() { return "Texturing"; }

  static int componentLevel() { return 1; }

  /**
   * SFImage; access: inputOutput. Borrows the stored value.
   * @details Defines image: width, height, number_of_components per each pixel
   * value, and list of pixel_values.
   */
  const SFImage &getImage() const { return _image.get(); }

  /**
   * Access: inputOutput.
   * @details Defines image: width, height, number_of_components per each pixel
   * value, and list of pixel_values.
   */
  void setImage(const SFImage &value);

  void setImage(SFImage &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareImage(const PixelTexture &source) { _image = source._image; }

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
  SharedField<SFImage> _image;
};

} // namespace x3d::nodes
