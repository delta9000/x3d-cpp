// Compile stb_image in this translation unit; decoder headers stay private.
// See ADR-0024.
#include "StbTextureResolver.hpp"
#include "../ktx2/Ktx2Input.hpp"
#ifdef X3D_CPP_BUILD_KTX2
#include "Ktx2TextureResolver.hpp"
#endif
#include "DdsDecode.hpp"
#include "DicomDecode.hpp"
#include "NrrdDecode.hpp"
#include "RecursionLimits.hpp" // kMaxDecompressedBytes
#include "VolDecode.hpp"

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

// Decode-only: we never use stb's stdio file path (stbi_load); we read the file
// ourselves and decode from memory, identical to the wuffs backend, so the two
// backends differ only in the decoder and the swap-test isolates that variable.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "stb_image.h"

namespace x3d::runtime::io::stb {

x3d::runtime::extract::TextureResolver
makeStbTextureResolver(x3d::runtime::extract::AssetResolver fetch) {
  using x3d::runtime::extract::TexturePixelResult;
  using x3d::runtime::extract::TexturePixels;

  return [fetch =
              std::move(fetch)](const std::string &url) -> TexturePixelResult {
    auto result = fetch(url, x3d::runtime::extract::AssetKind::Texture);
    if (result.pending())
      return TexturePixelResult::makePending();
    const auto &bytes = result.bytes;
    if (!result.ready() || bytes.empty() ||
        bytes.size() >
            static_cast<std::size_t>(std::numeric_limits<int>::max())) {
      return TexturePixelResult::makeFailed();
    }
#ifdef X3D_CPP_BUILD_KTX2
    if (extract::isKtx2(bytes)) return ktx2::decodeKtx2(bytes);
#endif
    // DDS (2D or the six faces of a §34.4.3 cube map): std-only decoder,
    // shared with the wuffs backend. stb_image has no DDS support.
    // NRRD volumes and images (§33.4.2 ImageTexture3D): std-only decoder.
    if (nrrd::isNrrd(bytes.data(), bytes.size())) {
      auto px = nrrd::decodeNrrd(bytes.data(), bytes.size());
      return px ? TexturePixelResult::makeReady(std::move(*px))
                : TexturePixelResult::makeFailed();
    }
    if (dds::isDds(bytes.data(), bytes.size())) {
      auto px = dds::decodeDds(bytes.data(), bytes.size());
      return px ? TexturePixelResult::makeReady(std::move(*px))
                : TexturePixelResult::makeFailed();
    }
    // DICOM and .vol volumes (§33.4.2): std-only decoders. .vol has no
    // magic, so it is tried after every format that has one.
    if (dicom::isDicom(bytes.data(), bytes.size())) {
      auto px = dicom::decodeDicom(bytes.data(), bytes.size());
      return px ? TexturePixelResult::makeReady(std::move(*px))
                : TexturePixelResult::makeFailed();
    }
    if (vol::isVol(bytes.data(), bytes.size())) {
      auto px = vol::decodeVol(bytes.data(), bytes.size());
      return px ? TexturePixelResult::makeReady(std::move(*px))
                : TexturePixelResult::makeFailed();
    }

    // Bottom-left origin (GL convention) — the seam contract. stb returns
    // top-left by default, so flip on load to match wuffs' flipped output.
    stbi_set_flip_vertically_on_load_thread(1);

    int w = 0;
    int h = 0;
    int channels_in_file = 0;
    // A few header bytes can ask for gigabytes: bound them before stb allocates.
    if (!stbi_info_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h,
                               &channels_in_file) ||
        w <= 0 || h <= 0 ||
        static_cast<std::uint64_t>(w) * static_cast<std::uint64_t>(h) > kMaxDecompressedBytes / 4)
      return TexturePixelResult::makeFailed();
    stbi_uc* data = stbi_load_from_memory(
        bytes.data(), static_cast<int>(bytes.size()), &w, &h,
        &channels_in_file, /*desired_channels=*/4);
    if (data == nullptr || w <= 0 || h <= 0) {
      if (data != nullptr) {
        stbi_image_free(data);
      }
      return TexturePixelResult::makeFailed();
    }

    TexturePixels px;
    px.width = static_cast<std::uint32_t>(w);
    px.height = static_cast<std::uint32_t>(h);
    // §18.2.2: grey, grey + alpha, RGB or RGBA, as the file stores it.
    if (channels_in_file >= 1 && channels_in_file <= 4)
      px.components = static_cast<std::uint32_t>(channels_in_file);
    const std::size_t n = static_cast<std::size_t>(w) *
                          static_cast<std::size_t>(h) * 4u;
    px.rgba.assign(data, data + n);
    stbi_image_free(data);
    return TexturePixelResult::makeReady(std::move(px));
  };
}

x3d::runtime::extract::TextureResolver makeStbTextureResolver() {
  return makeStbTextureResolver([](const std::string &url,
                                   x3d::runtime::extract::AssetKind) {
    std::vector<std::uint8_t> bytes;
    return ktx2::readTextureFile(url, bytes)
               ? x3d::runtime::extract::AssetResult::makeReady(std::move(bytes))
               : x3d::runtime::extract::AssetResult::makeFailed();
  });
}

}  // namespace x3d::runtime::io::stb
