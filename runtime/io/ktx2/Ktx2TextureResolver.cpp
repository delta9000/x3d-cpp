#include "Ktx2TextureResolver.hpp"

#include "Ktx2Input.hpp"
#include "ResourceBudget.hpp"
#include "basisu_transcoder.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <mutex>

namespace x3d::runtime::io::ktx2 {
namespace {

using Bytes = std::span<const std::uint8_t>;
using Result = extract::TexturePixelResult;
constexpr std::uint32_t maxSide = 16384;

// The Basis header types store integers as little-endian byte arrays. Copy a
// validated range into a local object so the caller's input can be unaligned.
template<class T>
T read(const std::uint8_t *p) {
  T value;
  std::memcpy(static_cast<void *>(&value), p, sizeof(value));
  return value;
}

bool fits(std::uint64_t offset, std::uint64_t length, std::uint64_t end) {
  return offset <= end && length <= end - offset;
}

bool validGlobalData(Bytes data, std::uint32_t levels) {
  using Header = basist::ktx2_etc1s_global_data_header;
  using Image = basist::ktx2_etc1s_image_desc;
  const auto tablesOffset = sizeof(Header) + levels * sizeof(Image);
  if (data.size() < tablesOffset) return false;
  const auto h = read<Header>(data.data());
  // The two palette counts are 16-bit. All four byte lengths must fit the
  // payload following the descriptors, before Basis allocates either palette.
  return h.m_endpoint_count && h.m_selector_count && h.m_endpoints_byte_length &&
         h.m_selectors_byte_length && h.m_tables_byte_length &&
         h.m_endpoints_byte_length.get_uint64() + h.m_selectors_byte_length +
                 h.m_tables_byte_length + h.m_extended_byte_length == data.size() - tablesOffset;
}

bool validContainer(Bytes bytes) {
  using Header = basist::ktx2_header;
  using Level = basist::ktx2_level_index;
  if (bytes.size() > maxInputBytes || bytes.size() < sizeof(Header) || !extract::isKtx2(bytes))
    return false;
  const auto h = read<Header>(bytes.data());
  const std::uint32_t w = h.m_pixel_width, height = h.m_pixel_height, levels = h.m_level_count;
  if (h.m_vk_format || h.m_type_size != 1 || h.m_pixel_depth || h.m_layer_count ||
      h.m_face_count != 1 || !w || !height || w > maxSide || height > maxSide ||
      std::uint64_t(w) * height > kMaxDecompressedBytes / 4 ||
      !levels || levels > static_cast<unsigned>(std::bit_width(std::max(w, height))))
    return false;

  const std::uint32_t dfd = h.m_dfd_byte_offset, dfdSize = h.m_dfd_byte_length;
  if (dfd != sizeof(Header) + levels * sizeof(Level) || (dfdSize != 44 && dfdSize != 60) ||
      !fits(dfd, dfdSize, bytes.size()))
    return false;
  const bool etc1s = bytes[dfd + 12] == basist::KTX2_KDF_DF_MODEL_ETC1S;
  const std::uint32_t scheme = h.m_supercompression_scheme;
  if (etc1s ? scheme != basist::KTX2_SS_BASISLZ
            : bytes[dfd + 12] != basist::KTX2_KDF_DF_MODEL_UASTC_LDR_4X4 ||
                  (scheme != basist::KTX2_SS_NONE && scheme != basist::KTX2_SS_ZSTANDARD))
    return false;
  // The seam carries straight alpha. KTX2 DFD flag 1 denotes premultiplied alpha.
  if (bytes[dfd + 15]) return false;

  std::uint64_t metadataEnd = dfd + dfdSize;
  const std::uint32_t kvd = h.m_kvd_byte_offset, kvdSize = h.m_kvd_byte_length;
  if (kvdSize) {
    // Limit the transcoder's key/value copies, including many tiny entries.
    if (kvd != metadataEnd || kvdSize > (64u << 10) || !fits(kvd, kvdSize, bytes.size()))
      return false;
    metadataEnd = kvd + kvdSize;
  } else if (kvd) return false;
  const auto sgd = h.m_sgd_byte_offset.get_uint64(), sgdSize = h.m_sgd_byte_length.get_uint64();
  if (etc1s) {
    if (sgd < metadataEnd || !fits(sgd, sgdSize, bytes.size()) ||
        !validGlobalData(bytes.subspan(sgd, sgdSize), levels))
      return false;
    metadataEnd = sgd + sgdSize;
  } else if (sgd || sgdSize) return false;

  // KTX2 stores the smallest mip first. Check even the levels we discard,
  // including the expanded UASTC block array passed to ZSTD_decompress.
  std::uint64_t end = bytes.size();
  for (std::uint32_t i = 0; i < levels; ++i) {
    const auto level = read<Level>(bytes.data() + sizeof(Header) + i * sizeof(Level));
    const auto offset = level.m_byte_offset.get_uint64(), length = level.m_byte_length.get_uint64();
    const auto expanded = level.m_uncompressed_byte_length.get_uint64();
    if (!length || offset < metadataEnd || !fits(offset, length, end)) return false;
    end = offset;
    if (etc1s) {
      using Image = basist::ktx2_etc1s_image_desc;
      const auto desc = read<Image>(bytes.data() + sgd +
                                    sizeof(basist::ktx2_etc1s_global_data_header) + i * sizeof(Image));
      if (expanded || !desc.m_rgb_slice_byte_length ||
          !fits(desc.m_rgb_slice_byte_offset, desc.m_rgb_slice_byte_length, length) ||
          !fits(desc.m_alpha_slice_byte_offset, desc.m_alpha_slice_byte_length, length) ||
          (desc.m_alpha_slice_byte_length != 0) != (dfdSize == 60))
        return false;
    } else {
      const auto blockCols = (std::max(1u, w >> i) + 3) / 4;
      const auto blockRows = (std::max(1u, height >> i) + 3) / 4;
      if (expanded != std::uint64_t(blockCols) * blockRows * 16 ||
          (scheme == basist::KTX2_SS_NONE && (length != expanded || offset % 16 != 0)))
        return false;
    }
  }
  parse_meter::checkFieldElements(std::size_t(w) * height);
  return true;
}

} // namespace

extract::TexturePixelResult decodeKtx2(Bytes bytes) {
  if (auto *meter = parse_meter::active()) meter->limits.budget.check("KTX2");
  if (!validContainer(bytes)) return Result::makeFailed();
  // Raw UASTC levels are block-aligned relative to the file. Preserve that
  // alignment for the transcoder when the file itself is a subspan.
  std::vector<std::uint8_t> aligned;
  if (reinterpret_cast<std::uintptr_t>(bytes.data()) % alignof(std::uint32_t)) {
    aligned.assign(bytes.begin(), bytes.end());
    bytes = aligned;
  }
  static std::once_flag initialized;
  std::call_once(initialized, basist::basisu_transcoder_init);
  basist::ktx2_transcoder decoder;
  if (!decoder.init(bytes.data(), static_cast<std::uint32_t>(bytes.size())))
    return Result::makeFailed();

  bool topDown = true, rightToLeft = false;
  if (const auto *orientation = decoder.find_key("KTXorientation")) {
    if (orientation->size() < 3 || ((*orientation)[0] != 'r' && (*orientation)[0] != 'l') ||
        ((*orientation)[1] != 'd' && (*orientation)[1] != 'u') || (*orientation)[2] != 0)
      return Result::makeFailed();
    rightToLeft = (*orientation)[0] == 'l';
    topDown = (*orientation)[1] == 'd';
  }
  if (!decoder.start_transcoding()) return Result::makeFailed();
  extract::TexturePixels pixels;
  pixels.width = decoder.get_width();
  pixels.height = decoder.get_height();
  pixels.components = decoder.get_has_alpha() ? 4 : 3;
  const auto count = pixels.width * pixels.height;
  pixels.rgba.resize(std::size_t(count) * 4);
  if (!decoder.transcode_image_level(0, 0, 0, pixels.rgba.data(), count,
                                     basist::transcoder_texture_format::cTFRGBA32))
    return Result::makeFailed();

  const auto stride = std::size_t(pixels.width) * 4;
  if (topDown) {
    for (std::uint32_t y = 0; y < pixels.height / 2; ++y) {
      auto *row = pixels.rgba.data() + y * stride;
      std::swap_ranges(row, row + stride, pixels.rgba.data() + (pixels.height - 1 - y) * stride);
    }
  }
  if (rightToLeft) {
    for (std::size_t y = 0; y < pixels.rgba.size(); y += stride) {
      auto *row = pixels.rgba.data() + y;
      for (std::size_t x = 0; x < pixels.width / 2; ++x)
        std::swap_ranges(row + 4 * x, row + 4 * x + 4, row + stride - 4 * x - 4);
    }
  }
  return Result::makeReady(std::move(pixels));
}

extract::TextureResolver makeKtx2TextureResolver() {
  return [](const std::string &url) {
    std::vector<std::uint8_t> bytes;
    return detail::readFile(url, bytes, maxInputBytes) ? decodeKtx2(bytes) : Result::makeFailed();
  };
}

} // namespace x3d::runtime::io::ktx2
