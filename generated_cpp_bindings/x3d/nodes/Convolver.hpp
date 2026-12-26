#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSoundProcessingNode.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class Convolver
 * @brief Convolver performs a linear convolution on a given AudioBuffer, often
 * used to achieve a reverberation effect.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/sound.html#Convolver
 */
class Convolver : public virtual X3DSoundProcessingNode {
public:
  Convolver() noexcept;

  ~Convolver();

  /// §16.4.9 applies normalization when the impulse response is written.
  std::uint64_t bufferRevision() const noexcept { return _bufferRevision; }
  /// The normalize value the current buffer is processed with. Until
  /// commitBuffer(), that is the current value, whichever field was set first.
  bool bufferNormalization() const noexcept {
    return _bufferCommitted ? _bufferNormalization : _normalize;
  }
  /// An audio graph starts to use the buffer: from here on, a normalize
  /// change waits for the next buffer write.
  void commitBuffer() noexcept;

  static SFBool getDefaultNormalize();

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
  void shareBuffer(const Convolver &source);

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
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details normalize controls whether or not the impulse response from the
   * buffer is scaled by an equal-power normalization when the buffer field is
   * set.
   */
  const SFBool &getNormalize() const { return _normalize; }

  /**
   * Access: inputOutput.
   * @details normalize controls whether or not the impulse response from the
   * buffer is scaled by an equal-power normalization when the buffer field is
   * set.
   */
  void setNormalize(const SFBool &value) { _normalize = value; }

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

private:
  void recordBufferWrite() noexcept;
  std::uint64_t _bufferRevision{0};
  bool _bufferNormalization{false};
  bool _bufferCommitted{false};

  static void validateBuffer(const MFFloat &value);

  SharedField<MFFloat> _buffer;

  MFNode _children;

  SFBool _normalize;
};

} // namespace x3d::nodes
