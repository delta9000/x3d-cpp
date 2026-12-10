// texture_3d_test.cpp — §33 Texturing3D sampled by the CPU reference host.
//
// An unlit 4 x 4 quad at z = 0 faces a camera on +Z. Its 3D texture is
// 2 x 1 x 2: slice 0 red | green, slice 1 blue | yellow. Pixels over
// s = 0.25 and s = 0.75 (the texel centres) name the texel sampled.
//   * PixelTexture3D with the §33.2.4 default coordinates: the flat quad has
//     no depth, so r = 0 (slice 0).
//   * TextureCoordinate3D r = 1 selects slice 1.
//   * TextureTransform3D translation s + 0.5 with repeatS swaps the halves.
//   * ComposedTexture3D stacks two PixelTexture slices.
//   * ImageTexture3D decodes an NRRD file (x3d_stb) to the same volume.
//   * On a quad leaning from z = +1 (bottom) to -1 (top), the default R at
//     y = 0 is 0.5, blending both slices; as a later MultiTexture stage the
//     3D texture takes the 2D default coordinates instead, r = 0 (§33.2.4).
#include "RuntimeSession.hpp"
#include "StbTextureResolver.hpp"
#include "Validate.hpp"
#include "X3DParse.hpp"
#include "cpuraster/SceneRender.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using namespace x3d::cpuraster;
namespace rt = x3d::runtime;
namespace g = x3d::cpuraster::glsl;

static int failures = 0;
#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);     \
      ++failures;                                                              \
    }                                                                          \
  } while (0)

static const char *kPixel3D =
    "<PixelTexture3D repeatS='true' image='3 2 1 2 0xFF0000 0x00FF00 0x0000FF 0xFFFF00'/>";

static Framebuffer render(const std::string &appearance, const std::string &texCoord = "",
                          const std::string &points = "-2 -2 0, 2 -2 0, 2 2 0, -2 2 0") {
  const std::string scene =
      "<X3D profile='Full' version='4.0'><Scene>"
      "<Viewpoint position='0 0 10'/><NavigationInfo headlight='false'/>"
      "<Shape><Appearance>" + appearance + "</Appearance>"
      "<IndexedFaceSet coordIndex='0 1 2 3 -1'>"
      "<Coordinate point='" + points + "'/>" + texCoord +
      "</IndexedFaceSet></Shape></Scene></X3D>";
  rt::SessionOptions options;
  options.textureResolver = x3d::runtime::io::stb::makeStbTextureResolver();
  auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(scene), options);
  session->fullSnapshot();
  RenderOptions opt;
  opt.width = opt.height = 128;
  return renderScene(session->context(), session->extractor(), opt);
}

// The texel colour nearest a pixel ("?" when none is close).
static char texel(const Framebuffer &fb, int x, int y) {
  const g::vec3 c = fb.colorAt(x, y).xyz();
  struct { char name; g::vec3 rgb; } texels[] = {
      {'r', {1, 0, 0}}, {'g', {0, 1, 0}}, {'b', {0, 0, 1}}, {'y', {1, 1, 0}}};
  for (const auto &t : texels) {
    const g::vec3 d = c - t.rgb;
    if (g::dot(d, d) < 0.02f) return t.name;
  }
  std::fprintf(stderr, "  pixel (%d,%d) = %.2f %.2f %.2f\n", x, y, c.x, c.y, c.z);
  return '?';
}

static void medicalPixelTextureCapacity() {
  constexpr std::size_t dimension = 256;
  constexpr std::size_t texels = dimension * dimension * dimension;
  std::string scene =
      "<X3D profile='MedicalInterchange' version='4.0'><Scene>"
      "<Shape><Appearance><PixelTexture3D image='4 256 256 256";
  scene.reserve(scene.size() + 2 * texels + 256);
  for (std::size_t i = 0; i + 1 < texels; ++i) scene += " 0";
  scene += " 0xff0000ff'/></Appearance><Box/></Shape></Scene></X3D>";
  auto doc = x3d::codec::parseDocument(scene);
  CHECK(rt::validate(doc).valid());
  auto session = rt::RuntimeSession::create(std::move(doc));
  const auto snapshot = session->fullSnapshot();
  CHECK(snapshot.added.size() == 1);
  if (snapshot.added.size() != 1) return;
  const auto &textures = session->extractor().item(snapshot.added.front()).material.textures;
  CHECK(textures.size() == 1);
  if (textures.size() != 1) return;
  const auto &ref = textures.front();
  CHECK(ref.tex3d.width == dimension && ref.tex3d.height == dimension && ref.tex3d.depth == dimension);
  CHECK(ref.tex3d.texels.size() == texels * 4);
  const auto texture = Texture::fromVolumeRef(ref, false);
  CHECK(texture.isVolume());
  const float first = 0.5f / dimension, last = 1.0f - first;
  const auto clear = texture.sample3D({first, first, first});
  const auto opaque = texture.sample3D({last, last, last});
  CHECK(clear.w < 0.01f);
  CHECK(opaque.x > 0.99f && opaque.y < 0.01f && opaque.z < 0.01f && opaque.w > 0.99f);
}

int main() {
  // x = -1 and +1 (s = 0.25, 0.75) seen from 10 away with fieldOfView pi/4.
  const int left = 48, right = 80, mid = 64;
  {
    auto fb = render(kPixel3D);
    CHECK(texel(fb, left, mid) == 'r');
    CHECK(texel(fb, right, mid) == 'g');
  }
  {
    auto fb = render(kPixel3D, "<TextureCoordinate3D point='0 0 1, 1 0 1, 1 1 1, 0 1 1'/>");
    CHECK(texel(fb, left, mid) == 'b');
    CHECK(texel(fb, right, mid) == 'y');
  }
  {
    auto fb = render(std::string(kPixel3D) + "<TextureTransform3D translation='0.5 0 0'/>");
    CHECK(texel(fb, left, mid) == 'g');
    CHECK(texel(fb, right, mid) == 'r');
  }
  {
    // (0.125, 0.25, 0.25) maps to (-0.125, 0.875, 0.25) in the
    // translation, rotation, scale order. Scaling first would wrap T
    // to 0.25 and select the red texel.
    auto fb = render(
        "<PixelTexture3D image='3 1 2 1 0xFF0000 0x0000FF'>"
        "<TextureProperties boundaryModeS='CLAMP_TO_EDGE' boundaryModeT='REPEAT'"
        " magnificationFilter='NEAREST_PIXEL'/></PixelTexture3D>"
        "<TextureTransform3D translation='0.125 -0.125 0' center='0.125 -0.125 0'"
        " rotation='0 0 1 1.57079632679' scale='3 2 1'/>",
        "<TextureCoordinate3D point='0.125 0.25 0.25, 0.125 0.25 0.25,"
        " 0.125 0.25 0.25, 0.125 0.25 0.25'/>");
    CHECK(texel(fb, mid, mid) == 'b');
  }
  {
    auto fb = render("<ComposedTexture3D>"
                     "<PixelTexture image='2 1 3 0x0000FF 0xFFFF00'/>"
                     "<PixelTexture image='2 1 3 0xFF0000 0x00FF00'/>"
                     "</ComposedTexture3D>");
    CHECK(texel(fb, left, mid) == 'b');
    CHECK(texel(fb, right, mid) == 'y');
  }
  {
    // The first stage uses slice zero. The second and third stages use
    // slice one, including the repeated final coordinate set.
    const std::string coords =
        "<MultiTextureCoordinate>"
        "<TextureCoordinate point='0.5 0.5, 0.5 0.5, 0.5 0.5, 0.5 0.5'/>"
        "<TextureCoordinate4D point='1 1 2 2, 1 1 2 2, 1 1 2 2, 1 1 2 2'/>"
        "</MultiTextureCoordinate>";
    const auto fb = render(
        "<MultiTexture mode='\"REPLACE\" \"MODULATE\" \"MODULATE\"'>"
        "<PixelTexture3D image='3 1 1 2 0xffffff 0x000000'/>"
        "<PixelTexture3D image='3 1 1 2 0xff0000 0x00ff00'/>"
        "<PixelTexture3D image='3 1 1 2 0x000000 0xffffff'/>"
        "</MultiTexture>", coords);
    CHECK(texel(fb, mid, mid) == 'g');
  }
  {
    // §33.4.6 leaves this combination implementation-dependent. A
    // TextureTransform3D leaves ordinary 2D sampling unchanged here.
    const auto fb = render(
        "<PixelTexture image='2 1 3 0xff0000 0x00ff00'/>"
        "<TextureTransform3D translation='0.5 0 0'/>",
        "<TextureCoordinate point='0.25 0, 0.25 0, 0.25 0, 0.25 0'/>");
    CHECK(texel(fb, mid, mid) == 'r');
  }
  {
    // The 2D stage selects white after translating S. The volume stage
    // selects green after translating R.
    const auto fb = render(
        "<MultiTexture mode='\"REPLACE\" \"MODULATE\"'>"
        "<PixelTexture image='2 1 3 0xff0000 0xffffff'/>"
        "<PixelTexture3D image='3 1 1 2 0xff0000 0x00ff00'/>"
        "</MultiTexture>"
        "<MultiTextureTransform>"
        "<TextureTransform translation='0.5 0'/>"
        "<TextureTransform3D translation='0 0 0.75'/>"
        "</MultiTextureTransform>",
        "<MultiTextureCoordinate>"
        "<TextureCoordinate point='0.25 0, 0.25 0, 0.25 0, 0.25 0'/>"
        "<TextureCoordinate3D point='0 0 0, 0 0 0, 0 0 0, 0 0 0'/>"
        "</MultiTextureCoordinate>");
    CHECK(texel(fb, mid, mid) == 'g');
  }
  {
    // S, T and R select distinct colours in a 2x2x2 volume.
    const std::string voxels =
        "<PixelTexture3D image='3 2 2 2 0xFF0000 0x00FF00 0x0000FF 0x000000 "
        "0xFFFF00 0x000000 0x000000 0x000000'/>";
    auto at = [&](const std::string &point) {
      return texel(render(voxels, "<TextureCoordinate3D point='" +
          point + ", " + point + ", " + point + ", " + point + "'/>"), mid, mid);
    };
    CHECK(at("0.25 0.25 0.25") == 'r');
    CHECK(at("0.75 0.25 0.25") == 'g');
    CHECK(at("0.25 0.75 0.25") == 'b');
    CHECK(at("0.25 0.25 0.75") == 'y');
  }
  {
    const auto slices = [](const std::string &repeat) {
      return "<ComposedTexture3D repeatS='" + repeat + "'>"
             "<PixelTexture repeatS='true' image='2 1 3 0xFF0000 0x00FF00'/>"
             "<PixelTexture repeatS='false' image='2 1 3 0xFF0000 0x00FF00'/>"
             "</ComposedTexture3D>";
    };
    for (const std::string r : {"0.25", "0.75"}) {
      const std::string point = "1.25 0.5 " + r;
      const std::string coords = "<TextureCoordinate3D point='" + point + ", " +
          point + ", " + point + ", " + point + "'/>";
      CHECK(texel(render(slices("false"), coords), mid, mid) == 'g');
      CHECK(texel(render(slices("true"), coords), mid, mid) == 'r');
    }
  }
  {
    const auto path = std::filesystem::temp_directory_path() / "x3d_texture_3d_test.nrrd";
    std::ofstream(path) << "NRRD0004\ntype: uchar\ndimension: 4\nsizes: 3 2 1 2\n"
                           "kinds: RGB-color domain domain domain\nencoding: ascii\n\n"
                           "255 0 0  0 255 0  0 0 255  255 255 0\n";
    auto fb = render("<ImageTexture3D url='\"" + path.string() + "\"'/>");
    CHECK(texel(fb, left, mid) == 'r');
    CHECK(texel(fb, right, mid) == 'g');
    std::filesystem::remove(path);
  }
  {
    const std::string leaning = "-2 -2 1, 2 -2 1, 2 2 -1, -2 2 -1";
    auto fb = render(kPixel3D, "", leaning);
    const g::vec3 c = fb.colorAt(left, mid).xyz();
    CHECK(c.x > 0.3f && c.z > 0.3f && std::fabs(c.x - c.z) < 0.05f && c.y < 0.05f);
    auto multi = render(std::string("<MultiTexture mode='\"MODULATE\" \"MODULATE\"'>"
                                    "<PixelTexture image='1 1 1 0xFF'/>") +
                            kPixel3D + "</MultiTexture>",
                        "", leaning);
    CHECK(texel(multi, left, mid) == 'r');
    CHECK(texel(multi, right, mid) == 'g');
  }
  {
    // The later volume stage uses the geometry's default UVs. The first
    // stage's 2D transform belongs to its white texture.
    const auto fb = render(
        std::string("<MultiTexture mode='\"REPLACE\" \"MODULATE\"'>"
                    "<PixelTexture image='1 1 3 0xffffff'/>") +
        kPixel3D + "</MultiTexture>"
        "<MultiTextureTransform>"
        "<TextureTransform translation='0.5 0'/>"
        "<TextureTransform3D/>"
        "</MultiTextureTransform>",
        "", "-2 -2 1, 2 -2 1, 2 2 -1, -2 2 -1");
    CHECK(texel(fb, left, mid) == 'r');
    CHECK(texel(fb, right, mid) == 'g');
  }
  {
    // Material mapping can select a later 2D coordinate stream even when
    // the geometry has no authored R values. The volume uses R = 0.
    const auto fb = render(
        std::string("<UnlitMaterial emissiveTextureMapping='later'>") +
        kPixel3D + "</UnlitMaterial>",
        "<MultiTextureCoordinate>"
        "<TextureCoordinate mapping='first' point='0.25 0, 0.25 0, 0.25 0, 0.25 0'/>"
        "<TextureCoordinate mapping='later' point='0.75 0, 0.75 0, 0.75 0, 0.75 0'/>"
        "</MultiTextureCoordinate>");
    CHECK(texel(fb, mid, mid) == 'g');
  }
  medicalPixelTextureCapacity();
  if (failures) std::fprintf(stderr, "%d failure(s)\n", failures);
  else std::printf("texture_3d_test: OK\n");
  return failures ? 1 : 0;
}
