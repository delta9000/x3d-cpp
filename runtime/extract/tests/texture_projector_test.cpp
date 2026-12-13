// texture_projector_test.cpp — §42 texture projectors.
//
// SceneExtractor::projectors() surfaces each active TextureProjector and
// TextureProjectorParallel world-resolved (ADR-0061): the projection volume
// and texture coordinates through ProjectorDesc::project(), near/far bounds,
// the aspect ratio of the resolved image, on/global scoping, and the
// aspectRatio output TextureProjectorSystem emits for a PixelTexture and for
// a url image once its width and height are reported.
#include "RuntimeSessionDecl.hpp"
#include "TextureOutputs.hpp"
#include "X3DParse.hpp"

#include "doctest/doctest.h"

#include <any>
#include <array>
#include <cmath>
#include <string>

using namespace x3d::runtime;
using extract::ProjectorDesc;

namespace {
std::unique_ptr<RuntimeSession> session(const std::string &body,
                                        SessionOptions options = {},
                                        const std::string &version = "4.1") {
  auto s = RuntimeSession::create(
      x3d::codec::parseDocument("<X3D profile='Full' version='" + version + "'><Scene>" + body +
                                "</Scene></X3D>"),
      std::move(options));
  s->fullSnapshot();
  return s;
}

const char *kTexture = "<PixelTexture containerField='texture' image='2 1 3 0xFF0000 0x00FF00'/>";

} // namespace

TEST_CASE("TextureProjector: perspective volume, texture coordinates and range") {
  auto s = session(std::string("<Transform translation='0 0 5'><TextureProjector "
                               "direction='0 0 -1' upVector='0 1 0' fieldOfView='1.5707963' "
                               "nearDistance='2' farDistance='8' color='1 0.5 0' intensity='0.7' "
                               "ambientIntensity='0.2'>") +
                   kTexture + "</TextureProjector></Transform>");
  const auto projectors = s->extractor().projectors();
  REQUIRE(projectors.size() == 1);
  const ProjectorDesc &p = projectors[0];
  CHECK(p.type == ProjectorDesc::Type::Perspective);
  CHECK(p.worldLocation.z == doctest::Approx(5));
  CHECK(p.worldDirection.z == doctest::Approx(-1));
  CHECK(p.color.g == doctest::Approx(0.5f));
  CHECK(p.intensity == doctest::Approx(0.7f));
  CHECK(p.ambientIntensity == doctest::Approx(0.2f));
  CHECK(p.global);
  CHECK(p.aspectRatio == doctest::Approx(2)); // 2 x 1 image
  CHECK(p.texture.source == extract::TextureRef::Source::Inline);

  float u = 0, v = 0;
  REQUIRE(p.project({0, 0, 0}, u, v)); // on the axis, 5 away
  CHECK(u == doctest::Approx(0.5f));
  CHECK(v == doctest::Approx(0.5f));
  // fieldOfView spans the shorter (vertical) side: tan(pi/4) * 5 = 5 up,
  // twice that across.
  REQUIRE(p.project({9, 4, 0}, u, v));
  CHECK(u == doctest::Approx(0.95f));
  CHECK(v == doctest::Approx(0.9f));
  CHECK_FALSE(p.project({0, 6, 0}, u, v));  // above the frustum
  CHECK_FALSE(p.project({11, 0, 0}, u, v)); // beside it
  CHECK_FALSE(p.project({0, 0, 4}, u, v));  // nearer than nearDistance
  CHECK_FALSE(p.project({0, 0, -4}, u, v)); // beyond farDistance
  CHECK_FALSE(p.project({0, 0, 6}, u, v));  // behind the projector
}

TEST_CASE("TextureProjectorParallel: extents scale with the local frame") {
  auto s = session(std::string("<Transform scale='2 2 2'><TextureProjectorParallel "
                               "direction='0 0 -1' fieldOfView='-1 -0.5 1 0.5'>") +
                   kTexture + "</TextureProjectorParallel></Transform>");
  const auto projectors = s->extractor().projectors();
  REQUIRE(projectors.size() == 1);
  const ProjectorDesc &p = projectors[0];
  CHECK(p.type == ProjectorDesc::Type::Parallel);
  float u = 0, v = 0;
  REQUIRE(p.project({1, 0.5f, -3}, u, v)); // the volume does not narrow
  CHECK(u == doctest::Approx(0.75f));
  CHECK(v == doctest::Approx(0.75f));
  REQUIRE(p.project({-1.9f, -0.9f, -30}, u, v));
  CHECK_FALSE(p.project({2.1f, 0, -1}, u, v));
  CHECK_FALSE(p.project({0, 0, 1}, u, v)); // behind
}

TEST_CASE("TextureProjectorParallel: the X3D 4.1 upVector turns the volume") {
  // upVector +X: the projector's v axis runs along world +X, its u axis along -Y.
  auto s = session(std::string("<TextureProjectorParallel direction='0 0 -1' "
                               "upVector='1 0 0' fieldOfView='-1 -0.5 1 0.5'>") +
                   kTexture + "</TextureProjectorParallel>");
  const auto projectors = s->extractor().projectors();
  REQUIRE(projectors.size() == 1);
  const ProjectorDesc &p = projectors[0];
  CHECK(p.worldUp.x == doctest::Approx(1));
  float u = 0, v = 0;
  REQUIRE(p.project({0.4f, 0, -1}, u, v)); // inside the 1-wide v extent
  CHECK(u == doctest::Approx(0.5f));
  CHECK(v == doctest::Approx(0.9f));
  REQUIRE(p.project({0, 0.9f, -1}, u, v)); // inside the 2-wide u extent
  CHECK(u == doctest::Approx(0.05f));
  CHECK_FALSE(p.project({0.6f, 0, -1}, u, v)); // beyond the v extent
}

TEST_CASE("TextureProjector: a 4.0 file keeps the 4.0 default upVector") {
  // direction +X: the 4.0 default upVector 0 0 1 is a valid up, so the frame
  // differs from the 4.1 default 0 1 0. The reader fills in the declared
  // version's default (applyVersionDefaults).
  const std::string body =
      std::string("<TextureProjector direction='1 0 0'>") + kTexture + "</TextureProjector>";
  auto v40 = session(body, {}, "4.0");
  REQUIRE(v40->extractor().projectors().size() == 1);
  CHECK(v40->extractor().projectors()[0].worldUp.z == doctest::Approx(1));
  auto v41 = session(body);
  REQUIRE(v41->extractor().projectors().size() == 1);
  CHECK(v41->extractor().projectors()[0].worldUp.y == doctest::Approx(1));
}

TEST_CASE("Texture projectors: on, scope and the default up vector") {
  auto s = session(std::string("<TextureProjector on='false'/>"
                               "<Group DEF='A'><TextureProjector global='false'/>"
                               "<Shape><Box/></Shape></Group>"
                               "<Group><Shape><Sphere/></Shape></Group>"
                               "<TextureProjector/>"));
  const auto projectors = s->extractor().projectors();
  REQUIRE(projectors.size() == 2); // on FALSE is skipped
  const ProjectorDesc &scoped = projectors[0], &global = projectors[1];
  CHECK_FALSE(scoped.global);
  // The default upVector is +Y (X3D 4.1). The 4.0 default 0 0 1 is parallel
  // to the default direction and falls back to +Y, so both versions agree here;
  // the next case covers a direction where they differ.
  CHECK(global.worldUp.y == doctest::Approx(1));
  auto &ex = s->extractor();
  REQUIRE(ex.itemCount() == 2);
  int boxes = 0;
  for (extract::RenderItemId id = 0; id < ex.itemCount(); ++id) {
    const bool inA = ex.item(id).path.front() == s->scene().resolve("A").get();
    CHECK(extract::projectorApplies(scoped, ex.item(id)) == inA);
    CHECK(extract::projectorApplies(global, ex.item(id)));
    boxes += inA;
  }
  CHECK(boxes == 1);
}

TEST_CASE("Texture projectors: aspect ratio of a url image and the aspectRatio output") {
  SessionOptions options;
  options.textureResolver = [](const std::string &) {
    extract::TexturePixels pixels;
    pixels.width = 4;
    pixels.height = 1;
    pixels.rgba.assign(16, 255);
    return extract::TexturePixelResult::makeReady(std::move(pixels));
  };
  auto s = session("<TextureProjector DEF='U'><ImageTexture containerField='texture' "
                   "url='\"a.png\"'/></TextureProjector>"
                   "<TextureProjector DEF='P'><PixelTexture DEF='I' containerField='texture' "
                   "image='2 1 1 0 0'/></TextureProjector>",
                   std::move(options));
  const auto projectors = s->extractor().projectors();
  REQUIRE(projectors.size() == 2);
  CHECK(projectors[0].texture.resolvedPixels.ready());
  CHECK(projectors[0].aspectRatio == doctest::Approx(4));

  auto aspect = [&](const char *def) {
    return geombounds::getField<float>(*s->scene().resolve(def), "aspectRatio", -1);
  };
  s->delta(); // reports the url image projectors() resolved
  s->tick(0);
  CHECK(aspect("P") == doctest::Approx(2));
  // The url image's 4.1 width/height outputs set the projector's aspectRatio
  // output too.
  CHECK(aspect("U") == doctest::Approx(4));
  x3d::core::SFImage tall{1, 4, 1, {0, 0, 0, 0}};
  s->context().postEvent(s->scene().resolve("I").get(), "image", std::any(tall));
  s->tick(0.1);
  CHECK(aspect("P") == doctest::Approx(0.25f));
}

TEST_CASE("X3D 4.0 projectors expose authored descriptions and routed edits") {
  auto s = session(R"(
    <TextureProjector DEF="Perspective" description="Camera A"/>
    <TextureProjectorParallel DEF="Parallel"/>
    <ROUTE fromNode="Perspective" fromField="description_changed"
           toNode="Parallel" toField="set_description"/>
  )", {}, "4.0");
  const auto perspective = s->scene().resolve("Perspective");
  const auto parallel = s->scene().resolve("Parallel");
  REQUIRE(perspective);
  REQUIRE(parallel);
  CHECK(geombounds::getField<std::string>(*perspective, "description", "missing") == "Camera A");
  CHECK(geombounds::getField<std::string>(*parallel, "description", "missing").empty());
  s->context().postEvent(perspective.get(), "description", std::any(std::string("Camera B")));
  s->tick(0);
  CHECK(geombounds::getField<std::string>(*perspective, "description", "missing") == "Camera B");
  CHECK(geombounds::getField<std::string>(*parallel, "description", "missing") == "Camera B");
}

TEST_CASE("X3D 4.0 overlapping projectors keep independent views, textures and light fields") {
  auto s = session(R"(
    <Transform translation="-1 0 5">
      <TextureProjector DEF="Perspective" direction="0 0 -1"
          color="1 0 0" intensity="0.6" ambientIntensity="0.1" shadows="true" shadowIntensity="0.3">
        <PixelTexture DEF="Red" containerField="texture" image="1 1 3 0xff0000"/>
      </TextureProjector>
    </Transform>
    <Transform translation="1 0 5">
      <TextureProjectorParallel DEF="Parallel" direction="0 0 -1" fieldOfView="-3 -2 1 4"
          color="0 0 1" intensity="0.9" ambientIntensity="0.4" shadowsIntensity="0.8">
        <PixelTexture DEF="Blue" containerField="texture" image="1 1 3 0x0000ff"/>
      </TextureProjectorParallel>
    </Transform>
    <ROUTE fromNode="Perspective" fromField="intensity_changed"
           toNode="Parallel" toField="set_intensity"/>
  )", {}, "4.0");

  const auto check = [&](float perspectiveIntensity, float parallelIntensity, float parallelX,
                         float parallelU) {
    const auto out = s->extractor().projectors();
    REQUIRE(out.size() == 2);
    const auto &perspective = out[0];
    const auto &parallel = out[1];
    REQUIRE(perspective.type == ProjectorDesc::Type::Perspective);
    REQUIRE(parallel.type == ProjectorDesc::Type::Parallel);
    CHECK(perspective.color.r == doctest::Approx(1));
    CHECK(perspective.color.b == doctest::Approx(0));
    CHECK(parallel.color.r == doctest::Approx(0));
    CHECK(parallel.color.b == doctest::Approx(1));
    CHECK(perspective.intensity == doctest::Approx(perspectiveIntensity));
    CHECK(parallel.intensity == doctest::Approx(parallelIntensity));
    CHECK(perspective.ambientIntensity == doctest::Approx(0.1));
    CHECK(parallel.ambientIntensity == doctest::Approx(0.4));
    CHECK(perspective.shadows);
    CHECK_FALSE(parallel.shadows);
    CHECK(perspective.shadowIntensity == doctest::Approx(0.3));
    CHECK(parallel.shadowIntensity == doctest::Approx(0.8));
    CHECK(perspective.texture.sourceNode.lock() == s->scene().resolve("Red"));
    CHECK(parallel.texture.sourceNode.lock() == s->scene().resolve("Blue"));
    CHECK(perspective.worldLocation.x == doctest::Approx(-1));
    CHECK(parallel.worldLocation.x == doctest::Approx(parallelX));
    float u = 0, v = 0;
    REQUIRE(perspective.project({0, 0, 0}, u, v));
    CHECK(u == doctest::Approx(0.5 + 1.0 / (10.0 * std::tan(perspective.fieldOfView / 2.0))));
    CHECK(v == doctest::Approx(0.5));
    REQUIRE(parallel.project({0, 0, 0}, u, v));
    CHECK(u == doctest::Approx(parallelU));
    CHECK(v == doctest::Approx(1.0 / 3));
    CHECK_FALSE(parallel.project({parallelX - 3.1f, 0, 0}, u, v));
    CHECK_FALSE(parallel.project({parallelX + 1.1f, 0, 0}, u, v));
    CHECK_FALSE(parallel.project({parallelX, -2.1f, 0}, u, v));
    CHECK_FALSE(parallel.project({parallelX, 4.1f, 0}, u, v));
  };
  check(0.6f, 0.9f, 1, 0.5f);
  s->context().postEvent(s->scene().resolve("Perspective").get(), "intensity", std::any(0.25f));
  s->context().postEvent(s->scene().resolve("Parallel").get(), "location",
                         std::any(x3d::core::SFVec3f{1, 0, 0}));
  s->tick(0);
  check(0.25f, 0.25f, 2, 0.25f);
}

TEST_CASE("X3D 4.0 projectors use the reported MovieTexture frame aspect") {
  auto s = session(R"(
    <TextureProjector DEF="Projector">
      <MovieTexture DEF="Movie" containerField="texture" url='"clip.mp4"'/>
    </TextureProjector>
  )", {}, "4.0");
  const auto movie = s->scene().resolve("Movie");
  REQUIRE(movie);
  const auto initial = s->extractor().projectors();
  REQUIRE(initial.size() == 1);
  const auto &ref = initial.front().texture;
  CHECK(ref.source == extract::TextureRef::Source::Movie);
  CHECK(ref.sourceNode.lock() == movie);
  REQUIRE(ref.url.size() == 1);
  CHECK(ref.url.front() == "clip.mp4");
  CHECK(initial.front().aspectRatio == doctest::Approx(1));

  extract::reportTextureLoaded(s->context(), *movie, {4, 2, 3});
  s->tick(0);
  const auto out = s->extractor().projectors();
  REQUIRE(out.size() == 1);
  CHECK(geombounds::getField<float>(*s->scene().resolve("Projector"), "aspectRatio", -1) ==
        doctest::Approx(2));
  CHECK(out.front().aspectRatio == doctest::Approx(2));
  float u = 0, v = 0;
  REQUIRE(out.front().project({0.6f, 0, 1}, u, v));
  CHECK(u < 0.5f);
  CHECK(v == doctest::Approx(0.5));
}

TEST_CASE("X3D 4.0 projector texture writes and ROUTEs reject non-2D nodes") {
  auto s = session(R"(
    <TextureProjector DEF="Perspective">
      <PixelTexture DEF="Pixels" containerField="texture" image="1 1 3 0"/>
    </TextureProjector>
    <TextureProjectorParallel DEF="Parallel"/>
    <Shape><Appearance DEF="Source"><MultiTexture DEF="Multi"/></Appearance><Box/></Shape>
    <ROUTE fromNode="Source" fromField="texture_changed"
           toNode="Parallel" toField="set_texture"/>
  )", {}, "4.0");
  const auto perspective = s->scene().resolve("Perspective");
  const auto parallel = s->scene().resolve("Parallel");
  const auto pixels = s->scene().resolve("Pixels");
  const auto multi = s->scene().resolve("Multi");
  auto &ctx = s->context();
  CHECK(ctx.writeField(perspective.get(), "texture", x3d::core::SFNode{multi}) ==
        FieldWriteResult::Filtered);
  CHECK(ctx.postEvent(parallel.get(), "texture", std::any(x3d::core::SFNode{multi})) ==
        FieldWriteResult::Filtered);
  const auto source = s->scene().resolve("Source");
  REQUIRE(ctx.postEvent(source.get(), "texture", std::any(x3d::core::SFNode{pixels})) ==
          FieldWriteResult::Ok);
  s->tick(0);
  CHECK(geombounds::getNode(*parallel, "texture") == pixels);
  REQUIRE(ctx.postEvent(source.get(), "texture", std::any(x3d::core::SFNode{multi})) ==
          FieldWriteResult::Ok);
  s->tick(1);
  CHECK(geombounds::getNode(*parallel, "texture") == pixels);
  CHECK(geombounds::getNode(*perspective, "texture") == pixels);
  REQUIRE(ctx.postEvent(source.get(), "texture", std::any(x3d::core::SFNode{})) ==
          FieldWriteResult::Ok);
  s->tick(2);
  CHECK_FALSE(geombounds::getNode(*parallel, "texture"));
}

TEST_CASE("X3D 4.0 projector signatures and component levels match Table 42.2") {
  using Type = x3d::core::X3DFieldType;
  using Access = x3d::core::AccessType;
  const std::array common{
      std::pair{"ambientIntensity", Type::SFFloat}, std::pair{"color", Type::SFColor},
      std::pair{"description", Type::SFString}, std::pair{"direction", Type::SFVec3f},
      std::pair{"farDistance", Type::SFFloat}, std::pair{"global", Type::SFBool},
      std::pair{"intensity", Type::SFFloat}, std::pair{"location", Type::SFVec3f},
      std::pair{"metadata", Type::SFNode}, std::pair{"nearDistance", Type::SFFloat},
      std::pair{"on", Type::SFBool}, std::pair{"shadows", Type::SFBool},
      std::pair{"shadowIntensity", Type::SFFloat}, std::pair{"texture", Type::SFNode},
  };
  constexpr x3d::core::X3DVersion edition{4, 0};
  for (const auto &unboundPair : {std::pair{"TextureProjector", 1},
                                    std::pair{"TextureProjectorParallel", 2}}) {
    // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
    const auto &name = unboundPair.first;
    const auto &level = unboundPair.second;
    CAPTURE(name);
    auto s = session(std::string("<") + name + " DEF='Projector'/>", {}, "4.0");
    const auto node = s->scene().resolve("Projector");
    REQUIRE(node);
    const auto check = [&](const char *field, Type type, Access access) {
      CAPTURE(field);
      const auto *info = findField(*node, field);
      REQUIRE(info);
      CHECK(info->since <= edition);
      CHECK(info->type == type);
      CHECK(info->access == access);
    };
    for (const auto &[field, type] : common)
      check(field, type, Access::InputOutput);
    check("aspectRatio", Type::SFFloat, Access::OutputOnly);
    check("fieldOfView", level == 1 ? Type::SFFloat : Type::SFVec4f, Access::InputOutput);
    if (level == 1) check("upVector", Type::SFVec3f, Access::InputOutput);
    const auto *up = findField(*node, "upVector");
    if (level == 2) CHECK((!up || up->since > edition));

    const auto uncovered = profileShortfalls(s->scene(), Profile::Core, {}, edition);
    REQUIRE(uncovered.size() == 1);
    CHECK(uncovered.front().component == "TextureProjection");
    CHECK(uncovered.front().level == level);
    CHECK(uncovered.front().nodeTypes == std::vector<std::string>{name});
    const std::array declared{x3d::runtime::Component{"TextureProjection", level}};
    CHECK(profileShortfalls(s->scene(), Profile::Core, declared, edition).empty());
  }
}

TEST_CASE("X3D 4.0 projectors preserve one through four PixelTexture components") {
  const std::array<std::vector<unsigned char>, 4> components{
      std::vector<unsigned char>{0x73}, {0x73, 0x91},
      {0x73, 0x5b, 0x29}, {0x73, 0x5b, 0x29, 0x91},
  };
  auto s = session(R"(
    <TextureProjector><PixelTexture containerField="texture" image="1 1 1 0x73"/></TextureProjector>
    <TextureProjectorParallel><PixelTexture containerField="texture" image="1 1 2 0x7391"/></TextureProjectorParallel>
    <TextureProjector><PixelTexture containerField="texture" image="1 1 3 0x735b29"/></TextureProjector>
    <TextureProjectorParallel><PixelTexture containerField="texture" image="1 1 4 0x735b2991"/></TextureProjectorParallel>
  )", {}, "4.0");
  const auto out = s->extractor().projectors();
  REQUIRE(out.size() == components.size());
  for (std::size_t i = 0; i < components.size(); ++i) {
    CHECK(out[i].texture.source == extract::TextureRef::Source::Inline);
    CHECK(out[i].texture.inlinePixels == x3d::core::SFImage{1, 1, static_cast<int>(i + 1), components[i]});
  }
}
