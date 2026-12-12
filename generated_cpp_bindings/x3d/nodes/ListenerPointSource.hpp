#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSoundSourceNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFRotation;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class ListenerPointSource
 * @brief ListenerPointSource node represents position and orientation of a
 * person listening to virtual sound in the audio scene, and provides single or
 * multiple sound channels as output.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#ListenerPointSource
 */
class ListenerPointSource : public virtual X3DSoundSourceNode {
public:
  ListenerPointSource() noexcept;

  ~ListenerPointSource();

  static SFBool getDefaultDopplerEnabled();

  static SFFloat getDefaultInterauralDistance();

  static SFRotation getDefaultOrientation();

  static SFVec3f getDefaultPosition();

  static SFBool getDefaultTrackCurrentView();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Sound"; }

  static int componentLevel() { return 2; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details dopplerEnabled enables/disables whether real-time Doppler effects
   * (due to relation motion between sources and listeners) are computed by
   * browser between virtual sound sources and active listening locations, then
   * applied to received frequency at active listening locations.
   */
  const SFBool &getDopplerEnabled() const { return _dopplerEnabled; }

  /**
   * Access: inputOutput.
   * @details dopplerEnabled enables/disables whether real-time Doppler effects
   * (due to relation motion between sources and listeners) are computed by
   * browser between virtual sound sources and active listening locations, then
   * applied to received frequency at active listening locations.
   */
  void setDopplerEnabled(const SFBool &value) { _dopplerEnabled = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details The interauralDistance field is.
   */
  const SFFloat &getInterauralDistance() const { return _interauralDistance; }

  /**
   * Access: inputOutput.
   * @details The interauralDistance field is.
   */
  void setInterauralDistance(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setInterauralDistance() for range validation.
   */

  void setInterauralDistanceUnchecked(const SFFloat &value);

  /**
   * SFRotation; access: inputOutput. Borrows the stored value.
   * @details Rotation (axis, angle in radians) of listening point direction
   * relative to default -Z axis direction in local coordinate system.
   */
  const SFRotation &getOrientation() const { return _orientation; }

  /**
   * Access: inputOutput.
   * @details Rotation (axis, angle in radians) of listening point direction
   * relative to default -Z axis direction in local coordinate system.
   */
  void setOrientation(const SFRotation &value) { _orientation = value; }

  void setOrientation(SFRotation &&value) { _orientation = std::move(value); }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details position (x, y, z in meters) relative to local coordinate system.
   */
  const SFVec3f &getPosition() const { return _position; }

  /**
   * Access: inputOutput.
   * @details position (x, y, z in meters) relative to local coordinate system.
   */
  void setPosition(const SFVec3f &value) { _position = value; }

  void setPosition(SFVec3f &&value) { _position = std::move(value); }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details If trackCurrentView field is true then position and orientation
   * match avatar's (user's) current view.
   */
  const SFBool &getTrackCurrentView() const { return _trackCurrentView; }

  /**
   * Access: inputOutput.
   * @details If trackCurrentView field is true then position and orientation
   * match avatar's (user's) current view.
   */
  void setTrackCurrentView(const SFBool &value) { _trackCurrentView = value; }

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
  static void checkRangesInterauralDistance(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out);

private:
  static void validateInterauralDistance(const SFFloat &value);

  SFBool _dopplerEnabled;

  SFFloat _interauralDistance;

  SFRotation _orientation;

  SFVec3f _position;

  SFBool _trackCurrentView;
};

} // namespace x3d::nodes
