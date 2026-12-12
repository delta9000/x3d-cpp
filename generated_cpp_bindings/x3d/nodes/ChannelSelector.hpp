#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSoundChannelNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFInt32;
using x3d::core::X3DVersion;

/**
 * @class ChannelSelector
 * @brief ChannelSelector selects a single channel output from all input
 * channels.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#ChannelSelector
 */
class ChannelSelector : public virtual X3DSoundChannelNode {
public:
  ChannelSelector() noexcept;

  ~ChannelSelector();

  static SFInt32 getDefaultChannelSelection();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Sound"; }

  static int componentLevel() { return 2; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details channelSelection is single channel of interest from those provided
   * by input nodes.
   */
  const SFInt32 &getChannelSelection() const { return _channelSelection; }

  /**
   * Access: inputOutput.
   * @details channelSelection is single channel of interest from those provided
   * by input nodes.
   */
  void setChannelSelection(const SFInt32 &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setChannelSelection() for range validation.
   */

  void setChannelSelectionUnchecked(const SFInt32 &value);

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
  static void checkRangesChannelSelection(const SFInt32 &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out);

private:
  static void validateChannelSelection(const SFInt32 &value);

  SFInt32 _channelSelection;

  MFNode _children;
};

} // namespace x3d::nodes
