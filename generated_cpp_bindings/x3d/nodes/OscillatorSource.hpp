#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSoundSourceNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class OscillatorSource
 * @brief OscillatorSource node represents an audio source generating a periodic
 * waveform, providing a constant tone.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#OscillatorSource
 */
class OscillatorSource : public virtual X3DSoundSourceNode {
public:
  OscillatorSource() noexcept;

  ~OscillatorSource();

  static SFFloat getDefaultDetune();

  static SFFloat getDefaultFrequency();

  static SFNode getDefaultPeriodicWave();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Sound"; }

  static int componentLevel() { return 2; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details The detune field, measured in cents, modulates the speed at which
   * the the audio stream is rendered.
   */
  const SFFloat &getDetune() const { return _detune; }

  /**
   * Access: inputOutput.
   * @details The detune field, measured in cents, modulates the speed at which
   * the the audio stream is rendered.
   */
  void setDetune(const SFFloat &value) { _detune = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details The frequency of oscillation in hertz.
   */
  const SFFloat &getFrequency() const { return _frequency; }

  /**
   * Access: inputOutput.
   * @details The frequency of oscillation in hertz.
   */
  void setFrequency(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setFrequency() for range validation.
   */

  void setFrequencyUnchecked(const SFFloat &value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details The periodicWave field is an optional PeriodicWave node providing
   * a regular or arbitrary periodic waveform.
   */
  const SFNode &getPeriodicWave() const { return _periodicWave; }

  /**
   * @details Permitted X3D node types: "PeriodicWave"
   */
  static const std::vector<std::string> &acceptablePeriodicWaveNodeTypes();

  /**
   * Access: inputOutput.
   * @details The periodicWave field is an optional PeriodicWave node providing
   * a regular or arbitrary periodic waveform.
   */
  void setPeriodicWave(const SFNode &value);

  void setPeriodicWave(SFNode &&value);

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
  static void checkRangesFrequency(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

private:
  static void validateFrequency(const SFFloat &value);

  SFFloat _detune;

  SFFloat _frequency;

  SFNode _periodicWave;
};

} // namespace x3d::nodes
