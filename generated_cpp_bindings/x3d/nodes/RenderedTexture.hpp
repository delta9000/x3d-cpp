#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DTexture2DNode.hpp"
#include "x3d/nodes/X3DUrlOutputObject.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFInt32;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFInt32;
using x3d::core::SFString;
using x3d::core::SFTime;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class RenderedTexture
 * @brief RenderedTexture is a texture node that renders the view from a local
 * viewpoint or separate scene into an offscreen buffer, producing an image or
 * depth map that can be rendered from model geometry in real time.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/texturing.html#RenderedTexture
 */
class RenderedTexture : public virtual X3DTexture2DNode,
                        public virtual X3DUrlOutputObject {
public:
  RenderedTexture();

  ~RenderedTexture();

  static SFInt32 getDefaultColorDepth();

  static SFBool getDefaultDepthMap();

  static MFInt32 getDefaultDimensions();

  static SFBool getDefaultEnabled();

  static SFInt32 getDefaultHeight();

  static SFInt32 getDefaultMaxNumberFrames();

  static SFBool getDefaultReplaceImage();

  static SFBool getDefaultSingleFrame();

  static SFString getDefaultUpdate();

  static SFTime getDefaultUpdateInterval();

  static SFInt32 getDefaultWidth();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "texture"; }

  static std::string componentName() { return "Texturing"; }

  static int componentLevel() { return 4; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details The children field can include a single specific viewpoint from
   * which to render to texture. If no X3DViewpointNode is defined, then the
   * currently bound viewpoint in the scene is used.
   */
  const MFNode &getChildren() const { return _children; }

  /**
   * @details Permitted X3D node types: "X3DBackgroundNode", "X3DFogObject",
   * "X3DViewpointNode", "X3DChildNode"
   */
  static const std::vector<std::string> &acceptableChildrenNodeTypes();

  /**
   * Access: inputOutput.
   * @details The children field can include a single specific viewpoint from
   * which to render to texture. If no X3DViewpointNode is defined, then the
   * currently bound viewpoint in the scene is used.
   */
  void setChildren(const MFNode &value);

  void setChildren(MFNode &&value);

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details number of color components for the rendered texture.
   */
  const SFInt32 &getColorDepth() const { return _colorDepth; }

  /**
   * Access: inputOutput.
   * @details number of color components for the rendered texture.
   */
  void setColorDepth(const SFInt32 &value) { _colorDepth = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details indicates that a generated texture contains a depth buffer for the
   * image, instead of a color buffer.
   */
  const SFBool &getDepthMap() const { return _depthMap; }

  /**
   * Access: inputOutput.
   * @details indicates that a generated texture contains a depth buffer for the
   * image, instead of a color buffer.
   */
  void setDepthMap(const SFBool &value) { _depthMap = value; }

  /**
   * MFInt32; access: inputOutput. Borrows the stored value.
   * @details The dimensions field sets values for width, height, and number of
   * color components.
   */
  const MFInt32 &getDimensions() const { return _dimensions.get(); }

  /**
   * Access: inputOutput.
   * @details The dimensions field sets values for width, height, and number of
   * color components.
   */
  void setDimensions(const MFInt32 &value);

  void setDimensions(MFInt32 &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareDimensions(const RenderedTexture &source) {
    _dimensions = source._dimensions;
  }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details The enabled field enables and disables node operation.
   */
  const SFBool &getEnabled() const { return _enabled; }

  /**
   * Access: inputOutput.
   * @details The enabled field enables and disables node operation.
   */
  void setEnabled(const SFBool &value) { _enabled = value; }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details image height in pixels.
   */
  const SFInt32 &getHeight() const { return _height; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setHeightUnchecked(const SFInt32 &value) { _height = value; }

  /**
   * SFBool; access: outputOnly. Borrows the stored value.
   * @details provides a TRUE event when the data output process becomes active,
   * and a FALSE event when the data output process is stopped.
   */
  const SFBool &getIsActive() const { return _isActive; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details provides a TRUE event when the data output process becomes active,
   * and a FALSE event when the data output process is stopped.
   */
  void emitIsActive(const SFBool &value) { _isActive = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details indicates the maximum number of independent frame files (or movie
   * frames) that can be saved for a single series of image captures.
   */
  const SFInt32 &getMaxNumberFrames() const { return _maxNumberFrames; }

  /**
   * Access: inputOutput.
   * @details indicates the maximum number of independent frame files (or movie
   * frames) that can be saved for a single series of image captures.
   */
  void setMaxNumberFrames(const SFInt32 &value) { _maxNumberFrames = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Whether only a single updated image file or multiple image files
   * can be saved.
   */
  const SFBool &getReplaceImage() const { return _replaceImage; }

  /**
   * Access: inputOutput.
   * @details Whether only a single updated image file or multiple image files
   * can be saved.
   */
  void setReplaceImage(const SFBool &value) { _replaceImage = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details if TRUE only a single image is captured, otherwise continuous
   * updates are captured.
   */
  const SFBool &getSingleFrame() const { return _singleFrame; }

  /**
   * Access: inputOutput.
   * @details if TRUE only a single image is captured, otherwise continuous
   * updates are captured.
   */
  void setSingleFrame(const SFBool &value) { _singleFrame = value; }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details The update field controls regeneration of the texture, where NONE
   * means no updates after initialization, NEXT_FRAME_ONLY means a single
   * update, and ALWAYS means continuous updates.
   */
  const SFString &getUpdate() const { return _update; }

  /**
   * Access: inputOutput.
   * @details The update field controls regeneration of the texture, where NONE
   * means no updates after initialization, NEXT_FRAME_ONLY means a single
   * update, and ALWAYS means continuous updates.
   */
  void setUpdate(const SFString &value);

  void setUpdate(SFString &&value);

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details indicates time intervals between render captures when the update
   * field is "ALWAYS".
   */
  const SFTime &getUpdateInterval() const { return _updateInterval; }

  /**
   * Access: inputOutput.
   * @details indicates time intervals between render captures when the update
   * field is "ALWAYS".
   */
  void setUpdateInterval(const SFTime &value) { _updateInterval = value; }

  void setUpdateInterval(SFTime &&value) { _updateInterval = std::move(value); }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details image height in pixels.
   */
  const SFInt32 &getWidth() const { return _width; }

  /**
   * Access: inputOutput.
   * @details image height in pixels.
   */
  void setWidth(const SFInt32 &value) { _width = value; }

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
  MFNode _children;

  SFInt32 _colorDepth;

  SFBool _depthMap;

  SharedField<MFInt32> _dimensions;

  SFBool _enabled;

  SFInt32 _height;

  SFBool _isActive;

  SFInt32 _maxNumberFrames;

  SFBool _replaceImage;

  SFBool _singleFrame;

  SFString _update;

  SFTime _updateInterval;

  SFInt32 _width;
};

} // namespace x3d::nodes
