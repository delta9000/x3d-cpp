#ifndef X3D_RUNTIME_IO_KTX2_TEXTURE_RESOLVER_HPP
#define X3D_RUNTIME_IO_KTX2_TEXTURE_RESOLVER_HPP

#include "TextureResolver.hpp"

#include <span>

namespace x3d::runtime::io::ktx2 {

/// Decode level zero of a 2D ETC1S or UASTC KTX2 image to bottom-up RGBA8.
extract::TexturePixelResult decodeKtx2(std::span<const std::uint8_t> bytes);
extract::TextureResolver makeKtx2TextureResolver();

} // namespace x3d::runtime::io::ktx2
#endif
