#ifndef X3D_RUNTIME_IO_KTX2_INPUT_HPP
#define X3D_RUNTIME_IO_KTX2_INPUT_HPP

#include "../ReadFile.hpp"
#include "MultiFormatTextureResolver.hpp"
#include "X3DParse.hpp"

namespace x3d::runtime::io::ktx2 {

inline constexpr auto maxInputBytes = codec::ParseLimits{}.maxInputBytes;

// Mixed-format resolvers must identify KTX2 before allocating the file buffer.
inline bool readTextureFile(const std::filesystem::path &path, std::vector<std::uint8_t> &bytes) {
  return detail::readFile(path, bytes, maxInputBytes, extract::kKtx2Magic);
}

} // namespace x3d::runtime::io::ktx2
#endif
