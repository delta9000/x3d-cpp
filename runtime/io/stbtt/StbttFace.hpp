// Internal to x3d_stbtt: stb_truetype over untrusted font bytes. The vendored
// header is patched (vendor/stb_truetype-bounds.patch) so that every read goes
// through STBTT_bytes_at, which answers from the FontBytes scope on this thread.
#ifndef X3D_RUNTIME_IO_STBTT_STBTT_FACE_HPP
#define X3D_RUNTIME_IO_STBTT_STBTT_FACE_HPP

#include "stb_truetype.h"

#include <span>

namespace x3d::runtime::io::stbtt::detail {

/// The bytes stb_truetype may read while this object lives; reads outside them
/// give 0. Hold one around every stbtt_ call that takes the font.
class FontBytes {
public:
  explicit FontBytes(std::span<const unsigned char> bytes);
  ~FontBytes();
  FontBytes(const FontBytes &) = delete;
  FontBytes &operator=(const FontBytes &) = delete;

private:
  std::span<const unsigned char> previous_;
};

/// Parse font `index` of `bytes`, which `info` keeps pointing into. False when
/// it is not a font or its 'head' table is missing or has no valid unitsPerEm.
bool initFace(std::span<const unsigned char> bytes, int index, stbtt_fontinfo &info);

/// Raw unitsPerEm: the uint16 at head + 18. Reading it directly (rather than
/// 1/stbtt_ScaleForMappingEmToPixels) keeps the value an exact integer.
int unitsPerEm(const stbtt_fontinfo &info);

} // namespace x3d::runtime::io::stbtt::detail

#endif // X3D_RUNTIME_IO_STBTT_STBTT_FACE_HPP
