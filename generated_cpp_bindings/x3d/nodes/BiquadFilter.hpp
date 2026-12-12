#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSoundProcessingNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::BiquadTypeFilterChoices;
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::X3DVersion;

/**
 * @class BiquadFilter
 * @brief BiquadFilter node is an AudioNode processor implementing common
 * low-order filters.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#BiquadFilter
 */
class BiquadFilter : public virtual X3DSoundProcessingNode {
public:
  BiquadFilter() noexcept;

  ~BiquadFilter();

  static SFFloat getDefaultDetune();

  static SFFloat getDefaultFrequency();

  static SFFloat getDefaultQualityFactor();

  static BiquadTypeFilterChoices getDefaultType();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Sound"; }

  static int componentLevel() { return 2; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details The children field specifies audio-graph sound sources providing
   * input signals for this node.
   */
  const MFNode &getChildren() const { return _children; }

  /**
   * @details Permitted X3D node types: "Analyser", "AudioClip",
   * "AudioDestination", "BiquadFilter", "BufferAudioSource", "ChannelMerger",
   * "ChannelSelector", "ChannelSplitter", "Convolver", "Delay",
   * "DynamicsCompressor", "Gain", "ListenerPointSource", "MicrophoneSource",
   * "MovieTexture", "OscillatorSource", "Sound", "SpatialSound",
   * "StreamAudioDestination", "StreamAudioSource", "WaveShaper"
   */
  static const std::vector<std::string> &acceptableChildrenNodeTypes();

  /**
   * Access: inputOutput.
   * @details The children field specifies audio-graph sound sources providing
   * input signals for this node.
   */
  void setChildren(const MFNode &value);

  void setChildren(MFNode &&value);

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
   * @details frequency at which the BiquadFilterNode operates, in Hz.
   */
  const SFFloat &getFrequency() const { return _frequency; }

  /**
   * Access: inputOutput.
   * @details frequency at which the BiquadFilterNode operates, in Hz.
   */
  void setFrequency(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setFrequency() for range validation.
   */

  void setFrequencyUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details qualityFactor is Quality Factor (Q) of the respective filter
   * algorithm.
   */
  const SFFloat &getQualityFactor() const { return _qualityFactor; }

  /**
   * Access: inputOutput.
   * @details qualityFactor is Quality Factor (Q) of the respective filter
   * algorithm.
   */
  void setQualityFactor(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setQualityFactor() for range validation.
   */

  void setQualityFactorUnchecked(const SFFloat &value);

  /**
   * BiquadTypeFilterChoices; access: inputOutput. Borrows the stored value.
   * @details type selects which BiquadFilter algorithm is used.
   */
  const BiquadTypeFilterChoices &getType() const { return _type; }

  /**
   * Access: inputOutput.
   * @details type selects which BiquadFilter algorithm is used.
   */
  void setType(const BiquadTypeFilterChoices &value) { _type = value; }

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

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesQualityFactor(const SFFloat &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out);

private:
  static void validateFrequency(const SFFloat &value);

  static void validateQualityFactor(const SFFloat &value);

  MFNode _children;

  SFFloat _detune;

  SFFloat _frequency;

  SFFloat _qualityFactor;

  BiquadTypeFilterChoices _type{BiquadTypeFilterChoices::LOWPASS};
};

} // namespace x3d::nodes
