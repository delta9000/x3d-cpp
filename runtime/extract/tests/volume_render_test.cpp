// volume_render_test.cpp — X3D §41 volume rendering: volume data nodes are
// box placements carrying a VolumeDesc (data, textures, style tree), and the
// reference evaluator (VolumeTrace.hpp) follows the §41 style equations.
#include "RenderItem.hpp"
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <any>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
#include <string>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using x3d::core::SFColorRGBA;
using x3d::core::SFVec3f;

namespace {

std::unique_ptr<RuntimeSession> session(const std::string &body) {
  auto s = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>"));
  s->fullSnapshot();
  return s;
}

const RenderItem *volumeItem(RuntimeSession &s) {
  for (RenderItemId id = 0; id < s.extractor().itemCount(); ++id)
    if (s.extractor().item(id).volume) return &s.extractor().item(id);
  return nullptr;
}

// Trace the session's volume along -Z through (x, y).
SFColorRGBA traceDown(RuntimeSession &s, float x = 0, float y = 0, const VolumeTraceOptions &opt = {}) {
  const RenderItem *item = volumeItem(s);
  REQUIRE(item != nullptr);
  const PreparedVolume prep = prepareVolume(*item->volume);
  return traceVolume(prep, {x, y, 5}, {0, 0, -1}, opt);
}

// A one-voxel volume of luminance `l` (0-255) with the given style XML.
std::string oneVoxel(int l, const std::string &style, const std::string &extra = "") {
  return "<VolumeData dimensions='1 1 1' " + extra + ">"
         "<PixelTexture3D containerField='voxels' image='1 1 1 1 " + std::to_string(l) + "'/>" +
         style + "</VolumeData>";
}

// A 1x1x1 normal texture (RGB = normal * 0.5 + 0.5).
std::string normals(int r, int g, int b) {
  return "<PixelTexture3D containerField='surfaceNormals' image='3 1 1 1 0x" +
         [&] {
           char buf[8];
           std::snprintf(buf, sizeof buf, "%02X%02X%02X", r, g, b);
           return std::string(buf);
         }() +
         "'/>";
}

LightDesc lightFromPlusZ() {
  LightDesc L;
  L.type = LightDesc::Type::Directional;
  L.worldDirection = {0, 0, -1};
  return L;
}

} // namespace

TEST_CASE("Volume: a VolumeData placement is its dimensions' box with a VolumeDesc") {
  auto s = session(R"(
    <Transform translation='0 0 -4'>
      <VolumeData DEF='V' dimensions='2 4 6'>
        <PixelTexture3D containerField='voxels' image='1 2 2 2 0 64 128 255 0 64 128 255'/>
        <ComposedVolumeStyle containerField='renderStyle'>
          <OpacityMapVolumeStyle>
            <PixelTexture containerField='transferFunction' image='2 1 4 0x00000000 0xFF00FFFF'/>
          </OpacityMapVolumeStyle>
          <EdgeEnhancementVolumeStyle edgeColor='1 0 0 1' gradientThreshold='0.2'/>
        </ComposedVolumeStyle>
      </VolumeData>
    </Transform>)");
  const RenderItem *item = volumeItem(*s);
  REQUIRE(item != nullptr);
  CHECK(item->geometry.node == s->scene().resolve("V").get());
  CHECK(item->worldTransform.m[14] == doctest::Approx(-4.0f));
  float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
  for (const SFVec3f &p : item->mesh->positions) {
    lo[0] = std::min(lo[0], p.x); hi[0] = std::max(hi[0], p.x);
    lo[1] = std::min(lo[1], p.y); hi[1] = std::max(hi[1], p.y);
    lo[2] = std::min(lo[2], p.z); hi[2] = std::max(hi[2], p.z);
  }
  CHECK(hi[0] - lo[0] == doctest::Approx(2));
  CHECK(hi[1] - lo[1] == doctest::Approx(4));
  CHECK(hi[2] - lo[2] == doctest::Approx(6));

  const VolumeDesc &d = *item->volume;
  CHECK(d.kind == VolumeDesc::Kind::Volume);
  CHECK(d.dimensions.z == doctest::Approx(6));
  REQUIRE(d.styles.size() == 1);
  const VolumeStyle &composed = d.styles[0];
  CHECK(composed.kind == VolumeStyle::Kind::Composed);
  REQUIRE(composed.styles.size() == 2);
  CHECK(composed.styles[0].kind == VolumeStyle::Kind::OpacityMap);
  CHECK(composed.styles[1].edgeColor.r == doctest::Approx(1));
  CHECK(composed.styles[1].gradientThreshold == doctest::Approx(0.2f));
  REQUIRE(d.textures.size() == 2);
  const PreparedVolume prep = prepareVolume(d);
  REQUIRE(prep.ready());
  CHECK(prep.texture(d.voxels)->depth == 2);
  REQUIRE(prep.texture(composed.styles[0].transferFunction) != nullptr);
  CHECK(prep.texture(composed.styles[0].transferFunction)->width == 2);

  // A style field edit refreshes the descriptor; a dimensions edit re-emits
  // the placement with the new box.
  auto &ctx = s->context();
  ctx.postEvent(const_cast<x3d::nodes::X3DNode *>(composed.styles[1].node), "edgeColor", std::any(SFColorRGBA{0, 1, 0, 1}));
  s->tick(0.1);
  RenderDelta delta = s->delta();
  CHECK(delta.updatedMaterial.size() == 1);
  CHECK(volumeItem(*s)->volume->styles[0].styles[1].edgeColor.g == doctest::Approx(1));
  ctx.postEvent(s->scene().resolve("V").get(), "dimensions", std::any(SFVec3f{1, 1, 1}));
  s->tick(0.2);
  delta = s->delta();
  CHECK(delta.added.size() == 1); // the placement is re-emitted
  CHECK(delta.removed.size() == 1);
  CHECK(volumeItem(*s)->volume->dimensions.z == doctest::Approx(1));
}

TEST_CASE("Volume: a NULL renderStyle is the default OpacityMap") {
  auto s = session("<VolumeData><PixelTexture3D containerField='voxels' "
                   "image='1 2 2 4 128 128 128 128 128 128 128 128 128 128 128 128 128 128 128 128'/>"
                   "</VolumeData>");
  const RenderItem *item = volumeItem(*s);
  REQUIRE(item != nullptr);
  REQUIRE(item->volume->styles.size() == 1);
  CHECK(item->volume->styles[0].kind == VolumeStyle::Kind::OpacityMap);
  CHECK(item->volume->styles[0].node == nullptr);
  // Four voxels deep, each of opacity 128/255 from the alpha ramp.
  const SFColorRGBA c = traceDown(*s);
  const float a = 128.0f / 255.0f;
  CHECK(c.a == doctest::Approx(1 - std::pow(1 - a, 4.0f)).epsilon(0.01));
  CHECK(c.r == doctest::Approx(a).epsilon(0.01));
  // Rays that miss the box draw nothing.
  CHECK(traceDown(*s, 2, 0).a == 0);
}

TEST_CASE("Volume: OpacityMap looks the voxel up in its transfer function") {
  // Texel 0 transparent black, texel 1 opaque magenta (RGBA).
  const std::string style = "<OpacityMapVolumeStyle><PixelTexture containerField='transferFunction' "
                            "image='2 1 4 0x00000000 0xFF00FFFF'/></OpacityMapVolumeStyle>";
  auto s = session(oneVoxel(255, style));
  SFColorRGBA c = traceDown(*s);
  CHECK(c.r == doctest::Approx(1));
  CHECK(c.g == doctest::Approx(0));
  CHECK(c.b == doctest::Approx(1));
  CHECK(c.a == doctest::Approx(1));
  auto t = session(oneVoxel(0, style));
  CHECK(traceDown(*t).a == doctest::Approx(0));
}

TEST_CASE("Volume: a disabled VolumeData style contributes no volume colour") {
  auto withoutStyle = session(oneVoxel(255, ""));
  CHECK(traceDown(*withoutStyle).a == doctest::Approx(1));
  auto disabled = session(oneVoxel(255, "<OpacityMapVolumeStyle enabled='false'/>"));
  CHECK(traceDown(*disabled).a == doctest::Approx(0));
}

TEST_CASE("Volume: a luminance texture falls back to the implicit normal") {
  auto s = session(
      "<VolumeData>"
      "<PixelTexture3D containerField='voxels' image='4 1 1 4 255 1426063615 -1442840321 -16776961'/>"
      "<ToneMappedVolumeStyle warmColor='1 0 0 1' coolColor='0 0 1 1'>"
      "<PixelTexture3D containerField='surfaceNormals' image='1 1 1 1 255'/>"
      "</ToneMappedVolumeStyle></VolumeData>");
  VolumeTraceOptions opt;
  LightDesc light;
  light.type = LightDesc::Type::Directional;
  light.worldDirection = {-1, 0, 0};
  opt.lights = {light};
  const SFColorRGBA c = traceDown(*s, 0, 0, opt);
  CHECK(c.r == doctest::Approx(0.5));
  CHECK(c.b == doctest::Approx(0.5));
}

TEST_CASE("Volume: ProjectionVolumeStyle MAX, MIN, AVERAGE and LMIP") {
  // Four slices along z (back to front): 50, 200, 100, 250.
  auto body = [](const std::string &style) {
    return "<VolumeData dimensions='1 1 1'><PixelTexture3D containerField='voxels' "
           "image='1 1 1 4 50 200 100 250'/>" + style + "</VolumeData>";
  };
  auto s = session(body("<ProjectionVolumeStyle type='MAX'/>"));
  CHECK(traceDown(*s).r == doctest::Approx(250 / 255.0).epsilon(0.02));
  CHECK(traceDown(*s).a == doctest::Approx(1));
  s = session(body("<ProjectionVolumeStyle type='MIN'/>"));
  CHECK(traceDown(*s).r == doctest::Approx(50 / 255.0).epsilon(0.02));
  s = session(body("<ProjectionVolumeStyle type='AVERAGE'/>"));
  CHECK(traceDown(*s).r == doctest::Approx(150 / 255.0).epsilon(0.02));
  // LMIP from the front (z = +0.5): 250 is above the threshold and is the
  // first local maximum, so it wins; with the threshold above 250's
  // successor the first local max past 0.3 is still the front voxel.
  s = session(body("<ProjectionVolumeStyle type='MAX' intensityThreshold='0.3'/>"));
  CHECK(traceDown(*s).r == doctest::Approx(250 / 255.0).epsilon(0.02));
}

TEST_CASE("Volume: LMIP stops at the first local maximum above the threshold") {
  // Front to back: 150, 100, 250 (slices back to front 250, 100, 150).
  auto s = session("<VolumeData dimensions='1 1 1'><PixelTexture3D containerField='voxels' "
                   "image='1 1 1 3 250 100 150'/><ProjectionVolumeStyle intensityThreshold='0.5'/>"
                   "</VolumeData>");
  CHECK(traceDown(*s).r == doctest::Approx(150 / 255.0).epsilon(0.02));
  auto g = session("<VolumeData dimensions='1 1 1'><PixelTexture3D containerField='voxels' "
                   "image='1 1 1 3 250 100 150'/><ProjectionVolumeStyle/></VolumeData>");
  CHECK(traceDown(*g).r == doctest::Approx(250 / 255.0).epsilon(0.02));
}

TEST_CASE("Volume: EdgeEnhancement, SilhouetteEnhancement and Cartoon use n.V") {
  // Normal facing the viewer (+Z): edge style leaves the colour, silhouette
  // keeps silhouetteRetainedOpacity.
  auto facing = session(oneVoxel(255, "<EdgeEnhancementVolumeStyle edgeColor='1 0 0 1'>" +
                                          normals(128, 128, 255) + "</EdgeEnhancementVolumeStyle>"));
  SFColorRGBA c = traceDown(*facing);
  CHECK(c.g == doctest::Approx(1).epsilon(0.02));
  // Normal across the view: the edge colour.
  auto edge = session(oneVoxel(255, "<EdgeEnhancementVolumeStyle edgeColor='1 0 0 1'>" +
                                        normals(255, 128, 128) + "</EdgeEnhancementVolumeStyle>"));
  c = traceDown(*edge);
  CHECK(c.r == doctest::Approx(1).epsilon(0.02));
  CHECK(c.g == doctest::Approx(0).epsilon(0.02));

  auto sil = session(oneVoxel(255, "<SilhouetteEnhancementVolumeStyle silhouetteRetainedOpacity='0.25' "
                                   "silhouetteBoundaryOpacity='0.5' silhouetteSharpness='1'>" +
                                       normals(255, 128, 128) + "</SilhouetteEnhancementVolumeStyle>"));
  CHECK(traceDown(*sil).a == doctest::Approx(0.75).epsilon(0.02));

  // Cartoon: facing -> orthogonalColor, across -> parallelColor, back -> not drawn.
  const std::string cartoon = "<CartoonVolumeStyle colorSteps='4' orthogonalColor='0 1 0 1' parallelColor='0 0 1 1'>";
  auto cf = session(oneVoxel(255, cartoon + normals(128, 128, 255) + "</CartoonVolumeStyle>"));
  c = traceDown(*cf);
  CHECK(c.g == doctest::Approx(1).epsilon(0.02));
  CHECK(c.b == doctest::Approx(0).epsilon(0.02));
  auto ca = session(oneVoxel(255, cartoon + normals(255, 128, 128) + "</CartoonVolumeStyle>"));
  c = traceDown(*ca);
  CHECK(c.b == doctest::Approx(1).epsilon(0.02));
  auto cb = session(oneVoxel(255, cartoon + normals(128, 128, 0) + "</CartoonVolumeStyle>"));
  CHECK(traceDown(*cb).a == doctest::Approx(0));
  // An interior interval takes its midpoint angle: n at 30 degrees from V is
  // in the second of four intervals, weight 0.625 toward orthogonalColor.
  // Greys keep the hue, so the value interpolates linearly.
  const std::string grey = "<CartoonVolumeStyle colorSteps='4'>";
  auto ci = session(oneVoxel(255, grey + normals(192, 128, 238) + "</CartoonVolumeStyle>"));
  CHECK(traceDown(*ci).r == doctest::Approx(0.625).epsilon(0.03));
  // The interval's alpha, interpolated linearly, scales the voxel's opacity.
  const std::string fading = "<CartoonVolumeStyle colorSteps='4' orthogonalColor='1 1 1 0.8' parallelColor='0 0 0 0'>";
  auto fa = session(oneVoxel(255, fading + normals(192, 128, 238) + "</CartoonVolumeStyle>"));
  CHECK(traceDown(*fa).a == doctest::Approx(0.5).epsilon(0.02));
  auto fe = session(oneVoxel(255, fading + normals(128, 128, 255) + "</CartoonVolumeStyle>"));
  CHECK(traceDown(*fe).a == doctest::Approx(0.8).epsilon(0.02));
}

TEST_CASE("Volume: Shaded applies the §41.4.10 lighting equation") {
  const std::string mat = "<Material diffuseColor='1 0 0' ambientIntensity='0'/>";
  VolumeTraceOptions opt;
  opt.lights.push_back(lightFromPlusZ());
  auto lit = session(oneVoxel(255, "<ShadedVolumeStyle lighting='true'>" + mat +
                                       normals(128, 128, 255) + "</ShadedVolumeStyle>"));
  SFColorRGBA c = traceDown(*lit, 0, 0, opt);
  CHECK(c.r == doctest::Approx(1).epsilon(0.02));
  CHECK(c.g == doctest::Approx(0).epsilon(0.02));
  // Light grazing the surface: N.L = 0.
  auto graze = session(oneVoxel(255, "<ShadedVolumeStyle lighting='true'>" + mat +
                                         normals(255, 128, 128) + "</ShadedVolumeStyle>"));
  CHECK(traceDown(*graze, 0, 0, opt).r == doctest::Approx(0).epsilon(0.02));
  // lighting FALSE: the material's diffuse colour, opacity times 1 - transparency.
  auto flat = session(oneVoxel(255, "<ShadedVolumeStyle><Material diffuseColor='0 0 1' transparency='0.5'/>"
                                    "</ShadedVolumeStyle>"));
  c = traceDown(*flat);
  CHECK(c.b == doctest::Approx(1).epsilon(0.02));
  CHECK(c.a == doctest::Approx(0.5).epsilon(0.02));
  // No material: the voxel colour is the diffuse colour.
  auto voxel = session(oneVoxel(128, "<ShadedVolumeStyle lighting='true'>" + normals(128, 128, 255) +
                                         "</ShadedVolumeStyle>"));
  CHECK(traceDown(*voxel, 0, 0, opt).r == doctest::Approx(128 / 255.0).epsilon(0.02));
}

TEST_CASE("Volume: Shaded shadows darken voxels behind opaque ones") {
  // A column of four voxels lit from +Z, seen from the side (+X): the back
  // voxels sit in the front voxels' shadow.
  auto body = [](bool shadows) {
    return std::string("<VolumeData dimensions='1 1 1'><PixelTexture3D containerField='voxels' "
                       "image='1 1 1 4 200 200 200 200'/><ShadedVolumeStyle lighting='true' shadows='") +
           (shadows ? "true" : "false") + "'>" + normals(128, 128, 255) + "</ShadedVolumeStyle></VolumeData>";
  };
  VolumeTraceOptions opt;
  opt.lights.push_back(lightFromPlusZ());
  auto lit = session(body(false));
  auto dark = session(body(true));
  const PreparedVolume a = prepareVolume(*volumeItem(*lit)->volume);
  const PreparedVolume b = prepareVolume(*volumeItem(*dark)->volume);
  const SFColorRGBA unshadowed = traceVolume(a, {5, 0, -0.375f}, {-1, 0, 0}, opt);
  const SFColorRGBA shadowed = traceVolume(b, {5, 0, -0.375f}, {-1, 0, 0}, opt);
  CHECK(unshadowed.r > 0.5f);
  CHECK(shadowed.r < unshadowed.r * 0.5f);
}

TEST_CASE("Volume: Shaded shadows without an OpacityMap use the voxels' own alpha") {
  // Opaque black voxels in front hide the light from the back ones.
  auto s = session("<VolumeData dimensions='1 1 1'><PixelTexture3D containerField='voxels' "
                   "image='2 1 1 4 0xFFFF 0x00FF 0x00FF 0x00FF'/>"
                   "<ShadedVolumeStyle lighting='true' shadows='true'>" + normals(128, 128, 255) +
                   "</ShadedVolumeStyle></VolumeData>");
  VolumeTraceOptions opt;
  opt.lights.push_back(lightFromPlusZ());
  const PreparedVolume volume = prepareVolume(*volumeItem(*s)->volume);
  CHECK(traceVolume(volume, {5, 0, -0.375f}, {-1, 0, 0}, opt).r < 0.05f);
}

TEST_CASE("Volume: only a lit ShadedVolumeStyle takes the fog of its equation") {
  VolumeTraceOptions opt;
  opt.fog.color = {0, 0, 1};
  opt.fog.visibilityRange = 10;
  opt.eye = {0, 0, 5}; // the voxel's centre is halfway to the range
  const std::string mat = "<Material diffuseColor='0 0 0' emissiveColor='1 0 0' ambientIntensity='0'/>";
  auto lit = session(oneVoxel(255, "<ShadedVolumeStyle lighting='true'>" + mat +
                                       normals(128, 128, 255) + "</ShadedVolumeStyle>"));
  SFColorRGBA c = traceDown(*lit, 0, 0, opt);
  CHECK(c.r == doctest::Approx(0.5).epsilon(0.02));
  CHECK(c.b == doctest::Approx(0.5).epsilon(0.02));
  opt.fog.fogType = FogDesc::Type::Exponential;
  CHECK(traceDown(*lit, 0, 0, opt).r == doctest::Approx(std::exp(-1.0)).epsilon(0.02));
  auto flat = session(oneVoxel(255, "<ShadedVolumeStyle><Material diffuseColor='1 0 0'/></ShadedVolumeStyle>"));
  CHECK(traceDown(*flat, 0, 0, opt).b == doctest::Approx(0));
}

TEST_CASE("Volume: what a disabled style renders is not drawn, §41.3.3") {
  auto blended = session("<VolumeData dimensions='1 1 1'><PixelTexture3D containerField='voxels' image='1 1 1 1 255'/>"
                         "<BlendedVolumeStyle weightConstant1='1' weightConstant2='1'>"
                         "<PixelTexture3D containerField='voxels' image='3 1 1 1 0x00FF00'/>"
                         "<OpacityMapVolumeStyle enabled='false'/></BlendedVolumeStyle></VolumeData>");
  CHECK(traceDown(*blended).a == doctest::Approx(1));
  auto weight = session("<VolumeData dimensions='1 1 1'><PixelTexture3D containerField='voxels' image='1 1 1 1 255'/>"
                        "<BlendedVolumeStyle weightConstant1='0' weightConstant2='1'>"
                        "<PixelTexture3D containerField='voxels' image='1 1 1 1 255'/>"
                        "<OpacityMapVolumeStyle enabled='false'/></BlendedVolumeStyle></VolumeData>");
  CHECK(traceDown(*weight).a == doctest::Approx(0));
  auto segment = session("<SegmentedVolumeData dimensions='1 1 1'>"
                         "<PixelTexture3D containerField='voxels' image='1 1 1 1 255'/>"
                         "<EdgeEnhancementVolumeStyle enabled='false'/></SegmentedVolumeData>");
  CHECK(traceDown(*segment).a == doctest::Approx(0));
  auto iso = session("<IsoSurfaceVolumeData surfaceValues='0.5'>"
                     "<PixelTexture3D containerField='voxels' image='1 1 1 4 0 85 170 255'/>"
                     "<EdgeEnhancementVolumeStyle enabled='false'/></IsoSurfaceVolumeData>");
  CHECK(traceDown(*iso).a == doctest::Approx(0));
}

TEST_CASE("Volume: ToneMapped blends warm and cool by the light angle") {
  VolumeTraceOptions opt;
  opt.lights.push_back(lightFromPlusZ());
  auto toward = session(oneVoxel(255, "<ToneMappedVolumeStyle>" + normals(128, 128, 255) +
                                          "</ToneMappedVolumeStyle>"));
  SFColorRGBA c = traceDown(*toward, 0, 0, opt);
  CHECK(c.r == doctest::Approx(1).epsilon(0.02)); // warm 1 1 0
  CHECK(c.b == doctest::Approx(0).epsilon(0.02));
  auto away = session(oneVoxel(255, "<ToneMappedVolumeStyle>" + normals(128, 128, 0) +
                                        "</ToneMappedVolumeStyle>"));
  c = traceDown(*away, 0, 0, opt);
  CHECK(c.b == doctest::Approx(1).epsilon(0.02)); // cool 0 0 1
  CHECK(c.a == doctest::Approx(1));               // opacity kept
}

TEST_CASE("Volume: BoundaryEnhancement scales opacity by the local gradient") {
  // Two voxels along x: 0 and 255. The front-to-back ray through the left
  // voxel sees a forward difference of 1, the right voxel none.
  auto s = session("<VolumeData dimensions='2 1 1'><PixelTexture3D containerField='voxels' "
                   "image='1 2 1 1 255 255'/><BoundaryEnhancementVolumeStyle retainedOpacity='0.2' "
                   "boundaryOpacity='0.9' opacityFactor='2'/></VolumeData>");
  // Uniform data: no gradient, Og = Ov * kgc.
  CHECK(traceDown(*s, -0.5f).a == doctest::Approx(0.2).epsilon(0.02));
  auto e = session("<VolumeData dimensions='2 1 1'><PixelTexture3D containerField='voxels' "
                   "image='1 2 1 1 0 255'/><BoundaryEnhancementVolumeStyle retainedOpacity='0.2' "
                   "boundaryOpacity='0.5' opacityFactor='1'/></VolumeData>");
  // Ov is 1 (one-component voxels), |Δf| at the left texel centre is 1.
  CHECK(traceDown(*e, -0.5f).a == doctest::Approx(0.7).epsilon(0.03));
}

// X3D 4.1 §41.4.2 adds surfaceNormals to the style's fields, not to its equation.
TEST_CASE("Volume: BoundaryEnhancement reaches hosts with its surface normals") {
  auto s = session("<VolumeData dimensions='1 1 1'><PixelTexture3D containerField='voxels' image='1 1 1 1 255'/>"
                   "<BoundaryEnhancementVolumeStyle><PixelTexture3D containerField='surfaceNormals' "
                   "image='3 1 1 1 0x8080FF'/></BoundaryEnhancementVolumeStyle></VolumeData>");
  CHECK(volumeItem(*s)->volume->styles.at(0).surfaceNormals >= 0);
}

TEST_CASE("Volume: BlendedVolumeStyle mixes a second volume by its weights") {
  auto s = session("<VolumeData dimensions='1 1 1'><PixelTexture3D containerField='voxels' image='1 1 1 1 255'/>"
                   "<BlendedVolumeStyle><PixelTexture3D containerField='voxels' image='1 1 1 1 0'/>"
                   "</BlendedVolumeStyle></VolumeData>");
  SFColorRGBA c = traceDown(*s);
  CHECK(c.a == doctest::Approx(0.5).epsilon(0.02));
  CHECK(c.r == doctest::Approx(0.5).epsilon(0.02)); // Cv w1 + Cblend w2
  // ONE_MINUS_ALPHA2 with the second volume transparent: full first volume.
  auto w = session("<VolumeData dimensions='1 1 1'><PixelTexture3D containerField='voxels' image='1 1 1 1 255'/>"
                   "<BlendedVolumeStyle weightFunction1='ONE_MINUS_ALPHA2' weightFunction2='ALPHA1'>"
                   "<PixelTexture3D containerField='voxels' image='1 1 1 1 0'/></BlendedVolumeStyle></VolumeData>");
  c = traceDown(*w);
  CHECK(c.a == doctest::Approx(1).epsilon(0.02));
}

TEST_CASE("Volume: a first BlendedVolumeStyle takes its voxels through the default OpacityMap, §41.4.1") {
  // Luminance 51 is 0.2: that is the colour and, by the default ramp, the opacity.
  const std::string second = "<PixelTexture3D containerField='voxels' image='1 1 1 1 255'/>";
  const std::string first = "<BlendedVolumeStyle weightConstant1='1' weightConstant2='0'>" + second + "</BlendedVolumeStyle>";
  CHECK(traceDown(*session(oneVoxel(51, first))).a == doctest::Approx(0.2).epsilon(0.01));
  CHECK(traceDown(*session(oneVoxel(51, "<ComposedVolumeStyle>" + first + "</ComposedVolumeStyle>"))).a ==
        doctest::Approx(0.2).epsilon(0.01));
  // ALPHA1 is that opacity too.
  const SFColorRGBA c = traceDown(*session(oneVoxel(
      51, "<BlendedVolumeStyle weightFunction1='ALPHA1' weightConstant2='0'>" + second + "</BlendedVolumeStyle>")));
  CHECK(c.a == doctest::Approx(0.04).epsilon(0.02));
  CHECK(c.r == doctest::Approx(0.04).epsilon(0.02));
  CHECK(traceDown(*session("<SegmentedVolumeData dimensions='1 1 1'><PixelTexture3D containerField='voxels' "
                           "image='1 1 1 1 51'/>" + first + "</SegmentedVolumeData>")).a ==
        doctest::Approx(0.2).epsilon(0.01));
  // After another style the blend takes that style's result: the voxel's own alpha here.
  CHECK(traceDown(*session(oneVoxel(51, "<ComposedVolumeStyle><ShadedVolumeStyle/>" + first +
                                            "</ComposedVolumeStyle>"))).a == doctest::Approx(1));
  // On an iso-surface Ov is 1 (§41.4.6).
  CHECK(traceDown(*session("<IsoSurfaceVolumeData surfaceValues='0.5'><PixelTexture3D containerField='voxels' "
                           "image='1 1 1 4 0 85 170 255'/>" + first + "</IsoSurfaceVolumeData>")).a ==
        doctest::Approx(1).epsilon(0.01));
}

TEST_CASE("Volume: IsoSurfaceVolumeData draws its iso surfaces opaque") {
  // Values rise along z (back 0 to front 255); the 0.5 surface sits mid-depth.
  const std::string data = "<PixelTexture3D containerField='voxels' image='1 1 1 4 0 85 170 255'/>";
  auto s = session("<IsoSurfaceVolumeData surfaceValues='0.5'>" + data + "</IsoSurfaceVolumeData>");
  const RenderItem *item = volumeItem(*s);
  REQUIRE(item != nullptr);
  CHECK(item->volume->kind == VolumeDesc::Kind::IsoSurface);
  SFColorRGBA c = traceDown(*s);
  CHECK(c.a == doctest::Approx(1));
  CHECK(c.r == doctest::Approx(0.5).epsilon(0.05));
  // surfaceTolerance above the gradient magnitude: no surface.
  auto none = session("<IsoSurfaceVolumeData surfaceValues='0.5' surfaceTolerance='0.9'>" + data +
                      "</IsoSurfaceVolumeData>");
  CHECK(traceDown(*none).a == doctest::Approx(0));
  // A value outside the data range: no surface.
  auto out = session("<IsoSurfaceVolumeData surfaceValues='1.5'>" + data + "</IsoSurfaceVolumeData>");
  CHECK(traceDown(*out).a == doctest::Approx(0));
}

TEST_CASE("Volume: iso values and style selection follow §41.4.7") {
  VolumeDesc d;
  d.kind = VolumeDesc::Kind::IsoSurface;
  d.surfaceValues = {0.5f};
  d.contourStepSize = 0.2f;
  const auto v = d.isoValues();
  REQUIRE(v.size() == 5); // 0.1 0.3 0.5 0.7 0.9
  CHECK(v.front() == doctest::Approx(0.1f));
  CHECK(v.back() == doctest::Approx(0.9f));
  d.styles.resize(3);
  d.styles[0].colorSteps = 10;
  d.styles[1].colorSteps = 11;
  d.styles[2].colorSteps = 12;
  CHECK(d.isoStyleFor(0.5f)->colorSteps == 10); // the authored value: style 0
  CHECK(d.isoStyleFor(v[0])->colorSteps == 11); // then increasing iso order
  CHECK(d.isoStyleFor(v[1])->colorSteps == 12);
  CHECK(d.isoStyleFor(v[4])->colorSteps == 12); // last style reused
  d.surfaceValues = {0.8f, 0.2f};
  CHECK(d.isoValues().front() == doctest::Approx(0.2f));
  CHECK(d.isoStyleFor(0.2f)->colorSteps == 11); // authored order
}

TEST_CASE("Volume: authored iso steps cannot hang or flood isoValues") {
  VolumeDesc d;
  d.kind = VolumeDesc::Kind::IsoSurface;
  d.surfaceValues = {0.5f};
  d.contourStepSize = 1e-9f; // below the ulp of 0.5: accumulation would stall
  REQUIRE(d.isoValues().size() == 1);
  CHECK(d.isoValues()[0] == 0.5f);
  d.surfaceValues = {1e30f};
  d.contourStepSize = 0.25f; // far outside [0, 1]
  const auto far = d.isoValues();
  REQUIRE_FALSE(far.empty());
  CHECK(far.size() <= 2); // at most 0 (1e30 is a multiple of 0.25) and the authored value
  CHECK(far.back() == 1e30f);
  d.surfaceValues = {1.5f};
  d.contourStepSize = 0.25f;
  const auto above = d.isoValues(); // 0 0.25 0.5 0.75 1 and the authored 1.5
  REQUIRE(above.size() == 6);
  CHECK(above.front() == 0.0f);
  CHECK(above.back() == 1.5f);
  d.surfaceValues = {std::numeric_limits<float>::quiet_NaN()};
  CHECK(d.isoValues().empty());
}

TEST_CASE("Volume: SegmentedVolumeData styles and enables segments by id") {
  // Left voxel segment 0, right voxel segment 1.
  auto body = [](const std::string &enabled) {
    return "<SegmentedVolumeData dimensions='2 1 1' segmentEnabled='" + enabled + "'>"
           "<PixelTexture3D containerField='voxels' image='1 2 1 1 255 255'/>"
           "<PixelTexture3D containerField='segmentIdentifiers' image='1 2 1 1 0 1'/>"
           "<OpacityMapVolumeStyle/>"
           "<EdgeEnhancementVolumeStyle edgeColor='1 0 0 1'>" + normals(255, 128, 128) +
           "</EdgeEnhancementVolumeStyle></SegmentedVolumeData>";
  };
  auto s = session(body("true true"));
  REQUIRE(volumeItem(*s)->volume->kind == VolumeDesc::Kind::Segmented);
  SFColorRGBA left = traceDown(*s, -0.5f), right = traceDown(*s, 0.5f);
  CHECK(left.g == doctest::Approx(1).epsilon(0.02)); // OpacityMap: voxel colour
  CHECK(right.r == doctest::Approx(1).epsilon(0.02));
  CHECK(right.g == doctest::Approx(0).epsilon(0.02)); // edge colour
  auto off = session(body("true false"));
  CHECK(traceDown(*off, 0.5f).a == doctest::Approx(0));
  CHECK(traceDown(*off, -0.5f).a > 0.9f);
}

TEST_CASE("Volume: SegmentedVolumeData without render styles draws the default style") {
  // No renderStyle children: every segment takes the default OpacityMap.
  auto s = session("<SegmentedVolumeData dimensions='2 1 1'>"
                   "<PixelTexture3D containerField='voxels' image='1 2 1 1 255 255'/>"
                   "</SegmentedVolumeData>");
  REQUIRE(volumeItem(*s)->volume->kind == VolumeDesc::Kind::Segmented);
  REQUIRE(volumeItem(*s)->volume->styles.empty());
  CHECK(traceDown(*s, -0.5f).a > 0.9f);
}

TEST_CASE("Volume: a volume is pickable against its box") {
  auto s = session("<Transform translation='0 0 -5'><TouchSensor DEF='T'/>"
                   + oneVoxel(255, "") + "</Transform>");
  const auto hit = s->context().pick({{0, 0, 0}, {0, 0, -1}});
  REQUIRE(hit.hit);
  CHECK(hit.distance == doctest::Approx(4.5f));
}
