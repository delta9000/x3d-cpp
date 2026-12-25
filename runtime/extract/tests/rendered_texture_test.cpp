// rendered_texture_test.cpp — §18.4.7 RenderedTexture (X3D 4.1).
//
// The extractor surfaces a RenderedTexture as TextureRef::rendered and its
// `children` as a separate scene: placements tagged with the texture, lit only
// by that scene's lights, with its own Viewpoint, Background, Fog and
// NavigationInfo in renderedTextures(). The children never join the main
// scene's placements, lights, bindings or picks. RenderedTextureSystem
// schedules draws (singleFrame, updateInterval, enabled) and file output
// (url, replaceImage, maxNumberFrames), and sends isActive.
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/RenderedTexture.hpp"

#include "doctest/doctest.h"

#include <any>
#include <cmath>
#include <string>
#include <vector>

using namespace x3d::runtime;
using extract::RenderedTextureDesc;
using extract::TextureRef;

namespace {
std::unique_ptr<RuntimeSession> session(const std::string &body) {
  return RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.1'><Scene>" + body + "</Scene></X3D>"));
}

std::vector<const extract::RenderItem *> items(RuntimeSession &s, const x3d::nodes::X3DNode *scene) {
  std::vector<const extract::RenderItem *> out;
  for (extract::RenderItemId id = 0; id < s.extractor().itemCount(); ++id)
    if (s.extractor().item(id).renderedTexture == scene) out.push_back(&s.extractor().item(id));
  return out;
}

const RenderedTextureDesc *descOf(const std::vector<RenderedTextureDesc> &all,
                                  const x3d::nodes::X3DNode *node) {
  for (const auto &d : all)
    if (d.node == node) return &d;
  return nullptr;
}

const char *kScene = R"(
<DirectionalLight DEF='MainLight' direction='0 0 -1'/>
<Shape><Appearance>
  <RenderedTexture DEF='RT' width='64' height='32' colorDepth='3'>
    <Viewpoint DEF='RTView' position='0 0 5'/>
    <Background DEF='RTBack' skyColor='1 0 0'/>
    <Fog color='0 1 0' visibilityRange='20'/>
    <NavigationInfo headlight='false'/>
    <DirectionalLight DEF='RTLight' direction='0 -1 0'/>
    <Transform translation='100 0 0'><Shape><Box/></Shape></Transform>
  </RenderedTexture>
</Appearance><Sphere/></Shape>
)";
} // namespace

TEST_CASE("RenderedTexture: texture ref, separate scene, camera and environment") {
  auto s = session(kScene);
  s->fullSnapshot();
  const auto *rt = s->scene().resolve("RT").get();

  const auto main = items(*s, nullptr);
  const auto inner = items(*s, rt);
  REQUIRE(main.size() == 1);
  REQUIRE(inner.size() == 1);

  // The main Sphere samples the texture.
  REQUIRE(main[0]->material.textures.size() == 1);
  const TextureRef &ref = main[0]->material.textures[0];
  CHECK(ref.source == TextureRef::Source::Rendered);
  CHECK(ref.rendered.node == rt);
  CHECK(ref.rendered.width == 64);
  CHECK(ref.rendered.height == 32);
  CHECK_FALSE(ref.rendered.depthMap);

  // The Box lives in the texture's scene, on a path from the texture node.
  CHECK(inner[0]->path.front() == rt);
  CHECK(inner[0]->layer == 0);
  CHECK(inner[0]->worldTransform.m[12] == doctest::Approx(100.0f));
  // ...and is outside the main scene's world bounds (the Sphere, radius 1).
  CHECK(s->extractor().sceneWorldBounds().max.x == doctest::Approx(1.0f));

  // Each scene's lights light only that scene.
  const auto &lights = s->extractor().snapshotLights();
  REQUIRE(main[0]->lights.size() == 1);
  REQUIRE(inner[0]->lights.size() == 1);
  CHECK(lights[main[0]->lights[0]].node == s->scene().resolve("MainLight").get());
  CHECK(lights[inner[0]->lights[0]].node == s->scene().resolve("RTLight").get());
  REQUIRE(s->extractor().lights().size() == 1);
  CHECK(s->extractor().lights().front().node == s->scene().resolve("MainLight").get());
  REQUIRE(s->extractor().lights(rt).size() == 1);
  CHECK(s->extractor().lights(rt).front().node == s->scene().resolve("RTLight").get());

  // The texture's Viewpoint and Background serve it; they never bind.
  CHECK(s->context().boundViewpoint() == nullptr);
  CHECK(s->context().boundBackground() == nullptr);

  const auto all = s->extractor().renderedTextures();
  REQUIRE(all.size() == 1);
  const RenderedTextureDesc &d = all[0];
  CHECK(d.node == rt);
  CHECK(d.width == 64);
  CHECK(d.height == 32);
  CHECK(d.colorDepth == 3);
  CHECK_FALSE(d.depthMap);
  const auto eye = d.camera.viewMatrix.inverse().transformPoint({0, 0, 0});
  CHECK(eye.z == doctest::Approx(5.0f));
  CHECK(d.background.node == s->scene().resolve("RTBack").get());
  REQUIRE(d.background.skyColor.size() == 1);
  CHECK(d.background.skyColor[0].r == doctest::Approx(1.0f));
  CHECK(d.fog.visibilityRange == doctest::Approx(20.0f));
  CHECK(d.fog.color.g == doctest::Approx(1.0f));
  CHECK_FALSE(d.headlight);
}

TEST_CASE("RenderedTexture: defaults without a Viewpoint, Background or Fog") {
  auto s = session(R"(
<Viewpoint position='0 0 7'/>
<Background skyColor='0 0 1'/>
<Shape><Appearance><RenderedTexture DEF='RT'>
  <Shape><Box/></Shape>
</RenderedTexture></Appearance><Box/></Shape>)");
  s->fullSnapshot();
  const auto all = s->extractor().renderedTextures();
  REQUIRE(all.size() == 1);
  const auto eye = all[0].camera.viewMatrix.inverse().transformPoint({0, 0, 0});
  CHECK(eye.z == doctest::Approx(7.0f)); // the bound Viewpoint
  CHECK(all[0].background.node == nullptr);
  CHECK(all[0].fog.visibilityRange == 0.0f);
  CHECK(all[0].headlight);
  CHECK(all[0].width == 128);
  CHECK(all[0].colorDepth == 4);
}

TEST_CASE("RenderedTexture: nested textures are listed before their users") {
  auto s = session(R"(
<Shape><Appearance><RenderedTexture DEF='Outer'>
  <Shape><Appearance><RenderedTexture DEF='Inner'>
    <Shape><Box/></Shape>
  </RenderedTexture></Appearance><Sphere/></Shape>
</RenderedTexture></Appearance><Box/></Shape>)");
  s->fullSnapshot();
  const auto *outer = s->scene().resolve("Outer").get();
  const auto *inner = s->scene().resolve("Inner").get();
  const auto all = s->extractor().renderedTextures();
  REQUIRE(all.size() == 2);
  CHECK(all[0].node == inner);
  CHECK(all[1].node == outer);
  CHECK(items(*s, nullptr).size() == 1);
  CHECK(items(*s, outer).size() == 1);
  CHECK(items(*s, inner).size() == 1);
  const auto outerItems = items(*s, outer);
  REQUIRE(outerItems[0]->material.textures.size() == 1);
  CHECK(outerItems[0]->material.textures[0].rendered.node == inner);
}

TEST_CASE("RenderedTexture: singleFrame, updateInterval and enabled schedule draws") {
  auto s = session(R"(
<Shape><Appearance><RenderedTexture DEF='One'><Shape><Box/></Shape></RenderedTexture>
</Appearance><Box/></Shape>
<Shape><Appearance><RenderedTexture DEF='Every' singleFrame='false' updateInterval='0.5'>
  <Shape><Box/></Shape></RenderedTexture></Appearance><Box/></Shape>
<Shape><Appearance><RenderedTexture DEF='Off' enabled='false' singleFrame='false'
  updateInterval='0'><Shape><Box/></Shape></RenderedTexture></Appearance><Box/></Shape>)");
  auto *one = s->scene().resolve("One").get();
  auto *every = s->scene().resolve("Every").get();
  auto *off = s->scene().resolve("Off").get();
  auto render = [&](const x3d::nodes::X3DNode *n) {
    const auto all = s->extractor().renderedTextures();
    const auto *d = descOf(all, n);
    REQUIRE(d);
    return d->render;
  };
  s->fullSnapshot();
  CHECK_FALSE(render(one)); // nothing is drawn before the first tick
  s->tick(0);
  s->delta();
  CHECK(render(one));
  CHECK(render(every));
  CHECK_FALSE(render(off));
  s->tick(0.25);
  s->delta();
  CHECK_FALSE(render(one));  // the single frame is kept
  CHECK_FALSE(render(every)); // 0.25 s since the last draw
  s->tick(0.5);
  s->delta();
  CHECK_FALSE(render(one));
  CHECK(render(every));

  // Writing a field draws the single frame again; enabling starts drawing.
  s->context().postEvent(one, "width", std::any(x3d::core::SFInt32{256}));
  s->context().postEvent(off, "enabled", std::any(true));
  s->tick(0.6);
  s->delta();
  CHECK(render(one));
  CHECK(render(off));
  const auto all = s->extractor().renderedTextures();
  CHECK(descOf(all, one)->width == 256);
}

TEST_CASE("RenderedTexture: update and dimensions from the 4.1 draft signature") {
  auto s = session(R"(
<Shape><Appearance><RenderedTexture DEF='Always' update='ALWAYS' updateInterval='0'
  dimensions='32 16 1'>
  <Shape><Box/></Shape></RenderedTexture></Appearance><Box/></Shape>
<Shape><Appearance><RenderedTexture DEF='Slow' update='ALWAYS' updateInterval='0.25'>
  <Shape><Box/></Shape></RenderedTexture></Appearance><Box/></Shape>
<Shape><Appearance><RenderedTexture DEF='Next' update='NEXT_FRAME_ONLY'>
  <Shape><Box/></Shape></RenderedTexture></Appearance><Box/></Shape>)");
  auto *always = s->scene().resolve("Always").get();
  auto *slow = s->scene().resolve("Slow").get();
  auto *next = s->scene().resolve("Next").get();
  auto render = [&](const x3d::nodes::X3DNode *n) {
    const auto all = s->extractor().renderedTextures();
    const auto *d = descOf(all, n);
    REQUIRE(d);
    return d->render;
  };
  auto update = [&](x3d::nodes::X3DNode *n) {
    return std::string(dynamic_cast<x3d::nodes::RenderedTexture &>(*n).getUpdate());
  };
  s->fullSnapshot();
  const auto all = s->extractor().renderedTextures();
  CHECK(descOf(all, always)->width == 32); // dimensions replaces width, height, colorDepth
  CHECK(descOf(all, always)->height == 16);
  CHECK(descOf(all, always)->colorDepth == 1);
  CHECK(descOf(all, next)->width == 128); // default dimensions leave width alone
  for (double t : {0.0, 0.1, 0.2}) {
    s->tick(t);
    s->delta();
    CHECK(render(always)); // ALWAYS with updateInterval 0 draws every tick
    CHECK(render(slow) == (t == 0.0)); // else once per updateInterval
    // NEXT_FRAME_ONLY draws once and goes back to NONE at the next tick.
    CHECK(render(next) == (t == 0.0));
    CHECK(update(next) == (t == 0.0 ? "NEXT_FRAME_ONLY" : "NONE"));
  }
  s->context().postEvent(next, "update", std::any(std::string("NEXT_FRAME_ONLY")));
  s->tick(0.3);
  s->delta();
  CHECK(render(next));
  CHECK(render(slow));
  // Asked for again when the reset is due, it draws again.
  s->context().postEvent(next, "update", std::any(std::string("NEXT_FRAME_ONLY")));
  s->tick(0.35);
  s->delta();
  CHECK(render(next));
  s->tick(0.4);
  s->delta();
  CHECK_FALSE(render(next));
  CHECK(update(next) == "NONE");
}

TEST_CASE("RenderedTexture: url output series, replaceImage and isActive") {
  auto s = session(R"(
<Shape><Appearance><RenderedTexture DEF='Shot' url='"captures/shot.png" "alt"'
  replaceImage='false' singleFrame='false' updateInterval='0' maxNumberFrames='2'>
  <Shape><Box/></Shape></RenderedTexture></Appearance><Box/></Shape>
<Shape><Appearance><RenderedTexture DEF='Still' url='"still.png"'>
  <Shape><Box/></Shape></RenderedTexture></Appearance><Box/></Shape>)");
  auto *shot = s->scene().resolve("Shot").get();
  auto *still = s->scene().resolve("Still").get();
  auto active = [&](x3d::nodes::X3DNode *n) {
    return x3d::runtime::geombounds::getField<bool>(*n, "isActive", false);
  };
  auto output = [&](const x3d::nodes::X3DNode *n) {
    const auto all = s->extractor().renderedTextures();
    return descOf(all, n)->output;
  };
  s->fullSnapshot();
  s->tick(0);
  s->delta();
  auto o = output(shot);
  CHECK(o.write);
  CHECK(o.frame == 1);
  REQUIRE(o.urls.size() == 2);
  CHECK(o.urls[0] == "captures/shot1.png");
  CHECK(o.urls[1] == "alt1");
  auto st = output(still);
  CHECK(st.write);
  REQUIRE(st.urls.size() == 1);
  CHECK(st.urls[0] == "still.png"); // replaceImage TRUE: one file, rewritten
  CHECK(active(shot));
  CHECK(active(still));

  s->tick(0.1);
  s->delta();
  o = output(shot);
  CHECK(o.write);
  CHECK(o.frame == 2);
  CHECK(o.urls[0] == "captures/shot2.png");
  CHECK_FALSE(output(still).write); // singleFrame: its one file is done
  CHECK_FALSE(active(still));

  s->tick(0.2);
  s->delta();
  CHECK_FALSE(output(shot).write); // maxNumberFrames reached
  const auto all = s->extractor().renderedTextures();
  CHECK(descOf(all, shot)->render); // drawing goes on without output
  CHECK_FALSE(active(shot));
}

TEST_CASE("RenderedTexture: the texture's scene is not pickable from the main scene") {
  auto s = session(R"(
<Shape><Appearance><RenderedTexture>
  <Transform translation='0 0 -10'><Shape><Box size='4 4 4'/></Shape></Transform>
</RenderedTexture></Appearance><Box size='0.1 0.1 0.1' DEF='Tiny'/></Shape>)");
  s->tick(0);
  // A ray down -Z through x = 1 misses the tiny main Box and would hit the
  // texture scene's Box if it were placed in the main scene.
  const auto hit = s->context().pick(x3d::runtime::Ray{{1, 0, 5}, {0, 0, -1}});
  CHECK_FALSE(hit.hit);
}

TEST_CASE("RenderedTexture: dimensions replaces the size fields, and depthMap asks for depth") {
  auto s = session(R"(
<Shape><Appearance><RenderedTexture depthMap='true' width='9' dimensions='16 8 3'>
  <Shape><Box/></Shape>
</RenderedTexture></Appearance><Box/></Shape>)");
  s->fullSnapshot();
  const auto all = s->extractor().renderedTextures();
  REQUIRE(all.size() == 1);
  CHECK(all[0].width == 16);
  CHECK(all[0].height == 8);
  CHECK(all[0].colorDepth == 3);
  CHECK(all[0].depthMap);
}

namespace {
// A RenderedTexture that only an author field of a shader holds.
std::string inShader(const std::string &children, const std::string &attributes = "") {
  return "<DirectionalLight DEF='MainLight' direction='0 0 -1'/>"
         "<Shape DEF='User'><Appearance><ComposedShader DEF='Shader' language='GLSL'>"
         "<field name='image' type='SFNode' accessType='inputOutput'>"
         "<RenderedTexture DEF='RT' width='64' height='32' " + attributes + ">" + children +
         "</RenderedTexture></field></ComposedShader></Appearance><Sphere/></Shape>";
}
const RenderedTextureDesc *drawn(RuntimeSession &s, std::vector<RenderedTextureDesc> &all) {
  all = s.extractor().renderedTextures();
  return descOf(all, s.scene().resolve("RT").get());
}
} // namespace

TEST_CASE("RenderedTexture: one that only a shader samples is drawn") {
  auto s = session(inShader(
      "<Viewpoint position='0 0 5'/><DirectionalLight DEF='RTLight' direction='0 -1 0'/>"
      "<Transform DEF='Move'><Shape><Box/></Shape></Transform>"
      "<TimeSensor DEF='Clock' loop='true'/>"
      "<PositionInterpolator DEF='P' key='0 1' keyValue='0 0 0 10 0 0'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='P' toField='set_fraction'/>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='Move' toField='set_translation'/>",
      "update='ALWAYS'"));
  s->fullSnapshot();
  const auto rt = s->scene().resolve("RT");
  REQUIRE(rt);
  const auto main = items(*s, nullptr);
  const auto inner = items(*s, rt.get());
  REQUIRE(main.size() == 1);
  REQUIRE(inner.size() == 1);

  // Its scene has its own light and camera, and the main scene does not see it.
  const auto &lights = s->extractor().snapshotLights();
  REQUIRE(main[0]->lights.size() == 1);
  REQUIRE(inner[0]->lights.size() == 1);
  CHECK(lights[main[0]->lights[0]].node == s->scene().resolve("MainLight").get());
  CHECK(lights[inner[0]->lights[0]].node == s->scene().resolve("RTLight").get());
  CHECK(s->context().boundViewpoint() == nullptr);
  std::vector<RenderedTextureDesc> all;
  const RenderedTextureDesc *d = drawn(*s, all);
  REQUIRE(d);
  CHECK(d->width == 64);
  CHECK(d->camera.viewMatrix.inverse().transformPoint({0, 0, 0}).z == doctest::Approx(5.0f));

  // The scene is live: its clock runs, and what it moves reaches the feed.
  s->tick(1.0);
  s->delta();
  d = drawn(*s, all);
  REQUIRE(d);
  CHECK(d->render);
  s->tick(1.5);
  s->delta();
  const auto moved = items(*s, rt.get());
  REQUIRE(moved.size() == 1);
  CHECK(moved[0]->worldTransform.m[12] == doctest::Approx(5.0f));
}

TEST_CASE("RenderedTexture: written into a shader field of a running scene") {
  auto s = session("<Shape><Appearance><ComposedShader DEF='Shader' language='GLSL'>"
                   "<field name='image' type='SFNode' accessType='inputOutput'/>"
                   "</ComposedShader></Appearance><Sphere/></Shape>");
  s->fullSnapshot();
  s->tick(0.1);
  s->delta();
  CHECK(s->extractor().renderedTextures().empty());
  const auto rt = s->createNodes("<RenderedTexture update='ALWAYS'><Shape><Box/></Shape>"
                                 "</RenderedTexture>").front();
  s->context().postEvent(s->scene().resolve("Shader").get(), "image", std::any(rt));
  s->tick(0.2);
  s->delta();
  s->tick(0.3);
  s->delta();
  const auto all = s->extractor().renderedTextures();
  REQUIRE(all.size() == 1);
  CHECK(all[0].render);
  CHECK(items(*s, rt.get()).size() == 1);

  s->context().postEvent(s->scene().resolve("Shader").get(), "image",
                         std::any(std::shared_ptr<x3d::nodes::X3DNode>()));
  s->tick(0.4);
  s->delta();
  CHECK(s->extractor().renderedTextures().empty());
  CHECK(items(*s, rt.get()).empty());
}

TEST_CASE("RenderedTexture: a shader whose texture shows the shader's own shape ends") {
  auto s = session(inShader("<Shape USE='User'/>", "update='ALWAYS'"));
  s->fullSnapshot();
  s->tick(0.1);
  s->delta();
  CHECK(s->extractor().renderedTextures().size() == 1);
}
