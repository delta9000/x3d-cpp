// Fuzzes the font and movie backends, whose vendored decoders are not written
// for untrusted files. The first byte selects one; scripts/fuzz.sh has seeds.
#include "PlMpegMovieDecoder.hpp"
#include "StbttFontMetrics.hpp"
#include "StbttGlyphAtlas.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace rt = x3d::runtime;

static void font(const std::vector<std::uint8_t> &bytes) {
  const auto shared = std::make_shared<const std::vector<unsigned char>>(bytes.begin(), bytes.end());
  auto faces = rt::io::stbtt::stbttFacesOf(shared);
  if (faces.empty()) return;
  if (faces.size() > 4) faces.resize(4);
  const auto metrics = rt::io::stbtt::makeStbttFaceMetrics(faces);
  for (const std::uint32_t c : {0x41u, 0xE9u, 0x4E00u, 0x1F600u}) (void)metrics({faces[0].family, faces[0].style, c});
  (void)rt::io::stbtt::makeStbttFaceAtlas(faces, 24);
}

static void movie(const std::vector<std::uint8_t> &bytes) {
  const auto decode = rt::io::plmpeg::makePlMpegMovieDecoder([&](const std::string &, rt::extract::AssetKind) {
    return rt::extract::AssetResult::makeReady(bytes);
  });
  for (const double t : {0.0, 0.1, 1.0, 0.05, 5.0})
    if (decode("movie.mpg", t).failed()) break;
  (void)rt::io::plmpeg::makePlMpegMovieAudioDecoder()(bytes);
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  if (size == 0) return 0;
  const std::vector<std::uint8_t> bytes(data + 1, data + size);
  data[0] % 2 ? movie(bytes) : font(bytes);
  return 0;
}
