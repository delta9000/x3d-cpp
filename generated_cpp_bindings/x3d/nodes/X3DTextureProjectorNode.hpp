#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DLightNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFNode;
using x3d::core::SFString;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class X3DTextureProjectorNode
 * @brief Base type for all node types that specify texture projector nodes,
 * which provide a form of lighting.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/textureProjector.html#X3DTextureProjectorNode
 */
class X3DTextureProjectorNode : public virtual X3DLightNode {
public:
  X3DTextureProjectorNode() noexcept;

  virtual ~X3DTextureProjectorNode();

  static SFVec3f getDefaultDirection();

  static SFFloat getDefaultFarDistance();

  static SFBool getDefaultGlobal();

  static SFVec3f getDefaultLocation();

  static SFFloat getDefaultNearDistance();

  static SFNode getDefaultTexture();

  static SFVec3f getDefaultUpVector();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "TextureProjection"; }

  static int componentLevel() { return 4; }

  /**
   * SFFloat; access: outputOnly. Borrows the stored value.
   * @details
   */
  const SFFloat &getAspectRatio() const { return _aspectRatio; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details
   */
  void emitAspectRatio(const SFFloat &value) { _aspectRatio = value; }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFString &getDescription() const { return _description; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setDescription(const SFString &value);

  void setDescription(SFString &&value);

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFVec3f &getDirection() const { return _direction; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setDirection(const SFVec3f &value) { _direction = value; }

  void setDirection(SFVec3f &&value) { _direction = std::move(value); }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFFloat &getFarDistance() const { return _farDistance; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setFarDistance(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setFarDistance() for range validation.
   */

  void setFarDistanceUnchecked(const SFFloat &value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getGlobal() const { return _global; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setGlobal(const SFBool &value) { _global = value; }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFVec3f &getLocation() const { return _location; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setLocation(const SFVec3f &value) { _location = value; }

  void setLocation(SFVec3f &&value) { _location = std::move(value); }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFFloat &getNearDistance() const { return _nearDistance; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setNearDistance(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setNearDistance() for range validation.
   */

  void setNearDistanceUnchecked(const SFFloat &value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getTexture() const { return _texture; }

  /**
   * @details Permitted X3D node types: "X3DTexture2DNode"
   */
  static const std::vector<std::string> &acceptableTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setTexture(const SFNode &value);

  void setTexture(SFNode &&value);

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFVec3f &getUpVector() const { return _upVector; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setUpVector(const SFVec3f &value) { _upVector = value; }

  void setUpVector(SFVec3f &&value) { _upVector = std::move(value); }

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
  static void checkRangesFarDistance(const SFFloat &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesNearDistance(const SFFloat &value,
                                      const std::string &nodeType,
                                      const std::string &defName,
                                      std::vector<RangeDiagnostic> &out);

private:
  static void validateFarDistance(const SFFloat &value);

  static void validateNearDistance(const SFFloat &value);

  SFFloat _aspectRatio;

  SFString _description;

  SFVec3f _direction;

  SFFloat _farDistance;

  SFBool _global;

  SFVec3f _location;

  SFFloat _nearDistance;

  SFNode _texture;

  SFVec3f _upVector;
};

} // namespace x3d::nodes
