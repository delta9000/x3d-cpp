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
using x3d::core::SFTime;
using x3d::core::X3DVersion;

/**
 * @class Delay
 * @brief Delay causes a time delay between the arrival of input data and
 * subsequent propagation to the output.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#Delay
 */
class Delay : public virtual X3DSoundProcessingNode {
public:
  Delay() noexcept;

  ~Delay();

  static SFTime getDefaultDelayTime();

  static SFTime getDefaultMaxDelayTime();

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
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details delayTime is duration of delay applied (in seconds).
   */
  const SFTime &getDelayTime() const { return _delayTime; }

  /**
   * Access: inputOutput.
   * @details delayTime is duration of delay applied (in seconds).
   */
  void setDelayTime(const SFTime &value);

  void setDelayTime(SFTime &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setDelayTime() for range validation.
   */

  void setDelayTimeUnchecked(const SFTime &value);

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details maxDelayTime is duration of maximum amount of delay (in seconds)
   * that can be applied.
   */
  const SFTime &getMaxDelayTime() const { return _maxDelayTime; }

  /**
   * Access: inputOutput.
   * @details maxDelayTime is duration of maximum amount of delay (in seconds)
   * that can be applied.
   */
  void setMaxDelayTime(const SFTime &value);

  void setMaxDelayTime(SFTime &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setMaxDelayTime() for range validation.
   */

  void setMaxDelayTimeUnchecked(const SFTime &value);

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
  static void checkRangesDelayTime(const SFTime &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesMaxDelayTime(const SFTime &value,
                                      const std::string &nodeType,
                                      const std::string &defName,
                                      std::vector<RangeDiagnostic> &out);

private:
  static void validateDelayTime(const SFTime &value);

  static void validateMaxDelayTime(const SFTime &value);

  MFNode _children;

  SFTime _delayTime;

  SFTime _maxDelayTime;
};

} // namespace x3d::nodes
