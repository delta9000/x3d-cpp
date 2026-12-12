#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSoundProcessingNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::SFInt32;
using x3d::core::X3DVersion;

/**
 * @class Analyser
 * @brief Analyser provides real-time frequency and time-domain analysis
 * information, without any signal-processing change to the audio stream which
 * is passed unprocessed from input to output.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#Analyser
 */
class Analyser : public virtual X3DSoundProcessingNode {
public:
  Analyser() noexcept;

  ~Analyser();

  static SFInt32 getDefaultFftSize();

  static SFInt32 getDefaultFrequencyBinCount();

  static SFFloat getDefaultMaxDecibels();

  static SFFloat getDefaultMinDecibels();

  static SFFloat getDefaultSmoothingTimeConstant();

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
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details fftSize represents size of Fast Fourier Transform (FFT) used to
   * determine frequency domain.
   */
  const SFInt32 &getFftSize() const { return _fftSize; }

  /**
   * Access: inputOutput.
   * @details fftSize represents size of Fast Fourier Transform (FFT) used to
   * determine frequency domain.
   */
  void setFftSize(const SFInt32 &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setFftSize() for range validation.
   */

  void setFftSizeUnchecked(const SFInt32 &value);

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details frequencyBinCount is half of fftSize and generally equates to
   * number of data values available for the visualization.
   */
  const SFInt32 &getFrequencyBinCount() const { return _frequencyBinCount; }

  /**
   * Access: inputOutput.
   * @details frequencyBinCount is half of fftSize and generally equates to
   * number of data values available for the visualization.
   */
  void setFrequencyBinCount(const SFInt32 &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setFrequencyBinCount() for range validation.
   */

  void setFrequencyBinCountUnchecked(const SFInt32 &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details maxDecibels represents maximum power value in scaling range for
   * FFT analysis data.
   */
  const SFFloat &getMaxDecibels() const { return _maxDecibels; }

  /**
   * Access: inputOutput.
   * @details maxDecibels represents maximum power value in scaling range for
   * FFT analysis data.
   */
  void setMaxDecibels(const SFFloat &value) { _maxDecibels = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details minDecibels represents minimum power value in scaling range for
   * FFT analysis data.
   */
  const SFFloat &getMinDecibels() const { return _minDecibels; }

  /**
   * Access: inputOutput.
   * @details minDecibels represents minimum power value in scaling range for
   * FFT analysis data.
   */
  void setMinDecibels(const SFFloat &value) { _minDecibels = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details smoothingTimeConstant represents averaging constant during last
   * analysis frame.
   */
  const SFFloat &getSmoothingTimeConstant() const {
    return _smoothingTimeConstant;
  }

  /**
   * Access: inputOutput.
   * @details smoothingTimeConstant represents averaging constant during last
   * analysis frame.
   */
  void setSmoothingTimeConstant(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSmoothingTimeConstant() for range validation.
   */

  void setSmoothingTimeConstantUnchecked(const SFFloat &value);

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
  static void checkRangesFftSize(const SFInt32 &value,
                                 const std::string &nodeType,
                                 const std::string &defName,
                                 std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesFrequencyBinCount(const SFInt32 &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSmoothingTimeConstant(
      const SFFloat &value, const std::string &nodeType,
      const std::string &defName, std::vector<RangeDiagnostic> &out);

private:
  static void validateFftSize(const SFInt32 &value);

  static void validateFrequencyBinCount(const SFInt32 &value);

  static void validateSmoothingTimeConstant(const SFFloat &value);

  MFNode _children;

  SFInt32 _fftSize;

  SFInt32 _frequencyBinCount;

  SFFloat _maxDecibels;

  SFFloat _minDecibels;

  SFFloat _smoothingTimeConstant;
};

} // namespace x3d::nodes
