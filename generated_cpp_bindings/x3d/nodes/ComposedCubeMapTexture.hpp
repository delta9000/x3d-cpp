#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DEnvironmentTextureNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class ComposedCubeMapTexture
 * @brief ComposedCubeMapTexture is a texture node that defines a cubic
 * environment map source as an explicit set of images drawn from individual 2D
 * texture nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/environmentalTexturing.html#ComposedCubeMapTexture
 */
class ComposedCubeMapTexture : public virtual X3DEnvironmentTextureNode {
public:
  ComposedCubeMapTexture() noexcept;

  ~ComposedCubeMapTexture();

  static SFNode getDefaultBackTexture();

  static SFNode getDefaultBottomTexture();

  static SFNode getDefaultFrontTexture();

  static SFNode getDefaultLeftTexture();

  static SFNode getDefaultRightTexture();

  static SFNode getDefaultTextureProperties();

  static SFNode getDefaultTopTexture();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "texture"; }

  static std::string componentName() { return "CubeMapTexturing"; }

  static int componentLevel() { return 1; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Parent ComposedCubeMapTexture element can contain up to six image
   * nodes (ImageTexture PixelTexture MovieTexture, other texture nodes).
   */
  const SFNode &getBackTexture() const { return _backTexture; }

  /**
   * @details Permitted X3D node types: "X3DTexture2DNode"
   */
  static const std::vector<std::string> &acceptableBackTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details Parent ComposedCubeMapTexture element can contain up to six image
   * nodes (ImageTexture PixelTexture MovieTexture, other texture nodes).
   */
  void setBackTexture(const SFNode &value);

  void setBackTexture(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Parent ComposedCubeMapTexture element can contain up to six image
   * nodes (ImageTexture PixelTexture, other texture nodes).
   */
  const SFNode &getBottomTexture() const { return _bottomTexture; }

  /**
   * @details Permitted X3D node types: "X3DTexture2DNode"
   */
  static const std::vector<std::string> &acceptableBottomTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details Parent ComposedCubeMapTexture element can contain up to six image
   * nodes (ImageTexture PixelTexture, other texture nodes).
   */
  void setBottomTexture(const SFNode &value);

  void setBottomTexture(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Parent ComposedCubeMapTexture element can contain up to six image
   * nodes (ImageTexture PixelTexture MovieTexture, other texture nodes).
   */
  const SFNode &getFrontTexture() const { return _frontTexture; }

  /**
   * @details Permitted X3D node types: "X3DTexture2DNode"
   */
  static const std::vector<std::string> &acceptableFrontTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details Parent ComposedCubeMapTexture element can contain up to six image
   * nodes (ImageTexture PixelTexture MovieTexture, other texture nodes).
   */
  void setFrontTexture(const SFNode &value);

  void setFrontTexture(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Parent ComposedCubeMapTexture element can contain up to six image
   * nodes (ImageTexture PixelTexture MovieTexture, other texture nodese).
   */
  const SFNode &getLeftTexture() const { return _leftTexture; }

  /**
   * @details Permitted X3D node types: "X3DTexture2DNode"
   */
  static const std::vector<std::string> &acceptableLeftTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details Parent ComposedCubeMapTexture element can contain up to six image
   * nodes (ImageTexture PixelTexture MovieTexture, other texture nodese).
   */
  void setLeftTexture(const SFNode &value);

  void setLeftTexture(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Parent ComposedCubeMapTexture element can contain up to six image
   * nodes (ImageTexture PixelTexture MovieTexture, other texture nodes).
   */
  const SFNode &getRightTexture() const { return _rightTexture; }

  /**
   * @details Permitted X3D node types: "X3DTexture2DNode"
   */
  static const std::vector<std::string> &acceptableRightTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details Parent ComposedCubeMapTexture element can contain up to six image
   * nodes (ImageTexture PixelTexture MovieTexture, other texture nodes).
   */
  void setRightTexture(const SFNode &value);

  void setRightTexture(SFNode &&value);

  /**
   * SFNode; access: initializeOnly. Borrows the stored value.
   * @details Optional single contained TextureProperties node that can specify
   * additional visual attributes applied to corresponding texture images.
   */
  const SFNode &getTextureProperties() const { return _textureProperties; }

  /**
   * @details Permitted X3D node types: "TextureProperties"
   */
  static const std::vector<std::string> &acceptableTexturePropertiesNodeTypes();

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setTexturePropertiesUnchecked(const SFNode &value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Parent ComposedCubeMapTexture element can contain up to six image
   * nodes (ImageTexture PixelTexture MovieTexture, other texture nodes).
   */
  const SFNode &getTopTexture() const { return _topTexture; }

  /**
   * @details Permitted X3D node types: "X3DTexture2DNode"
   */
  static const std::vector<std::string> &acceptableTopTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details Parent ComposedCubeMapTexture element can contain up to six image
   * nodes (ImageTexture PixelTexture MovieTexture, other texture nodes).
   */
  void setTopTexture(const SFNode &value);

  void setTopTexture(SFNode &&value);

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
  SFNode _backTexture;

  SFNode _bottomTexture;

  SFNode _frontTexture;

  SFNode _leftTexture;

  SFNode _rightTexture;

  SFNode _textureProperties;

  SFNode _topTexture;
};

} // namespace x3d::nodes
