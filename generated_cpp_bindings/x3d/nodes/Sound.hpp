#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSoundNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFNode;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class Sound
 * @brief The Sound node controls the 3D spatialization of sound playback by a
 * child AudioClip or MovieTexture node.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#Sound
 */
class Sound : public virtual X3DSoundNode {
public:
  Sound() noexcept;

  ~Sound();

  static SFVec3f getDefaultDirection();

  static SFFloat getDefaultIntensity();

  static SFVec3f getDefaultLocation();

  static SFFloat getDefaultMaxBack();

  static SFFloat getDefaultMaxFront();

  static SFFloat getDefaultMinBack();

  static SFFloat getDefaultMinFront();

  static SFFloat getDefaultPriority();

  static SFNode getDefaultSource();

  static SFBool getDefaultSpatialize();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Sound"; }

  static int componentLevel() { return 1; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details The children field specifies additional audio-graph sound sources
   * for this node.
   */
  const MFNode &getChildren() const { return _children; }

  /**
   * @details Permitted X3D node types: "X3DSoundChannelNode",
   * "X3DSoundProcessingNode", "X3DSoundSourceNode"
   */
  static const std::vector<std::string> &acceptableChildrenNodeTypes();

  /**
   * Access: inputOutput.
   * @details The children field specifies additional audio-graph sound sources
   * for this node.
   */
  void setChildren(const MFNode &value);

  void setChildren(MFNode &&value);

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details direction of sound axis, relative to local coordinate system.
   */
  const SFVec3f &getDirection() const { return _direction; }

  /**
   * Access: inputOutput.
   * @details direction of sound axis, relative to local coordinate system.
   */
  void setDirection(const SFVec3f &value) { _direction = value; }

  void setDirection(SFVec3f &&value) { _direction = std::move(value); }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Factor [0,1] adjusting loudness (decibels) of emitted sound.
   */
  const SFFloat &getIntensity() const { return _intensity; }

  /**
   * Access: inputOutput.
   * @details Factor [0,1] adjusting loudness (decibels) of emitted sound.
   */
  void setIntensity(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setIntensity() for range validation.
   */

  void setIntensityUnchecked(const SFFloat &value);

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details Position of sound ellipsoid center, relative to local coordinate
   * system.
   */
  const SFVec3f &getLocation() const { return _location; }

  /**
   * Access: inputOutput.
   * @details Position of sound ellipsoid center, relative to local coordinate
   * system.
   */
  void setLocation(const SFVec3f &value) { _location = value; }

  void setLocation(SFVec3f &&value) { _location = std::move(value); }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Outer (zero loudness)ellipsoid distance along back direction.
   */
  const SFFloat &getMaxBack() const { return _maxBack; }

  /**
   * Access: inputOutput.
   * @details Outer (zero loudness)ellipsoid distance along back direction.
   */
  void setMaxBack(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setMaxBack() for range validation.
   */

  void setMaxBackUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Outer (zero loudness)ellipsoid distance along front direction.
   */
  const SFFloat &getMaxFront() const { return _maxFront; }

  /**
   * Access: inputOutput.
   * @details Outer (zero loudness)ellipsoid distance along front direction.
   */
  void setMaxFront(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setMaxFront() for range validation.
   */

  void setMaxFrontUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Inner (full loudness) ellipsoid distance along back direction.
   */
  const SFFloat &getMinBack() const { return _minBack; }

  /**
   * Access: inputOutput.
   * @details Inner (full loudness) ellipsoid distance along back direction.
   */
  void setMinBack(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setMinBack() for range validation.
   */

  void setMinBackUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Inner (full loudness) ellipsoid distance along front direction.
   */
  const SFFloat &getMinFront() const { return _minFront; }

  /**
   * Access: inputOutput.
   * @details Inner (full loudness) ellipsoid distance along front direction.
   */
  void setMinFront(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setMinFront() for range validation.
   */

  void setMinFrontUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Player hint [0,1] if needed to choose which sounds to play.
   */
  const SFFloat &getPriority() const { return _priority; }

  /**
   * Access: inputOutput.
   * @details Player hint [0,1] if needed to choose which sounds to play.
   */
  void setPriority(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setPriority() for range validation.
   */

  void setPriorityUnchecked(const SFFloat &value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details sound source for the Sound node, either an AudioClip node or a
   * MovieTexture node.
   */
  const SFNode &getSource() const { return _source; }

  /**
   * @details Permitted X3D node types: "X3DSoundSourceNode"
   */
  static const std::vector<std::string> &acceptableSourceNodeTypes();

  /**
   * Access: inputOutput.
   * @details sound source for the Sound node, either an AudioClip node or a
   * MovieTexture node.
   */
  void setSource(const SFNode &value);

  void setSource(SFNode &&value);

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details Whether to spatialize sound playback relative to viewer.
   */
  const SFBool &getSpatialize() const { return _spatialize; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setSpatializeUnchecked(const SFBool &value) { _spatialize = value; }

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
  static void checkRangesIntensity(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesMaxBack(const SFFloat &value,
                                 const std::string &nodeType,
                                 const std::string &defName,
                                 std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesMaxFront(const SFFloat &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesMinBack(const SFFloat &value,
                                 const std::string &nodeType,
                                 const std::string &defName,
                                 std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesMinFront(const SFFloat &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesPriority(const SFFloat &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

private:
  static void validateIntensity(const SFFloat &value);

  static void validateMaxBack(const SFFloat &value);

  static void validateMaxFront(const SFFloat &value);

  static void validateMinBack(const SFFloat &value);

  static void validateMinFront(const SFFloat &value);

  static void validatePriority(const SFFloat &value);

  MFNode _children;

  SFVec3f _direction;

  SFFloat _intensity;

  SFVec3f _location;

  SFFloat _maxBack;

  SFFloat _maxFront;

  SFFloat _minBack;

  SFFloat _minFront;

  SFFloat _priority;

  SFNode _source;

  SFBool _spatialize;
};

} // namespace x3d::nodes
