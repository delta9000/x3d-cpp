// scene_extractor_layers_test.cpp — §35 layer membership, LayerSet ordinals and
// §35.4.3 viewport regions in the render feed (SceneExtractor::layers(),
// RenderItem.layer / RenderItem.viewport, viewportRegion()).
#include "EnvironmentLight.hpp"
#include "RuntimeSession.hpp"
#include "RenderPlacement.hpp"
#include "X3DParse.hpp"

#include "doctest/doctest.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;

namespace {

std::unique_ptr<RuntimeSession> session(const std::string &scene) {
  return RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>" + scene + "</Scene></X3D>"));
}

// Live items of a full snapshot, as (DEF of the Shape, item) pairs.
struct Live {
  std::string def;
  const RenderItem *item;
};
std::vector<Live> liveItems(RuntimeSession &s) {
  std::vector<Live> out;
  auto &ex = s.extractor();
  for (RenderItemId id : ex.fullSnapshot().added) {
    const RenderItem &it = ex.item(id);
    const X3DNode *shape = it.path.back();
    out.push_back({shape->getDEF(), &it});
  }
  return out;
}
const RenderItem *find(const std::vector<Live> &items, const std::string &def) {
  for (const auto &l : items)
    if (l.def == def) return l.item;
  return nullptr;
}

const char *kBox = "<Box/>";
std::string shape(const std::string &def) {
  return "<Shape DEF='" + def + "'>" + kBox + "</Shape>";
}

} // namespace

TEST_CASE("viewportRegion maps clipBoundary fractions with remap semantics (ADR-0035)") {
  const ViewportFractions full;
  CHECK(full.full());
  const auto whole = viewportRegion(full, 800, 600);
  CHECK(whole == ViewportRegion{0, 0, 800, 600, 800.0f / 600.0f});

  // Right half, top quarter: x = l*W, y = b*H, w = (r-l)*W, h = (t-b)*H.
  const auto f = ViewportFractions::fromClipBoundary({0.5f, 1.0f, 0.75f, 1.0f});
  const auto r = viewportRegion(f, 800, 600);
  CHECK(r.x == 400);
  CHECK(r.y == 450);
  CHECK(r.width == 400);
  CHECK(r.height == 150);
  // The viewpoint aspect comes from the sub-rectangle, not the surface.
  CHECK(r.aspect == doctest::Approx(400.0f / 150.0f));

  // Out-of-range components clamp; a reversed pair is a zero-area region.
  CHECK(ViewportFractions::fromClipBoundary({-1, 2, -3, 4}).full());
  const auto reversed = ViewportFractions::fromClipBoundary({0.8f, 0.2f, 0, 1});
  CHECK(reversed.empty());
  CHECK(viewportRegion(reversed, 800, 600).empty());
  // Missing entries take the defaults.
  CHECK(ViewportFractions::fromClipBoundary({0.25f}) ==
        ViewportFractions{0.25f, 1.0f, 0.0f, 1.0f});
  // Nested regions are fractions of the enclosing region.
  const auto inner = f.nested(ViewportFractions::fromClipBoundary({0, 0.5f, 0, 0.5f}));
  CHECK(inner == ViewportFractions{0.5f, 0.75f, 0.75f, 0.875f});
  CHECK(viewportRegion(f, 0, 600).empty());
}

TEST_CASE("Without a LayerSet the feed has one layer, ordinal 0, full surface") {
  auto s = session(shape("A"));
  const auto layers = s->extractor().layers();
  REQUIRE(layers.size() == 1);
  CHECK(layers[0].ordinal == 0);
  CHECK(layers[0].node == nullptr);
  CHECK(layers[0].active);
  CHECK(layers[0].pickable);
  CHECK(layers[0].viewport.full());
  const auto items = liveItems(*s);
  REQUIRE(items.size() == 1);
  CHECK(items[0].item->layer == 0);
  CHECK(items[0].item->viewport.full());
}

TEST_CASE("LayerSet ordinals start at 1; layer 0 is the content outside the LayerSet") {
  // §35.4.2: "Ordinal values start with the numeral 1 representing the first
  // item in the list. Nodes that are not part of a layer are considered to be
  // in layer 0." Entries absent from order are not rendered.
  const std::string layers =
      "<Layer DEF='L1'>" + shape("InFirst") + "</Layer>"
      "<Layer DEF='L2'>" + shape("InSecond") + "</Layer>";

  SUBCASE("order lists only the second layer") {
    auto s = session("<LayerSet order='2'>" + layers + "</LayerSet>" + shape("Outside"));
    const auto items = liveItems(*s);
    REQUIRE(items.size() == 1);
    CHECK(items[0].def == "InSecond");
    CHECK(items[0].item->layer == 2);
    const auto desc = s->extractor().layers();
    REQUIRE(desc.size() == 1);
    CHECK(desc[0].ordinal == 2);
    CHECK(desc[0].node != nullptr);
    CHECK(desc[0].node->getDEF() == "L2");
  }

  SUBCASE("the default order [0] renders only the content outside the LayerSet") {
    auto s = session("<LayerSet>" + layers + "</LayerSet>" + shape("Outside"));
    const auto items = liveItems(*s);
    REQUIRE(items.size() == 1);
    CHECK(items[0].def == "Outside");
    CHECK(items[0].item->layer == 0);
    const auto desc = s->extractor().layers();
    REQUIRE(desc.size() == 1);
    CHECK(desc[0].ordinal == 0);
    CHECK(desc[0].node == nullptr);
    CHECK(desc[0].active); // activeLayer defaults to 0
  }

  SUBCASE("order 0 1 2 draws layer 0 at the bottom and the second layer on top") {
    auto s = session("<LayerSet order='0 1 2' activeLayer='1'>" + layers + "</LayerSet>" +
                     shape("Outside"));
    const auto items = liveItems(*s);
    REQUIRE(items.size() == 3);
    CHECK(find(items, "Outside")->layer == 0);
    CHECK(find(items, "InFirst")->layer == 1);
    CHECK(find(items, "InSecond")->layer == 2);
    const auto desc = s->extractor().layers();
    REQUIRE(desc.size() == 3);
    CHECK(desc[0].ordinal == 0);
    CHECK(desc[1].ordinal == 1);
    CHECK(desc[2].ordinal == 2);
    CHECK(!desc[0].active);
    CHECK(desc[1].active);
    CHECK(!desc[2].active);
  }

  SUBCASE("a repeated ordinal is a second render-list entry, not a second placement") {
    auto s = session("<LayerSet order='1 2 1'>" + layers + "</LayerSet>");
    const auto items = liveItems(*s);
    CHECK(items.size() == 2);
    const auto desc = s->extractor().layers();
    REQUIRE(desc.size() == 3);
    CHECK(desc[0].ordinal == 1);
    CHECK(desc[1].ordinal == 2);
    CHECK(desc[2].ordinal == 1);
  }

  SUBCASE("out-of-range and negative ordinals are ignored") {
    auto s = session("<LayerSet order='-1 7 1'>" + layers + "</LayerSet>");
    const auto items = liveItems(*s);
    REQUIRE(items.size() == 1);
    CHECK(items[0].def == "InFirst");
    const auto desc = s->extractor().layers();
    REQUIRE(desc.size() == 1);
    CHECK(desc[0].ordinal == 1);
  }

  SUBCASE("an invisible layer and a non-pickable layer") {
    auto s = session("<LayerSet order='1 2'><Layer visible='false'>" + shape("Hidden") +
                     "</Layer><Layer pickable='false'>" + shape("Shown") +
                     "</Layer></LayerSet>");
    const auto items = liveItems(*s);
    REQUIRE(items.size() == 1);
    CHECK(items[0].def == "Shown");
    const auto desc = s->extractor().layers();
    REQUIRE(desc.size() == 1);
    CHECK(desc[0].ordinal == 2);
    CHECK(!desc[0].pickable);
  }
}

TEST_CASE("Layer.viewport and nested Viewport grouping nodes compose into RenderItem.viewport") {
  auto s = session(
      "<LayerSet order='1 2'>"
      "<Layer DEF='Full'>" + shape("Main") + "</Layer>"
      "<Layer DEF='Inset'>"
      "<Viewport containerField='viewport' clipBoundary='0.5 1 0.5 1'/>" +
      shape("InInset") +
      "<Viewport containerField='children' clipBoundary='0 0.5 0 0.5'>" + shape("InCorner") + "</Viewport>"
      "</Layer></LayerSet>");
  const auto items = liveItems(*s);
  // The Layer.viewport slot is a region, not content: its Viewport is not walked
  // as a child, so only the three Shapes are placements.
  REQUIRE(items.size() == 3);
  CHECK(find(items, "Main")->viewport.full());
  CHECK(find(items, "InInset")->viewport == ViewportFractions{0.5f, 1.0f, 0.5f, 1.0f});
  // A Viewport grouping node (containerField children; its default is viewport)
  // clips its children to a fraction of the enclosing
  // region: the lower-left quarter of the inset quadrant.
  CHECK(find(items, "InCorner")->viewport == ViewportFractions{0.5f, 0.75f, 0.5f, 0.75f});

  const auto desc = s->extractor().layers();
  REQUIRE(desc.size() == 2);
  CHECK(desc[0].viewport.full());
  CHECK(desc[1].viewport == ViewportFractions{0.5f, 1.0f, 0.5f, 1.0f});
  const auto region = viewportRegion(desc[1].viewport, 1000, 500);
  CHECK(region == ViewportRegion{500, 250, 500, 250, 2.0f});
}

TEST_CASE("A clipBoundary edit replaces the baseline with the new region") {
  auto s = session(
      "<LayerSet order='1'><Layer>"
      "<Viewport DEF='VP' containerField='viewport' clipBoundary='0 1 0 1'/>" +
      shape("A") + "</Layer></LayerSet>");
  auto &ex = s->extractor();
  auto &ctx = s->context();
  const auto first = ex.fullSnapshot();
  REQUIRE(first.added.size() == 1);
  CHECK(ex.item(first.added[0]).viewport.full());

  auto vp = s->scene().resolve("VP");
  REQUIRE(vp);
  ctx.postEvent(vp.get(), "clipBoundary", std::any(MFFloat{0, 0.5f, 0, 1}));
  ctx.tick(1);
  const auto d = ex.delta();
  REQUIRE(d.added.size() == 1);
  CHECK(d.removed.size() == 1);
  CHECK(ex.item(d.added[0]).viewport == ViewportFractions{0.0f, 0.5f, 0.0f, 1.0f});
  REQUIRE(ex.layers().size() == 1);
  CHECK(ex.layers()[0].viewport == ViewportFractions{0.0f, 0.5f, 0.0f, 1.0f});
}

TEST_CASE("LayoutGroup.viewport clips its subtree") {
  auto s = session(
      "<LayoutGroup><Viewport containerField='viewport' clipBoundary='0 0.25 0 1'/>" +
      shape("Clipped") + "</LayoutGroup>" + shape("Free"));
  const auto items = liveItems(*s);
  REQUIRE(items.size() == 2);
  CHECK(find(items, "Clipped")->viewport == ViewportFractions{0.0f, 0.25f, 0.0f, 1.0f});
  CHECK(find(items, "Free")->viewport.full());
}

TEST_CASE("projectors and EnvironmentLights reach only their own layer") {
  auto s = session("<LayerSet activeLayer='1' order='0 1 2'><Layer><EnvironmentLight/><TextureProjector/>" + shape("A") +
                   "</Layer><Layer>" + shape("B") + "</Layer></LayerSet><EnvironmentLight/><TextureProjector/>" + shape("C"));
  const auto items = liveItems(*s);
  const auto environments = s->extractor().environmentLights();
  const auto projectors = s->extractor().projectors();
  REQUIRE(environments.size() == 2);
  REQUIRE(projectors.size() == 2);
  const auto reach = [&](const char *def) {
    std::string out;
    for (const auto &light : environments) out += environmentLightApplies(light, *find(items, def)) ? '1' : '0';
    for (const auto &projector : projectors) out += projectorApplies(projector, *find(items, def)) ? '1' : '0';
    return out;
  };
  CHECK(reach("A") == "1010");
  CHECK(reach("B") == "0000");
  CHECK(reach("C") == "0101");
}
