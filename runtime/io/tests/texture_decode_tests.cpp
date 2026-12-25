// Texture decoding, failure handling, and format routing; see ADR-0024.
#ifdef X3D_CPP_BUILD_KTX2
#include "Ktx2Input.hpp"
#include "Ktx2TextureResolver.hpp"
#endif
#include "MultiFormatTextureResolver.hpp"
#include "StbTextureResolver.hpp"
#include "TextureResolver.hpp"
#include "WuffsTextureResolver.hpp"
#include "doctest/doctest.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace x3d::runtime::extract;
using x3d::runtime::io::stb::makeStbTextureResolver;
using x3d::runtime::io::wuffs::makeWuffsTextureResolver;

namespace {

std::string fx(const char* name) {
  return std::string(FIXTURES_DIR) + "/" + name;
}

std::vector<std::uint8_t> readBytes(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f),
                                   std::istreambuf_iterator<char>());
}

// The lossless swap matrix: the intersection of stb_image and wuffs v0.3.4
// codecs that decode to exactly-reproducible 8-bit RGBA. (PNM is stb-only in
// wuffs v0.3.x, so it is not compared; see ADR-0024.)
const char* const kLosslessFixtures[] = {
    "rgba_gradient.png",
    "rgb_checker.bmp",
    "palette.gif",
    "rgba.tga",
};

}  // namespace

TEST_CASE("texture resolvers: threads share one resolver from its first use") {
  // native-host-contract.md, "Sharing callbacks between sessions".
  std::vector<std::pair<TextureResolver, std::string>> shared;
  for (const char* name : kLosslessFixtures) {
    shared.emplace_back(makeStbTextureResolver(), fx(name));
    shared.emplace_back(makeWuffsTextureResolver(), fx(name));
  }
#ifdef X3D_CPP_BUILD_KTX2
  for (const char* name : {"ktx2/Dot_C.ktx2", "ktx2/Hex_N.ktx2"})
    shared.emplace_back(x3d::runtime::io::ktx2::makeKtx2TextureResolver(), fx(name));
#endif
  std::vector<std::vector<TexturePixelResult>> got(4);
  std::vector<std::thread> threads;
  for (auto& mine : got)
    threads.emplace_back([&shared, &mine] {
      for (const auto& [resolver, path] : shared) mine.push_back(resolver(path));
    });
  for (auto& thread : threads) thread.join();
  for (const auto& mine : got) {
    for (std::size_t i = 0; i < shared.size(); ++i) {
      INFO(shared[i].second);
      REQUIRE(mine[i].ready());
      CHECK(mine[i].pixels->rgba == got[0][i].pixels->rgba);
    }
  }
}

TEST_CASE("texture_backend_a_stb") {
  TextureResolver r = makeStbTextureResolver();
  CHECK((static_cast<bool>(r)));

  const TexturePixelResult ok = r(fx("rgba_gradient.png"));
  CHECK((ok.ready()));
  CHECK((ok.pixels->width == 16));
  CHECK((ok.pixels->height == 16));
  CHECK((ok.pixels->rgba.size() == 16u * 16u * 4u));

  CHECK((r(fx("does-not-exist.png")).failed()));
  CHECK((r(fx("garbage.bin")).failed()));
  CHECK((r("http://example.com/x.png").failed()));
}

TEST_CASE("texture_backend_b_wuffs") {
  TextureResolver r = makeWuffsTextureResolver();
  CHECK((static_cast<bool>(r)));

  const TexturePixelResult ok = r(fx("rgba_gradient.png"));
  CHECK((ok.ready()));
  CHECK((ok.pixels->width == 16));
  CHECK((ok.pixels->height == 16));
  CHECK((ok.pixels->rgba.size() == 16u * 16u * 4u));

  CHECK((r(fx("does-not-exist.png")).failed()));
  CHECK((r(fx("garbage.bin")).failed()));
  CHECK((r("http://example.com/x.png").failed()));
}

TEST_CASE("texture_swap_byte_equal") {
  TextureResolver a = makeStbTextureResolver();
  TextureResolver b = makeWuffsTextureResolver();

  for (const char* name : kLosslessFixtures) {
    CAPTURE(name);
    const TexturePixelResult ra = a(fx(name));
    const TexturePixelResult rb = b(fx(name));

    CHECK((ra.ready()));
    CHECK((rb.ready()));
    CHECK((ra.pixels->width == rb.pixels->width));
    CHECK((ra.pixels->height == rb.pixels->height));
    CHECK((ra.pixels->rgba.size() == rb.pixels->rgba.size()));
    CHECK((ra.pixels->rgba == rb.pixels->rgba));
  }
}

TEST_CASE("texture_swap_failed_parity") {
  TextureResolver a = makeStbTextureResolver();
  TextureResolver b = makeWuffsTextureResolver();

  // Corrupt input (valid PNG signature, garbage body): both fail, identically.
  CHECK((a(fx("truncated.png")).failed()));
  CHECK((b(fx("truncated.png")).failed()));

  // Missing path: both fail.
  CHECK((a(fx("nope.png")).failed()));
  CHECK((b(fx("nope.png")).failed()));
}

TEST_CASE("multiformat_sniff") {
  CHECK(sniffImageFormat(readBytes(fx("ktx2/Dot_C.ktx2"))) == ImageFormat::Ktx2);
  CHECK((sniffImageFormat(readBytes(fx("rgba_gradient.png"))) ==
         ImageFormat::Png));
  CHECK((sniffImageFormat(readBytes(fx("rgb_checker.bmp"))) ==
         ImageFormat::Bmp));
  CHECK((sniffImageFormat(readBytes(fx("palette.gif"))) == ImageFormat::Gif));
  CHECK((sniffImageFormat(readBytes(fx("rgba.tga"))) == ImageFormat::Tga));
  CHECK((!sniffImageFormat(readBytes(fx("garbage.bin"))).has_value()));
}

TEST_CASE("multiformat_composer_routing") {
  // An array of decoders behind one seam: route each format to a chosen backend.
  std::map<ImageFormat, TextureResolver> decoders;
  decoders[ImageFormat::Png] = makeWuffsTextureResolver();
  decoders[ImageFormat::Bmp] = makeStbTextureResolver();
  decoders[ImageFormat::Gif] = makeStbTextureResolver();
  decoders[ImageFormat::Tga] = makeWuffsTextureResolver();
  TextureResolver r = makeMultiFormatTextureResolver(std::move(decoders));

  for (const char* name : kLosslessFixtures) {
    CAPTURE(name);
    const TexturePixelResult res = r(fx(name));
    CHECK((res.ready()));
    CHECK((res.pixels->width == 16));
    CHECK((res.pixels->height == 16));
  }

  // Unsniffable blob: Failed (routing happens before any decoder is called).
  CHECK((r(fx("garbage.bin")).failed()));

  // A sniffed format with no registered decoder: Failed, not a misroute.
  std::map<ImageFormat, TextureResolver> only_bmp;
  only_bmp[ImageFormat::Bmp] = makeStbTextureResolver();
  TextureResolver r2 = makeMultiFormatTextureResolver(std::move(only_bmp));
  CHECK((r2(fx("rgba_gradient.png")).failed()));  // PNG sniffed, none registered
  CHECK((r2(fx("rgb_checker.bmp")).ready()));
}

// DDS (REQ-CUBE: §34.4.3 ImageCubeMapTexture)
// Both backends route "DDS " bytes to the shared std-only decoder
// (runtime/io/dds/DdsDecode.hpp). The files are built here byte by byte.
namespace {

void put32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) b[at + i] = static_cast<std::uint8_t>(v >> (8 * i));
}

// A DDS header: `fourCC` 0 means uncompressed 32-bit BGRA (A8R8G8B8 masks).
std::vector<std::uint8_t> ddsHeader(std::uint32_t w, std::uint32_t h,
                                    const char* fourCC, std::uint32_t caps2) {
  std::vector<std::uint8_t> b(128, 0);
  b[0] = 'D'; b[1] = 'D'; b[2] = 'S'; b[3] = ' ';
  put32(b, 4, 124);
  put32(b, 8, 0x1007);  // CAPS | HEIGHT | WIDTH | PIXELFORMAT
  put32(b, 12, h);
  put32(b, 16, w);
  put32(b, 76, 32);
  if (fourCC) {
    put32(b, 80, 0x4);
    for (int i = 0; i < 4; ++i) b[84 + i] = static_cast<std::uint8_t>(fourCC[i]);
  } else {
    put32(b, 80, 0x41);  // RGB | ALPHAPIXELS
    put32(b, 88, 32);
    put32(b, 92, 0x00FF0000u);
    put32(b, 96, 0x0000FF00u);
    put32(b, 100, 0x000000FFu);
    put32(b, 104, 0xFF000000u);
  }
  put32(b, 108, 0x1000);
  put32(b, 112, caps2);
  return b;
}

std::string writeTemp(const char* name, const std::vector<std::uint8_t>& bytes) {
  const std::string path = std::string(TEMP_DIR) + "/" + name;
  std::ofstream(path, std::ios::binary)
      .write(reinterpret_cast<const char*>(bytes.data()),
             static_cast<std::streamsize>(bytes.size()));
  return path;
}

// RGBA of texel (x, y) of `layer`, bottom-left origin.
std::vector<int> texel(const TexturePixels& p, std::uint32_t layer, std::uint32_t x,
                       std::uint32_t y) {
  const std::size_t i = ((layer * p.height + y) * p.width + x) * 4;
  return {p.rgba[i], p.rgba[i + 1], p.rgba[i + 2], p.rgba[i + 3]};
}

}  // namespace

TEST_CASE("texture_dds_cube_without_faces") {
  // A 128-byte header claiming a 16384x16384 cube map with no faces present
  // once sized a 6 GiB result before any face data was checked.
  const std::string path = writeTemp("faceless_cube.dds", ddsHeader(16384, 16384, nullptr, 0x200));
  for (const TextureResolver& r : {makeStbTextureResolver(), makeWuffsTextureResolver()})
    CHECK((r(path).failed()));
}

TEST_CASE("texture_dds_cube_and_2d") {
  // A 2x2 BGRA cube map. DDS face k (+X, -X, +Y, -Y, +Z, -Z) is solid
  // grey 10*(k+1) except its top-left texel (the first stored), which is red.
  auto cube = ddsHeader(2, 2, nullptr, 0x200 | 0xFC00);
  for (int face = 0; face < 6; ++face)
    for (int i = 0; i < 4; ++i) {
      const std::uint8_t g = static_cast<std::uint8_t>(10 * (face + 1));
      if (i == 0) cube.insert(cube.end(), {0, 0, 255, 255});  // B G R A
      else cube.insert(cube.end(), {g, g, g, 255});
    }
  const std::string cubePath = writeTemp("cube_bgra.dds", cube);

  // A 4x4 DXT1 2D texture: one block, colour0 = pure red, every index 0.
  auto dxt1 = ddsHeader(4, 4, "DXT1", 0);
  dxt1.insert(dxt1.end(), {0x00, 0xF8, 0x00, 0x00, 0, 0, 0, 0});
  const std::string dxt1Path = writeTemp("red_dxt1.dds", dxt1);

  // A 4x4 DXT5 2D texture: alpha0 = 255, alpha1 = 0, every alpha index 1
  // (alpha 0); colour0 = pure green.
  auto dxt5 = ddsHeader(4, 4, "DXT5", 0);
  dxt5.insert(dxt5.end(), {255, 0, 0x49, 0x92, 0x24, 0x49, 0x92, 0x24,
                           0xE0, 0x07, 0x00, 0x00, 0, 0, 0, 0});
  const std::string dxt5Path = writeTemp("green_dxt5.dds", dxt5);

  // Only the +X face present.
  auto partial = ddsHeader(1, 1, nullptr, 0x200 | 0x400);
  partial.insert(partial.end(), {0, 255, 0, 255});
  const std::string partialPath = writeTemp("partial.dds", partial);

  auto truncated = cube;
  truncated.resize(150);
  const std::string truncatedPath = writeTemp("truncated.dds", truncated);

  for (const TextureResolver& r : {makeStbTextureResolver(), makeWuffsTextureResolver()}) {
    const TexturePixelResult c = r(cubePath);
    REQUIRE((c.ready()));
    CHECK((c.pixels->width == 2 && c.pixels->height == 2 && c.pixels->layers == 6));
    CHECK((c.pixels->rgba.size() == 2u * 2u * 4u * 6u));
    // X3D layer order front, back, left, right, top, bottom = DDS face
    // +Z, -Z, -X, +X, +Y, -Y (k = 4, 5, 1, 0, 2, 3).
    const int ddsFace[6] = {4, 5, 1, 0, 2, 3};
    for (std::uint32_t layer = 0; layer < 6; ++layer) {
      const int g = 10 * (ddsFace[layer] + 1);
      CHECK((texel(*c.pixels, layer, 1, 0) == std::vector<int>{g, g, g, 255}));
      // The first stored (top-left) texel lands in the top row: y = 1.
      CHECK((texel(*c.pixels, layer, 0, 1) == std::vector<int>{255, 0, 0, 255}));
    }

    const TexturePixelResult red = r(dxt1Path);
    REQUIRE((red.ready()));
    CHECK((red.pixels->layers == 1 && red.pixels->width == 4));
    CHECK((texel(*red.pixels, 0, 2, 3) == std::vector<int>{255, 0, 0, 255}));

    const TexturePixelResult green = r(dxt5Path);
    REQUIRE((green.ready()));
    CHECK((texel(*green.pixels, 0, 1, 1) == std::vector<int>{0, 255, 0, 0}));

    const TexturePixelResult part = r(partialPath);
    REQUIRE((part.ready()));
    CHECK((texel(*part.pixels, 0, 0, 0) == std::vector<int>{255, 255, 255, 255}));
    CHECK((texel(*part.pixels, 3, 0, 0) == std::vector<int>{0, 255, 0, 255}));  // right = +X

    CHECK((r(truncatedPath).failed()));
  }
}

TEST_CASE("texture_volume_dds_and_nrrd") {
  // A 2x1x3 BGRA volume DDS: slice z is solid grey 50*(z+1).
  auto vol = ddsHeader(2, 1, nullptr, 0x200000);
  put32(vol, 24, 3);
  for (int z = 0; z < 3; ++z)
    for (int i = 0; i < 2; ++i) {
      const std::uint8_t g = static_cast<std::uint8_t>(50 * (z + 1));
      vol.insert(vol.end(), {g, g, g, 255});
    }
  const std::string volPath = writeTemp("volume.dds", vol);

  auto text = [](const std::string& s) { return std::vector<std::uint8_t>(s.begin(), s.end()); };
  // 2x2x2 uchar raw: values 0..7 in x-fastest order.
  auto raw = text("NRRD0004\n# a comment\ntype: uchar\ndimension: 3\nsizes: 2 2 2\n"
                  "encoding: raw\nspace directions: (1,0,0) (0,1,0) (0,0,1)\n\n");
  for (int i = 0; i < 8; ++i) raw.push_back(static_cast<std::uint8_t>(i * 30));
  const std::string rawPath = writeTemp("u8.nrrd", raw);

  // 16-bit big-endian, 2x1x1, values 100 and 300: mapped to 0 and 255.
  auto u16 = text("NRRD0004\ntype: ushort\ndimension: 3\nsizes: 2 1 1\nendian: big\n"
                  "encoding: raw\n\n");
  u16.insert(u16.end(), {0x00, 0x64, 0x01, 0x2C});
  const std::string u16Path = writeTemp("u16.nrrd", u16);

  // RGB colour axis first, ascii, 1x1x2.
  auto rgb = text("NRRD0005\ntype: float\ndimension: 4\nsizes: 3 1 1 2\n"
                  "kinds: RGB-color domain domain domain\nencoding: ascii\n\n"
                  "0 0.5 1\n1 0.5 0\n");
  const std::string rgbPath = writeTemp("rgb.nrrd", rgb);

  // gzip of the same 8 bytes as `raw` (gzip -n, fixed bytes).
  auto gz = text("NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\nencoding: gzip\n\n");
  const std::uint8_t gzBytes[] = {0x1f, 0x8b, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03,
                                  0x63, 0x90, 0xb3, 0x89, 0xaa, 0x98, 0xb6, 0xe5, 0x12, 0x00,
                                  0x33, 0xbc, 0xb9, 0xec, 0x08, 0x00, 0x00, 0x00};
  gz.insert(gz.end(), std::begin(gzBytes), std::end(gzBytes));
  const std::string gzPath = writeTemp("u8gz.nrrd", gz);

  const std::string detachedPath =
      writeTemp("detached.nhdr", text("NRRD0004\ntype: uchar\ndimension: 3\nsizes: 2 2 2\n"
                                      "data file: u8.raw\nencoding: raw\n\n"));

  auto voxel = [](const TexturePixels& p, std::uint32_t x, std::uint32_t y, std::uint32_t z) {
    const std::size_t i = ((z * p.height + y) * p.width + x) * 4;
    return std::vector<int>{p.rgba[i], p.rgba[i + 1], p.rgba[i + 2], p.rgba[i + 3]};
  };
  for (const TextureResolver& r : {makeStbTextureResolver(), makeWuffsTextureResolver()}) {
    const TexturePixelResult v = r(volPath);
    REQUIRE((v.ready()));
    CHECK((v.pixels->width == 2 && v.pixels->height == 1 && v.pixels->depth == 3));
    CHECK((v.pixels->rgba.size() == 2u * 1u * 3u * 4u));
    for (std::uint32_t z = 0; z < 3; ++z) {
      const int g = 50 * static_cast<int>(z + 1);
      CHECK((voxel(*v.pixels, 1, 0, z) == std::vector<int>{g, g, g, 255}));
    }

    for (const std::string& path : {rawPath, gzPath}) {
      const TexturePixelResult n = r(path);
      REQUIRE((n.ready()));
      CHECK((n.pixels->width == 2 && n.pixels->height == 2 && n.pixels->depth == 2));
      CHECK((n.pixels->components == 1));
      CHECK((voxel(*n.pixels, 1, 0, 0) == std::vector<int>{30, 30, 30, 255}));
      CHECK((voxel(*n.pixels, 0, 1, 1) == std::vector<int>{180, 180, 180, 255}));
      CHECK((voxel(*n.pixels, 1, 1, 1) == std::vector<int>{210, 210, 210, 255}));
    }

    const TexturePixelResult w = r(u16Path);
    REQUIRE((w.ready()));
    CHECK((voxel(*w.pixels, 0, 0, 0) == std::vector<int>{0, 0, 0, 255}));
    CHECK((voxel(*w.pixels, 1, 0, 0) == std::vector<int>{255, 255, 255, 255}));

    const TexturePixelResult c = r(rgbPath);
    REQUIRE((c.ready()));
    CHECK((c.pixels->components == 3 && c.pixels->depth == 2));
    CHECK((voxel(*c.pixels, 0, 0, 0) == std::vector<int>{0, 128, 255, 255}));
    CHECK((voxel(*c.pixels, 0, 0, 1) == std::vector<int>{255, 128, 0, 255}));

    CHECK((r(detachedPath).failed()));
  }
}

TEST_CASE("texture_nonfinite_nrrd_and_2d_dds_depth") {
  // Raw little-endian floats 0, NaN, 1, +inf: the range comes from the finite
  // samples only, NaN maps to 0 and +inf saturates to 255.
  const std::string head = "NRRD0004\ntype: float\ndimension: 3\nsizes: 4 1 1\n"
                           "endian: little\nencoding: raw\n\n";
  std::vector<std::uint8_t> nrrd(head.begin(), head.end());
  for (float f : {0.0f, std::numeric_limits<float>::quiet_NaN(), 1.0f,
                  std::numeric_limits<float>::infinity()}) {
    std::uint8_t b[4];
    std::memcpy(b, &f, 4);
    nrrd.insert(nrrd.end(), b, b + 4);
  }
  const std::string nrrdPath = writeTemp("nonfinite.nrrd", nrrd);

  // A 2D BGRA DDS whose unused dwDepth holds garbage: still a 1x1 texture.
  auto flat = ddsHeader(1, 1, nullptr, 0);
  put32(flat, 24, 0xDEADBEEFu);
  flat.insert(flat.end(), {0, 0, 255, 255});
  const std::string flatPath = writeTemp("garbage_depth.dds", flat);

  for (const TextureResolver& r : {makeStbTextureResolver(), makeWuffsTextureResolver()}) {
    const TexturePixelResult n = r(nrrdPath);
    REQUIRE((n.ready()));
    const auto& px = n.pixels->rgba;
    CHECK((px[0] == 0 && px[4] == 0 && px[8] == 255 && px[12] == 255));

    const TexturePixelResult d = r(flatPath);
    REQUIRE((d.ready()));
    CHECK((d.pixels->width == 1 && d.pixels->depth <= 1));
    CHECK((texel(*d.pixels, 0, 0, 0) == std::vector<int>{255, 0, 0, 255}));
  }
}

TEST_CASE("texture_hostile_headers_fail_fast") {
  // A 4x4 BGRA DDS claiming 2^32 - 1 mip levels: a 4x4 chain has 3.
  auto mips = ddsHeader(4, 4, nullptr, 0);
  put32(mips, 28, 0xFFFFFFFFu);
  mips.resize(mips.size() + 4 * 4 * 4, 0x80);
  const std::string mipsPath = writeTemp("mips.dds", mips);
  auto fullChain = ddsHeader(4, 4, nullptr, 0);
  put32(fullChain, 28, 3);
  fullChain.resize(fullChain.size() + (16 + 4 + 1) * 4, 0x80);
  const std::string fullChainPath = writeTemp("full_chain.dds", fullChain);

  // A header-only cube claiming six 16384x16384 faces: rejected before the
  // six-layer result (6 GiB) is allocated.
  const std::string hugeCubePath =
      writeTemp("huge_cube.dds", ddsHeader(16384, 16384, nullptr, 0x200 | 0xFC00));

  // An ascii NRRD whose header asks for 4096 x 4096 x 16 values (2^28) with a
  // few bytes of data: rejected without reserving gigabytes.
  const std::string header = "NRRD0004\ntype: float\ndimension: 3\nsizes: 4096 4096 16\n"
                             "encoding: ascii\n\n1 2 3\n";
  const std::string nrrdPath =
      writeTemp("huge_ascii.nrrd", std::vector<std::uint8_t>(header.begin(), header.end()));

  // A 1x1 frame on a GIF screen of 20000x20000: the RGBA result would be 1.6 GB.
  const std::string gifPath = writeTemp(
      "huge.gif", {'G', 'I', 'F', '8', '9', 'a', 0x20, 0x4E, 0x20, 0x4E, 0x80, 0, 0, 0, 0, 0,
                   0xFF, 0xFF, 0xFF, 0x2C, 0, 0, 0, 0, 1, 0, 1, 0, 0, 2, 2, 0x44, 1, 0, 0x3B});

  for (const TextureResolver& r : {makeStbTextureResolver(), makeWuffsTextureResolver()}) {
    CHECK((r(gifPath).failed()));
    CHECK((r(mipsPath).failed()));
    CHECK((r(fullChainPath).ready()));
    CHECK((r(nrrdPath).failed()));
    CHECK((r(hugeCubePath).failed()));
  }
}

// DICOM and .vol (§33.4.2): both backends route them to the shared std-only
// decoders (runtime/io/dicom, runtime/io/vol). The files are built here.
namespace {

struct DicomWriter {
  bool explicitVr = true;
  bool bigEndian = false;
  std::vector<std::uint8_t> out;

  void u16(std::uint16_t v) {
    if (bigEndian) out.insert(out.end(), {std::uint8_t(v >> 8), std::uint8_t(v)});
    else out.insert(out.end(), {std::uint8_t(v), std::uint8_t(v >> 8)});
  }
  void u32(std::uint32_t v) {
    if (bigEndian) { u16(std::uint16_t(v >> 16)); u16(std::uint16_t(v)); }
    else { u16(std::uint16_t(v)); u16(std::uint16_t(v >> 16)); }
  }
  void element(std::uint16_t g, std::uint16_t e, const char* vr,
               const std::vector<std::uint8_t>& value) {
    u16(g);
    u16(e);
    const std::string v = vr;
    if (explicitVr && g != 0xFFFE) {
      out.insert(out.end(), v.begin(), v.end());
      if (v == "OB" || v == "OW" || v == "SQ" || v == "UN") {
        u16(0);
        u32(static_cast<std::uint32_t>(value.size()));
      } else {
        u16(static_cast<std::uint16_t>(value.size()));
      }
    } else {
      u32(static_cast<std::uint32_t>(value.size()));
    }
    out.insert(out.end(), value.begin(), value.end());
  }
  void us(std::uint16_t g, std::uint16_t e, std::uint16_t v) {
    std::vector<std::uint8_t> b = bigEndian ? std::vector<std::uint8_t>{std::uint8_t(v >> 8), std::uint8_t(v)}
                                            : std::vector<std::uint8_t>{std::uint8_t(v), std::uint8_t(v >> 8)};
    element(g, e, "US", b);
  }
  void str(std::uint16_t g, std::uint16_t e, const char* vr, std::string s) {
    if (s.size() % 2) s.push_back(' ');
    element(g, e, vr, std::vector<std::uint8_t>(s.begin(), s.end()));
  }
  void image(std::uint16_t rows, std::uint16_t cols, const char* photometric, std::uint16_t samples,
             std::uint16_t bits, std::uint16_t stored, bool isSigned) {
    us(0x0028, 0x0002, samples);
    str(0x0028, 0x0004, "CS", photometric);
    us(0x0028, 0x0010, rows);
    us(0x0028, 0x0011, cols);
    us(0x0028, 0x0100, bits);
    us(0x0028, 0x0101, stored);
    us(0x0028, 0x0102, static_cast<std::uint16_t>(stored - 1));
    us(0x0028, 0x0103, isSigned ? 1 : 0);
  }
};

// Preamble, "DICM" and a file meta group naming the transfer syntax.
std::vector<std::uint8_t> dicomFile(const std::string& transferSyntax,
                                    const std::vector<std::uint8_t>& dataset) {
  std::vector<std::uint8_t> b(128, 0);
  b.insert(b.end(), {'D', 'I', 'C', 'M'});
  DicomWriter meta;
  std::string ts = transferSyntax;
  if (ts.size() % 2) ts.push_back('\0');
  meta.element(0x0002, 0x0010, "UI", std::vector<std::uint8_t>(ts.begin(), ts.end()));
  b.insert(b.end(), meta.out.begin(), meta.out.end());
  b.insert(b.end(), dataset.begin(), dataset.end());
  return b;
}

std::vector<std::uint8_t> le16(std::initializer_list<int> values) {
  std::vector<std::uint8_t> b;
  for (int v : values) b.insert(b.end(), {std::uint8_t(v), std::uint8_t(v >> 8)});
  return b;
}

std::vector<std::uint8_t> bytesOf(const std::string& s) { return {s.begin(), s.end()}; }

}  // namespace

TEST_CASE("DICOM values that overflow the rescale do not set the grey range") {
  DicomWriter image;
  image.image(1, 3, "MONOCHROME2", 1, 8, 8, false);
  image.str(0x0028, 0x1053, "DS", "1e308");
  image.element(0x7FE0, 0x0010, "OB", {0, 1, 2, 0});  // 0, 1e308, infinity
  const std::string path =
      writeTemp("overflow.dcm", dicomFile("1.2.840.10008.1.2.1", image.out));
  for (const TextureResolver& r : {makeStbTextureResolver(), makeWuffsTextureResolver()}) {
    const TexturePixelResult p = r(path);
    REQUIRE((p.ready()));
    CHECK((texel(*p.pixels, 0, 0, 0) == std::vector<int>{0, 0, 0, 255}));
    CHECK((texel(*p.pixels, 0, 1, 0) == std::vector<int>{255, 255, 255, 255}));
    CHECK((texel(*p.pixels, 0, 2, 0) == std::vector<int>{255, 255, 255, 255}));
  }
}

TEST_CASE("texture_volume_dicom") {
  constexpr const char* kExplicitLE = "1.2.840.10008.1.2.1";
  // Explicit VR little endian, 16-bit MONOCHROME2, 2 columns x 2 rows x 2
  // frames, no window: the volume range 0..700 maps to 0..255, and the first
  // stored row is the top (y = 1).
  DicomWriter mono;
  mono.image(2, 2, "MONOCHROME2", 1, 16, 16, false);
  mono.str(0x0028, 0x0008, "IS", "2");
  mono.element(0x7FE0, 0x0010, "OW", le16({0, 100, 200, 300, 400, 500, 600, 700}));
  const std::string monoPath = writeTemp("mono16.dcm", dicomFile(kExplicitLE, mono.out));

  // Implicit VR, 8-bit MONOCHROME1 with a sequence to skip, rescale 2x - 10
  // and window 100/101: 40 and 160 clip to the window ends.
  DicomWriter windowed;
  windowed.explicitVr = false;
  windowed.element(0x0008, 0x1140, "SQ", {});  // empty defined-length sequence
  windowed.image(1, 3, "MONOCHROME1", 1, 8, 8, false);
  windowed.str(0x0028, 0x1050, "DS", "100\\50");
  windowed.str(0x0028, 0x1051, "DS", "101");
  windowed.str(0x0028, 0x1052, "DS", "-10");
  windowed.str(0x0028, 0x1053, "DS", "2");
  windowed.element(0x7FE0, 0x0010, "OW", {25, 55, 85, 0});
  const std::string windowedPath =
      writeTemp("windowed.dcm", dicomFile("1.2.840.10008.1.2", windowed.out));

  // Explicit VR big endian, signed 12 bits in 16: -2048, 0, 2047.
  DicomWriter be;
  be.bigEndian = true;
  be.image(1, 3, "MONOCHROME2", 1, 16, 12, true);
  be.element(0x7FE0, 0x0010, "OW", {0x08, 0x00, 0x00, 0x00, 0x07, 0xFF});
  const std::string bePath = writeTemp("be12.dcm", dicomFile("1.2.840.10008.1.2.2", be.out));

  // RGB, colour-by-plane, one 2x1 frame: red then blue.
  DicomWriter rgb;
  rgb.image(1, 2, "RGB", 3, 8, 8, false);
  rgb.us(0x0028, 0x0006, 1);
  rgb.element(0x7FE0, 0x0010, "OB", {255, 0, 0, 0, 0, 255});
  const std::string rgbPath = writeTemp("rgb.dcm", dicomFile(kExplicitLE, rgb.out));

  // RLE Lossless, 16-bit, one 2x2 frame of 258, 513, 513, 513: a high-byte
  // segment (a literal run: 1, then a replicate run of three 2s) and a
  // low-byte segment (a literal run of 2, 1, 1, 1).
  DicomWriter rle;
  rle.image(2, 2, "MONOCHROME2", 1, 16, 16, false);
  std::vector<std::uint8_t> frame(64, 0);
  put32(frame, 0, 2);
  put32(frame, 4, 64);
  put32(frame, 8, 68);
  frame.insert(frame.end(), {0, 1, 0xFE, 2});        // high bytes 1 2 2 2
  frame.insert(frame.end(), {3, 2, 1, 1, 1});        // low bytes 2 1 1 1
  frame.push_back(0);                                 // even length
  DicomWriter items;
  items.element(0xFFFE, 0xE000, "", {});        // empty Basic Offset Table
  items.element(0xFFFE, 0xE000, "", frame);     // the frame
  items.element(0xFFFE, 0xE0DD, "", {});        // sequence delimiter
  rle.u16(0x7FE0);
  rle.u16(0x0010);
  rle.out.insert(rle.out.end(), {'O', 'B', 0, 0, 0xFF, 0xFF, 0xFF, 0xFF});
  rle.out.insert(rle.out.end(), items.out.begin(), items.out.end());
  const std::string rlePath = writeTemp("rle.dcm", dicomFile("1.2.840.10008.1.2.5", rle.out));

  // Deflated explicit VR little endian: the 8-bit dataset in one stored block.
  DicomWriter plain;
  plain.image(1, 2, "MONOCHROME2", 1, 8, 8, false);
  plain.element(0x7FE0, 0x0010, "OB", {0, 255});
  std::vector<std::uint8_t> deflated = {0x01, std::uint8_t(plain.out.size()),
                                        std::uint8_t(plain.out.size() >> 8),
                                        std::uint8_t(~plain.out.size()),
                                        std::uint8_t(~plain.out.size() >> 8)};
  deflated.insert(deflated.end(), plain.out.begin(), plain.out.end());
  const std::string deflatedPath =
      writeTemp("deflated.dcm", dicomFile("1.2.840.10008.1.2.1.99", deflated));

  const std::string jpegPath =
      writeTemp("jpeg.dcm", dicomFile("1.2.840.10008.1.2.4.50", plain.out));
  auto truncated = plain;
  truncated.out.resize(truncated.out.size() - 1);
  const std::string truncatedPath = writeTemp("truncated.dcm", dicomFile(kExplicitLE, truncated.out));
  DicomWriter huge;
  huge.image(4096, 4096, "MONOCHROME2", 1, 8, 8, false);
  huge.str(0x0028, 0x0008, "IS", "4096");
  huge.element(0x7FE0, 0x0010, "OB", {0, 0});
  const std::string hugePath = writeTemp("huge.dcm", dicomFile(kExplicitLE, huge.out));

  for (const TextureResolver& r : {makeStbTextureResolver(), makeWuffsTextureResolver()}) {
    const TexturePixelResult m = r(monoPath);
    REQUIRE((m.ready()));
    CHECK((m.pixels->width == 2 && m.pixels->height == 2 && m.pixels->depth == 2));
    CHECK((m.pixels->components == 1));
    CHECK((texel(*m.pixels, 0, 0, 1) == std::vector<int>{0, 0, 0, 255}));
    CHECK((texel(*m.pixels, 0, 1, 0) == std::vector<int>{109, 109, 109, 255}));
    CHECK((texel(*m.pixels, 1, 1, 0) == std::vector<int>{255, 255, 255, 255}));

    const TexturePixelResult w = r(windowedPath);
    REQUIRE((w.ready()));
    // 2*25-10 = 40 -> below the window -> 0, inverted 255; 100 -> 129,
    // inverted 126; 160 -> above the window -> 255, inverted 0.
    CHECK((texel(*w.pixels, 0, 0, 0)[0] == 255));
    CHECK((texel(*w.pixels, 0, 1, 0)[0] == 126));
    CHECK((texel(*w.pixels, 0, 2, 0)[0] == 0));

    const TexturePixelResult b = r(bePath);
    REQUIRE((b.ready()));
    CHECK((texel(*b.pixels, 0, 0, 0)[0] == 0));
    CHECK((texel(*b.pixels, 0, 1, 0)[0] == 128));
    CHECK((texel(*b.pixels, 0, 2, 0)[0] == 255));

    const TexturePixelResult c = r(rgbPath);
    REQUIRE((c.ready()));
    CHECK((c.pixels->components == 3));
    CHECK((texel(*c.pixels, 0, 0, 0) == std::vector<int>{255, 0, 0, 255}));
    CHECK((texel(*c.pixels, 0, 1, 0) == std::vector<int>{0, 0, 255, 255}));

    const TexturePixelResult l = r(rlePath);
    REQUIRE((l.ready()));
    CHECK((texel(*l.pixels, 0, 0, 1)[0] == 0));    // 258, top row
    CHECK((texel(*l.pixels, 0, 1, 1)[0] == 255));  // 513
    CHECK((texel(*l.pixels, 0, 1, 0)[0] == 255));

    const TexturePixelResult d = r(deflatedPath);
    REQUIRE((d.ready()));
    CHECK((texel(*d.pixels, 0, 0, 0)[0] == 0));
    CHECK((texel(*d.pixels, 0, 1, 0)[0] == 255));

    CHECK((r(jpegPath).failed()));
    CHECK((r(truncatedPath).failed()));
    CHECK((r(hugePath).failed()));
  }
}

TEST_CASE("texture_volume_vol") {
  // 8-bit little endian, 2x2x2, values 0..7 x 30 in x-fastest order.
  auto u8 = bytesOf("a comment\n2 2 2\n1.0 1.0 1.0\n0 0 0\n8 1\n");
  for (int i = 0; i < 8; ++i) u8.push_back(static_cast<std::uint8_t>(i * 30));
  const std::string u8Path = writeTemp("u8.vol", u8);

  // Signed shorts, big endian: -100, 0, 100 -> 0, 128, 255.
  auto s16 = bytesOf("shorts\n3 1 1\n1 1 1\n-1.5 0 2\n16 0\n");
  s16.insert(s16.end(), {0xFF, 0x9C, 0x00, 0x00, 0x00, 0x64});
  const std::string s16Path = writeTemp("s16.vol", s16);

  // Signed ints, little endian: 5, -5.
  auto s32 = bytesOf("\n2 1 1\n1 1 1\n0 0 0\n32 1\n");
  s32.insert(s32.end(), {5, 0, 0, 0, 0xFB, 0xFF, 0xFF, 0xFF});
  const std::string s32Path = writeTemp("s32.vol", s32);

  // One bit per cell, most significant first: 1 0 1 1.
  auto bits = bytesOf("bits\n4 1 1\n1 1 1\n0 0 0\n1 0\n");
  bits.push_back(0xB0);
  const std::string bitsPath = writeTemp("bits.vol", bits);

  // Nibbles: 0x0, 0xF, 0x5.
  auto nibbles = bytesOf("nibbles\n3 1 1\n1 1 1\n0 0 0\n4 1\n");
  nibbles.insert(nibbles.end(), {0x0F, 0x50});
  const std::string nibblesPath = writeTemp("nibbles.vol", nibbles);

  // Not .vol: a short data block, a zero size, an unknown type, and a PGM.
  auto shortData = bytesOf("c\n2 2 2\n1 1 1\n0 0 0\n8 1\n");
  shortData.insert(shortData.end(), 7, 0);
  const std::string shortPath = writeTemp("short.vol", shortData);
  auto zero = bytesOf("c\n2 0 2\n1 1 1\n0 0 0\n8 1\n");
  zero.insert(zero.end(), 8, 0);
  const std::string zeroPath = writeTemp("zero.vol", zero);
  auto badType = bytesOf("c\n1 1 1\n1 1 1\n0 0 0\n12 1\n");
  badType.insert(badType.end(), 4, 0);
  const std::string badTypePath = writeTemp("badtype.vol", badType);
  // A bit depth past int's range was cast before it was checked (UBSan).
  auto hugeType = bytesOf("c\n1 1 1\n1 1 1\n0 0 0\n1e112 1\n");
  hugeType.insert(hugeType.end(), 4, 0);
  const std::string hugeTypePath = writeTemp("hugetype.vol", hugeType);

  for (const TextureResolver& r : {makeStbTextureResolver(), makeWuffsTextureResolver()}) {
    const TexturePixelResult a = r(u8Path);
    REQUIRE((a.ready()));
    CHECK((a.pixels->width == 2 && a.pixels->height == 2 && a.pixels->depth == 2));
    CHECK((a.pixels->components == 1));
    CHECK((texel(*a.pixels, 0, 1, 0) == std::vector<int>{30, 30, 30, 255}));
    CHECK((texel(*a.pixels, 1, 0, 1) == std::vector<int>{180, 180, 180, 255}));

    const TexturePixelResult s = r(s16Path);
    REQUIRE((s.ready()));
    CHECK((texel(*s.pixels, 0, 0, 0)[0] == 0));
    CHECK((texel(*s.pixels, 0, 1, 0)[0] == 128));
    CHECK((texel(*s.pixels, 0, 2, 0)[0] == 255));

    const TexturePixelResult i = r(s32Path);
    REQUIRE((i.ready()));
    CHECK((texel(*i.pixels, 0, 0, 0)[0] == 255));
    CHECK((texel(*i.pixels, 0, 1, 0)[0] == 0));

    const TexturePixelResult b = r(bitsPath);
    REQUIRE((b.ready()));
    CHECK((texel(*b.pixels, 0, 0, 0)[0] == 255));
    CHECK((texel(*b.pixels, 0, 1, 0)[0] == 0));
    CHECK((texel(*b.pixels, 0, 3, 0)[0] == 255));

    const TexturePixelResult n = r(nibblesPath);
    REQUIRE((n.ready()));
    CHECK((texel(*n.pixels, 0, 0, 0)[0] == 0));
    CHECK((texel(*n.pixels, 0, 1, 0)[0] == 255));
    CHECK((texel(*n.pixels, 0, 2, 0)[0] == 85));

    CHECK((r(shortPath).failed()));
    CHECK((r(zeroPath).failed()));
    CHECK((r(badTypePath).failed()));
    CHECK((r(hugeTypePath).failed()));
  }
}

#ifdef X3D_CPP_BUILD_KTX2
TEST_CASE("KTX2 level zero matches the Car Concept PNG textures") {
  using namespace x3d::runtime::io::ktx2;
  const auto route = makeMultiFormatTextureResolver({{ImageFormat::Ktx2, makeKtx2TextureResolver()}});
  for (const char *name : {"Dot_C", "Hex_N", "Hex_N_raw"}) {
    CAPTURE(name);
    const bool etc1s = std::string(name) == "Dot_C";
    const auto reference = makeStbTextureResolver()(fx(etc1s ? "ktx2/Dot_C.png" : "ktx2/Hex_N.png"));
    REQUIRE(reference.ready());
    const std::string path = fx("ktx2/") + std::string(name) + ".ktx2";
    const auto result = route(path);
    REQUIRE(result.ready());
    REQUIRE(result.pixels->width == reference.pixels->width);
    REQUIRE(result.pixels->height == reference.pixels->height);
    REQUIRE(result.pixels->rgba.size() == reference.pixels->rgba.size());
    REQUIRE(result.pixels->components == 3);
    std::uint64_t totalError = 0;
    int peakError = 0, alphaError = 0;
    for (std::size_t i = 0; i < result.pixels->rgba.size(); ++i) {
      const int error = std::abs(int(result.pixels->rgba[i]) - int(reference.pixels->rgba[i]));
      if (i % 4 == 3) alphaError = std::max(alphaError, error);
      else {
        totalError += error;
        peakError = std::max(peakError, error);
      }
    }
    const double meanError = double(totalError) / (3 * result.pixels->width * result.pixels->height);
    CHECK(alphaError == 0);
    CHECK(meanError <= (etc1s ? 5.0 : 3.0));
    CHECK(peakError <= (etc1s ? 64 : 32));
    for (const auto &resolver : {makeStbTextureResolver(), makeWuffsTextureResolver()}) {
      const auto decoded = resolver(path);
      REQUIRE(decoded.ready());
      CHECK(decoded.pixels->rgba == result.pixels->rgba);
    }
  }
  const auto raw = readBytes(fx("ktx2/Hex_N_raw.ktx2"));
  // A complete, aligned KTX2 file can start anywhere in a host's buffer.
  std::vector<std::uint8_t> storage{0};
  storage.insert(storage.end(), raw.begin(), raw.end());
  const auto subspan = decodeKtx2(std::span(storage).subspan(1));
  REQUIRE(subspan.ready());
  CHECK(subspan.pixels->rgba == makeKtx2TextureResolver()(fx("ktx2/Hex_N.ktx2")).pixels->rgba);
}

TEST_CASE("KTX2 file input limit applies before a mixed resolver reads the payload") {
  using x3d::runtime::io::detail::readFile;
  std::vector<std::uint8_t> bytes;
  CHECK_FALSE(readFile(fx("ktx2/Dot_C.ktx2"), bytes, 32, kKtx2Magic));
  CHECK(bytes.capacity() == 0);
  CHECK(readFile(fx("ktx2/Dot_C.png"), bytes, 32, kKtx2Magic));
  CHECK(bytes == readBytes(fx("ktx2/Dot_C.png")));
}

TEST_CASE("KTX2 rejects invalid dimensions, counts, ranges and compressed payloads") {
  using x3d::runtime::io::ktx2::decodeKtx2;
  auto bytes = readBytes(fx("ktx2/Hex_N.ktx2"));
  REQUIRE(decodeKtx2(bytes).ready());
  SUBCASE("width over the side cap") { put32(bytes, 20, 16385); }
  SUBCASE("RGBA output over the byte budget") { put32(bytes, 20, 16384); put32(bytes, 24, 16384); }
  SUBCASE("zero height") { put32(bytes, 24, 0); }
  SUBCASE("non-2D") { put32(bytes, 28, 16); }
  SUBCASE("array layers") { put32(bytes, 32, 0xffffffff); }
  SUBCASE("cube faces") { put32(bytes, 36, 6); }
  SUBCASE("excess levels") { put32(bytes, 40, 8); }
  SUBCASE("large metadata") { put32(bytes, 60, 0xffffffff); }
  SUBCASE("64-bit level offset") { put32(bytes, 84, 0xffffffff); }
  SUBCASE("length past end") { put32(bytes, 88, 0xffffffff); }
  SUBCASE("forged zstd output size") { put32(bytes, 96, 256u << 20); }
  SUBCASE("discarded mip's zstd size") { put32(bytes, 96 + 24, 0xffffffff); }
  SUBCASE("truncated zstd frame") { bytes.pop_back(); put32(bytes, 88, 1761); }
  SUBCASE("truncated header") { bytes.resize(79); }
  SUBCASE("ETC1S global data past end") {
    bytes = readBytes(fx("ktx2/Dot_C.ktx2"));
    put32(bytes, 76, 1);
  }
  SUBCASE("ETC1S slice past its mip") {
    bytes = readBytes(fx("ktx2/Dot_C.ktx2"));
    put32(bytes, 376 + 20 + 8, 0xffffffff);
  }
  CHECK(decodeKtx2(bytes).failed());
}
#endif
