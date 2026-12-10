#pragma once

#include "x3d/core/X3DReflection.hpp"
#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include <algorithm>
#include <any>
#include <functional>
#include <stdexcept>

#include "x3d/nodes/X3DNode.hpp"

#include "x3d/nodes/X3DChildNode.hpp"

#include "x3d/nodes/X3DTimeDependentNode.hpp"

#include "x3d/nodes/X3DSoundNode.hpp"

#include "x3d/nodes/X3DSoundSourceNode.hpp"

#include "x3d/nodes/X3DUrlObject.hpp"

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFTime;
using x3d::core::X3DVersion;

/**
 * @class AudioClip
 * @brief AudioClip provides audio data used by parent Sound nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#AudioClip
 */
class AudioClip : public virtual X3DSoundSourceNode,
                  public virtual X3DUrlObject {
public:
  AudioClip() = default;

  ~AudioClip() = default;

  static SFBool getDefaultLoop() { return false; }

  static SFFloat getDefaultPitch() { return 1.0f; }

  static std::string getContainerFieldType() {
    return "containerFieldChoicesAudioClip";
  }

  static std::string getDefaultContainerField() { return "source"; }

  static std::string componentName() { return "Sound"; }

  static int componentLevel() { return 1; }

  /**
   * SFTime; access: outputOnly. Borrows the stored value.
   * @details or -1.
   */
  const SFTime &getDuration_changed() const { return _duration_changed; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details or -1.
   */
  void emitDuration_changed(const SFTime &value) { _duration_changed = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Repeat indefinitely when loop=true, repeat only once when
   * loop=false.
   */
  const SFBool &getLoop() const { return _loop; }

  /**
   * Access: inputOutput.
   * @details Repeat indefinitely when loop=true, repeat only once when
   * loop=false.
   */
  void setLoop(const SFBool &value) { _loop = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Multiplier for the rate at which sampled sound is played.
   */
  const SFFloat &getPitch() const { return _pitch; }

  /**
   * Access: inputOutput.
   * @details Multiplier for the rate at which sampled sound is played.
   */
  void setPitch(const SFFloat &value) {

    validatePitch(value);

    _pitch = value;
  }

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setPitch() for range validation.
   */
  void setPitchUnchecked(const SFFloat &value) { _pitch = value; }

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
  static void checkRangesPitch(const SFFloat &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

private:
  static void validatePitch(const SFFloat &value) {

    if (value <= 0.0f)
      throw std::out_of_range("pitch not above exclusive minimum of 0");
  }

  SFTime _duration_changed{-1.0};

  SFBool _loop{false};

  SFFloat _pitch{1.0f};
};

} // namespace x3d::nodes
