#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DTexture3DNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFInt32;
using x3d::core::NodeVisitor;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class PixelTexture3D
 * @brief PixelTexture3D defines a 3D image-based texture map as an explicit
 * array of pixel values (image field).
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/texture3D.html#PixelTexture3D
 */
class PixelTexture3D : public virtual X3DTexture3DNode {
public:
  PixelTexture3D();

  ~PixelTexture3D();

  static MFInt32 getDefaultImage();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "texture"; }

  static std::string componentName() { return "Texturing3D"; }

  static int componentLevel() { return 1; }

  /**
   * MFInt32; access: inputOutput. Borrows the stored value.
   * @details image describes raw data for this 3D texture: number of components
   * to the image [0,4], width, height and depth of the texture, followed by
   * (width x height x depth) pixel values.
   */
  const MFInt32 &getImage() const { return _image.get(); }

  /**
   * Access: inputOutput.
   * @details image describes raw data for this 3D texture: number of components
   * to the image [0,4], width, height and depth of the texture, followed by
   * (width x height x depth) pixel values.
   */
  void setImage(const MFInt32 &value);

  void setImage(MFInt32 &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareImage(const PixelTexture3D &source) { _image = source._image; }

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
  SharedField<MFInt32> _image;
};

} // namespace x3d::nodes
