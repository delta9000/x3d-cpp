// MP3 AudioDecoder backed by the system libmpg123 (ADR-0050).
#ifndef X3D_RUNTIME_IO_MPG123_AUDIO_DECODER_HPP
#define X3D_RUNTIME_IO_MPG123_AUDIO_DECODER_HPP

#include "AudioDecoder.hpp"

#include <cstddef>

namespace x3d::runtime::io::mpg123 {

/// Decoded samples (frames times channels) one file may expand to: 1 GiB of
/// PCM, about 50 minutes of 44.1 kHz stereo.
inline constexpr std::size_t kMaxDecodedSamples = std::size_t{1} << 28;

/// Decode MPEG audio (MP3, also layers I and II) to planar float PCM at the
/// file's own rate, without the encoder padding a LAME header declares.
/// Malformed input, a rate or channel count that changes midway, and more than
/// `maxSamples` samples return an unsuccessful result.
AudioDecoder makeMpg123AudioDecoder(std::size_t maxSamples = kMaxDecodedSamples);

} // namespace x3d::runtime::io::mpg123

#endif // X3D_RUNTIME_IO_MPG123_AUDIO_DECODER_HPP
