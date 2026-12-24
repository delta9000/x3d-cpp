// Fuzzes the font and movie backends, whose vendored decoders are not written
// for untrusted files. The first byte selects one; scripts/fuzz.sh has seeds.
#include "PlMpegMovie.hpp"
#include "StbttFontMetrics.hpp"
#include "StbttGlyphAtlas.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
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
  const auto movie = rt::io::plmpeg::Movie::open(bytes);
  if (!movie) return;
  const double end = movie->duration();
  // On, back to an earlier picture, and out of both ends.
  for (const double t : {0.0, 0.1, end / 2, 0.05, end - 0.05, end + 1.0, -1.0}) (void)movie->frame(t);
  const auto sound = movie->sound();
  if (!sound) return;
  std::vector<float> pcm(std::min<std::size_t>(sound.frames, 4096) * sound.channels);
  const std::size_t count = pcm.size() / sound.channels;
  for (const std::size_t first : {std::size_t{0}, sound.frames - count, (sound.frames - count) / 2})
    sound.read(first, count, pcm.data());
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  if (size == 0) return 0;
  const std::vector<std::uint8_t> bytes(data + 1, data + size);
  data[0] % 2 ? movie(bytes) : font(bytes);
  return 0;
}
