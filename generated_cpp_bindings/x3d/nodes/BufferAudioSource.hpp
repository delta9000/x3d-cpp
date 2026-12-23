#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSoundSourceNode.hpp"
#include "x3d/nodes/X3DUrlObject.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::ChannelCountModeChoices;
using x3d::core::ChannelInterpretationChoices;
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFInt32;
using x3d::core::SFTime;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class BufferAudioSource
 * @brief BufferAudioSource node represents a memory-resident audio asset that
 * can contain one or more channels.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#BufferAudioSource
 */
class BufferAudioSource : public virtual X3DSoundSourceNode,
                          public virtual X3DUrlObject {
public:
  BufferAudioSource() noexcept;

  ~BufferAudioSource();

  static SFTime getDefaultBufferDuration();

  static ChannelCountModeChoices getDefaultChannelCountMode();

  static ChannelInterpretationChoices getDefaultChannelInterpretation();

  static SFFloat getDefaultDetune();

  static SFBool getDefaultLoop();

  static SFFloat getDefaultLoopEnd();

  static SFFloat getDefaultLoopStart();

  static SFInt32 getDefaultNumberOfChannels();

  static SFFloat getDefaultPlaybackRate();

  static SFFloat getDefaultSampleRate();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Sound"; }

  static int componentLevel() { return 2; }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details buffer is a memory-resident audio asset that can contain one or
   * more channels.
   */
  const MFFloat &getBuffer() const { return _buffer.get(); }

  /**
   * Access: inputOutput.
   * @details buffer is a memory-resident audio asset that can contain one or
   * more channels.
   */
  void setBuffer(const MFFloat &value);

  void setBuffer(MFFloat &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setBuffer() for range validation.
   */

  void setBufferUnchecked(const MFFloat &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareBuffer(const BufferAudioSource &source) {
    _buffer = source._buffer;
  }

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details bufferDuration is duration in seconds to use from buffer field.
   */
  const SFTime &getBufferDuration() const { return _bufferDuration; }

  /**
   * Access: inputOutput.
   * @details bufferDuration is duration in seconds to use from buffer field.
   */
  void setBufferDuration(const SFTime &value);

  void setBufferDuration(SFTime &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setBufferDuration() for range validation.
   */

  void setBufferDurationUnchecked(const SFTime &value);

  /**
   * SFInt32; access: outputOnly. Borrows the stored value.
   * @details
   */
  const SFInt32 &getBufferlength() const { return _bufferlength; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details
   */
  void emitBufferlength(const SFInt32 &value) { _bufferlength = value; }

  /**
   * SFInt32; access: outputOnly. Borrows the stored value.
   * @details The bufferLength field is the length of the PCM audio data in
   * sample frames.
   */
  const SFInt32 &getBufferLength() const { return _bufferLength; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details The bufferLength field is the length of the PCM audio data in
   * sample frames.
   */
  void emitBufferLength(const SFInt32 &value) { _bufferLength = value; }

  /**
   * SFInt32; access: outputOnly. Borrows the stored value.
   * @details channelCount reports number of channels provided by input nodes.
   */
  const SFInt32 &getChannelCount() const { return _channelCount; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details channelCount reports number of channels provided by input nodes.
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
   * SFInt32; access: outputOnly. Borrows the stored value.
   * @details
   */
  const SFInt32 &getLength() const { return _length; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details
   */
  void emitLength(const SFInt32 &value) { _length = value; }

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
   * @details loopEnd field is optional playhead position where looping ends if
   * loop=true.
   */
  const SFFloat &getLoopEnd() const { return _loopEnd; }

  /**
   * Access: inputOutput.
   * @details loopEnd field is optional playhead position where looping ends if
   * loop=true.
   */
  void setLoopEnd(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setLoopEnd() for range validation.
   */

  void setLoopEndUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details loopStart field is optional playhead position where looping begins
   * if loop=true.
   */
  const SFFloat &getLoopStart() const { return _loopStart; }

  /**
   * Access: inputOutput.
   * @details loopStart field is optional playhead position where looping begins
   * if loop=true.
   */
  void setLoopStart(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setLoopStart() for range validation.
   */

  void setLoopStartUnchecked(const SFFloat &value);

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details numberOfChannels is number of audio channels found in this buffer
   * source.
   */
  const SFInt32 &getNumberOfChannels() const { return _numberOfChannels; }

  /**
   * Access: inputOutput.
   * @details numberOfChannels is number of audio channels found in this buffer
   * source.
   */
  void setNumberOfChannels(const SFInt32 &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setNumberOfChannels() for range validation.
   */

  void setNumberOfChannelsUnchecked(const SFInt32 &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details playbackRate field is speed at which to render the audio stream,
   * and forms a compound field together with detune field Hint: negative values
   * play in reverse.
   */
  const SFFloat &getPlaybackRate() const { return _playbackRate; }

  /**
   * Access: inputOutput.
   * @details playbackRate field is speed at which to render the audio stream,
   * and forms a compound field together with detune field Hint: negative values
   * play in reverse.
   */
  void setPlaybackRate(const SFFloat &value) { _playbackRate = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details sampleRate field is sample-frames per second.
   */
  const SFFloat &getSampleRate() const { return _sampleRate; }

  /**
   * Access: inputOutput.
   * @details sampleRate field is sample-frames per second.
   */
  void setSampleRate(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSampleRate() for range validation.
   */

  void setSampleRateUnchecked(const SFFloat &value);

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
  static void checkRangesBuffer(const MFFloat &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesBufferDuration(const SFTime &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesLoopEnd(const SFFloat &value,
                                 const std::string &nodeType,
                                 const std::string &defName,
                                 std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesLoopStart(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesNumberOfChannels(const SFInt32 &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSampleRate(const SFFloat &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

private:
  static void validateBuffer(const MFFloat &value);

  static void validateBufferDuration(const SFTime &value);

  static void validateLoopEnd(const SFFloat &value);

  static void validateLoopStart(const SFFloat &value);

  static void validateNumberOfChannels(const SFInt32 &value);

  static void validateSampleRate(const SFFloat &value);

  SharedField<MFFloat> _buffer;

  SFTime _bufferDuration;

  SFInt32 _bufferlength;

  SFInt32 _bufferLength;

  SFInt32 _channelCount;

  ChannelCountModeChoices _channelCountMode{ChannelCountModeChoices::MAX};

  ChannelInterpretationChoices _channelInterpretation{
      ChannelInterpretationChoices::SPEAKERS};

  SFFloat _detune;

  SFInt32 _length;

  SFBool _loop;

  SFFloat _loopEnd;

  SFFloat _loopStart;

  SFInt32 _numberOfChannels;

  SFFloat _playbackRate;

  SFFloat _sampleRate;
};

} // namespace x3d::nodes
