#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSoundDestinationNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class StreamAudioDestination
 * @brief StreamAudioDestination node represents the final audio destination via
 * a media stream.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#StreamAudioDestination
 */
class StreamAudioDestination : public virtual X3DSoundDestinationNode {
public:
  StreamAudioDestination() noexcept;

  ~StreamAudioDestination();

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
   * MFString; access: inputOutput. Borrows the stored value.
   * @details Stream identification TBD Hint: W3C Media Capture and Streams
   * https://www.
   */
  const MFString &getStreamIdentifier() const {
    return _streamIdentifier.get();
  }

  /**
   * Access: inputOutput.
   * @details Stream identification TBD Hint: W3C Media Capture and Streams
   * https://www.
   */
  void setStreamIdentifier(const MFString &value);

  void setStreamIdentifier(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareStreamIdentifier(const StreamAudioDestination &source) {
    _streamIdentifier = source._streamIdentifier;
  }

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
  MFNode _children;

  SharedField<MFString> _streamIdentifier;
};

} // namespace x3d::nodes
