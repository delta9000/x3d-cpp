#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSoundSourceNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::ChannelCountModeChoices;
using x3d::core::ChannelInterpretationChoices;
using x3d::core::FieldTable;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::SFInt32;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class StreamAudioSource
 * @brief StreamAudioSource operates as an audio source whose media is received
 * from a MediaStream obtained using the WebRTC or Media Capture and Streams
 * APIs.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#StreamAudioSource
 */
class StreamAudioSource : public virtual X3DSoundSourceNode {
public:
  StreamAudioSource() noexcept;

  ~StreamAudioSource();

  static ChannelCountModeChoices getDefaultChannelCountMode();

  static ChannelInterpretationChoices getDefaultChannelInterpretation();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Sound"; }

  static int componentLevel() { return 2; }

  /**
   * SFInt32; access: outputOnly. Borrows the stored value.
   * @details The number of channels supplied by the current audio stream.
   */
  const SFInt32 &getChannelCount() const { return _channelCount; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details The number of channels supplied by the current audio stream.
   */
  void emitChannelCount(const SFInt32 &value) { _channelCount = value; }

  /**
   * ChannelCountModeChoices; access: inputOutput. Borrows the stored value.
   * @details channelCountMode determines how individual channels are counted
   * when up-mixing and down-mixing connections to any inputs.
   */
  const ChannelCountModeChoices &getChannelCountMode() const {
    return _channelCountMode;
  }

  /**
   * Access: inputOutput.
   * @details channelCountMode determines how individual channels are counted
   * when up-mixing and down-mixing connections to any inputs.
   */
  void setChannelCountMode(const ChannelCountModeChoices &value) {
    _channelCountMode = value;
  }

  /**
   * ChannelInterpretationChoices; access: inputOutput. Borrows the stored
   * value.
   * @details channelInterpretation determines how individual channels are
   * treated when up-mixing and down-mixing connections to any inputs.
   */
  const ChannelInterpretationChoices &getChannelInterpretation() const {
    return _channelInterpretation;
  }

  /**
   * Access: inputOutput.
   * @details channelInterpretation determines how individual channels are
   * treated when up-mixing and down-mixing connections to any inputs.
   */
  void setChannelInterpretation(const ChannelInterpretationChoices &value) {
    _channelInterpretation = value;
  }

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
  void shareStreamIdentifier(const StreamAudioSource &source) {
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
  SFInt32 _channelCount;

  ChannelCountModeChoices _channelCountMode{ChannelCountModeChoices::MAX};

  ChannelInterpretationChoices _channelInterpretation{
      ChannelInterpretationChoices::SPEAKERS};

  SharedField<MFString> _streamIdentifier;
};

} // namespace x3d::nodes
