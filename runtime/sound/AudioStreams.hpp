// Host hooks for live audio: StreamAudioSource and MicrophoneSource inputs
// (§16.4.20, §16.4.14) and StreamAudioDestination outputs (§16.4.19).
// The runtime names the stream; the host owns devices, capture and transport.
#ifndef X3D_RUNTIME_AUDIO_STREAMS_HPP
#define X3D_RUNTIME_AUDIO_STREAMS_HPP

#include "AudioBackend.hpp"

#include "x3d/core/X3Dtypes.hpp"

#include <functional>
#include <string>
#include <vector>

namespace x3d::runtime {

/** @brief The live input a StreamAudioSource or MicrophoneSource asks for. */
struct AudioStreamRequest {
  enum class Kind { Stream, Microphone };
  Kind kind = Kind::Stream;
  /** @brief The requesting node. */
  const x3d::nodes::X3DNode *node = nullptr;
  /** @brief StreamAudioSource.streamIdentifier, in preference order. */
  x3d::core::MFString streamIdentifier;
  /** @brief MicrophoneSource.mediaDeviceID; empty selects the default device. */
  std::string mediaDeviceID;

  bool operator==(const AudioStreamRequest &) const = default;
};

/**
 * @brief Opens a live input for a request.
 * @details SoundSystem calls it when it builds the source and again when the
 *          request's identifier or device changes. Return a null callback
 *          when the stream or device is unavailable; the source is silent.
 */
using AudioInputOpener = std::function<AudioInputCallback(const AudioStreamRequest &)>;

/** @brief One block rendered from a StreamAudioDestination. */
struct AudioStreamOutput {
  /** @brief The rendering StreamAudioDestination. */
  const x3d::nodes::X3DNode *node = nullptr;
  /** @brief StreamAudioDestination.streamIdentifier. */
  const x3d::core::MFString *streamIdentifier = nullptr;
  /** @brief StreamAudioDestination.mediaDeviceID. */
  const std::string *mediaDeviceID = nullptr;
  int frames = 0;
  int channels = 2;
  float sampleRate = 0.0f;
  /** @brief frames x channels samples, interleaved when stereo. */
  const std::vector<float> *samples = nullptr;
};

/** @brief Receives each StreamAudioDestination block. */
using AudioOutputSink = std::function<void(const AudioStreamOutput &)>;

} // namespace x3d::runtime

#endif // X3D_RUNTIME_AUDIO_STREAMS_HPP