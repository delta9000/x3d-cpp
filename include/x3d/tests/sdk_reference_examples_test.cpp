// The C++ examples of the reference pages, compiled and run. A page includes
// the lines between a pair of --8<-- markers, so the text a reader sees is this
// file (docs/wiki/reference/doc-conventions.md).
#include "x3d/sdk.hpp"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;

namespace {

int failures = 0;
void check(bool condition, const char *what) {
  if (condition) return;
  std::cerr << "FAIL: " << what << "\n";
  ++failures;
}

const char *const kScene = R"X3D(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Immersive" version="4.0">
  <Scene>
    <Viewpoint DEF="Front" description="Front" position="0 0 10"/>
    <Viewpoint DEF="Side" description="Side" position="10 0 0" orientation="0 1 0 1.5708"/>
    <PointLight location="0 5 5"/>
    <TimeSensor DEF="Clock" cycleInterval="4" loop="true"/>
    <PositionInterpolator DEF="Path" key="0 1" keyValue="0 0 0 0 4 0"/>
    <Transform DEF="Mover">
      <TouchSensor DEF="Touch" description="Press me"/>
      <Shape>
        <Appearance><Material/><ImageTexture url='"brick.png"'/></Appearance>
        <Box/>
      </Shape>
    </Transform>
    <Group DEF="Props"/>
    <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Path" toField="set_fraction"/>
    <ROUTE fromNode="Path" fromField="value_changed" toNode="Mover" toField="set_translation"/>
  </Scene>
</X3D>)X3D";

std::unique_ptr<sdk::RuntimeSession> open(sdk::SessionOptions options = {}) {
  return sdk::RuntimeSession::create(sdk::parseDocument(kScene, sdk::Encoding::XML),
                                     std::move(options));
}

// --8<-- [start:renderer]
// Stands in for a host renderer: one draw per item, one upload per mesh.
struct Renderer {
  struct Draw {
    sdk::GeomId mesh;
    sdk::Mat4 model;
    sdk::MaterialDesc material;
    std::vector<std::size_t> lights; // indices into snapshotLights()
  };
  std::map<sdk::RenderItemId, Draw> draws;
  std::vector<sdk::RenderItemId> order; // draw in this order, not by ID
  sdk::CameraDesc camera;
  std::vector<sdk::LightDesc> lights;

  void apply(sdk::SceneExtractor &scene, const sdk::RenderDelta &delta) {
    // 1. Removals first: an added item can reuse a removed ID.
    for (sdk::RenderItemId id : delta.removed) draws.erase(id);

    // 2. New items. Copy what you need: item() is valid until the next change.
    for (sdk::RenderItemId id : delta.added) {
      const sdk::RenderItem &item = scene.item(id);
      draws[id] = {item.geometry, item.worldTransform, item.material,
                   scene.lightsOf(id)};
    }

    // 3. Changes to items that stay.
    for (sdk::RenderItemId id : delta.updatedTransform)
      draws[id].model = scene.item(id).worldTransform;
    for (sdk::RenderItemId id : delta.updatedGeometry)
      draws[id].mesh = scene.item(id).geometry;
    for (sdk::RenderItemId id : delta.updatedMaterial)
      draws[id].material = scene.item(id).material;

    // 4. Scene-level values.
    order = scene.placementOrder();
    if (delta.cameraChanged) camera = scene.camera();
    if (delta.lightsChanged) {
      lights = scene.snapshotLights();
      for (auto &[id, draw] : draws)
        draw.lights = scene.lightsOf(id); // indices can shift
    }
  }
};
// --8<-- [end:renderer]

void frameLoop() {
  Renderer renderer;
  double now = 0;
  int frames = 3;
  // --8<-- [start:frame-loop]
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(kScene, sdk::Encoding::XML));
  renderer.apply(session->extractor(), session->fullSnapshot());

  while (frames-- > 0) {
    session->tick(now);
    renderer.apply(session->extractor(), session->delta());
    now += 1.0 / 60.0;
  }
  // --8<-- [end:frame-loop]
  check(renderer.draws.size() == 1, "one draw");
  const auto &draw = renderer.draws.begin()->second;
  check(draw.lights.size() == 1 && renderer.lights.size() == 1, "one light reaches it");
  std::string error;
  const auto *mover = session->findByPath(*sdk::parseNodePath("Mover", error));
  check(draw.model.m == session->context().worldTransform(mover).m, "the last transform arrived");
}

void resources() {
  int decodes = 0;
  const auto decodeFromCache = [&](const std::string &url, const std::string &) {
    check(url == "brick.png", "the authored url");
    ++decodes;
    return decodes == 1 ? nullptr
                        : std::make_shared<sdk::TexturePixels>(
                              sdk::TexturePixels{2, 1, std::vector<std::uint8_t>(8, 255)});
  };
  // --8<-- [start:texture-resolver]
  sdk::SessionOptions options;
  options.baseUrl = "scenes/";
  options.textureResolverWithBase = [&](const std::string &url,
                                          const std::string &base) {
    std::shared_ptr<sdk::TexturePixels> image = decodeFromCache(url, base);
    // Pending: the item draws untextured and the next delta() asks again.
    if (!image) return sdk::TexturePixelResult::makePending();
    return sdk::TexturePixelResult::makeReady(std::move(*image));
  };
  // --8<-- [end:texture-resolver]
  auto session = open(std::move(options));
  const auto first = session->fullSnapshot();
  const auto pixels = [&] {
    return session->extractor().item(first.added.at(0)).material.textures.at(0).resolvedPixels;
  };
  check(pixels().pending(), "the first answer was Pending");
  session->tick(0);
  const auto delta = session->delta();
  check(pixels().ready() && delta.updatedMaterial.size() == 1, "the texture arrived with a delta");
}

void sceneMenu() {
  auto session = open();
  session->tick(0);
  std::vector<std::string> menu;
  // --8<-- [start:viewpoint-menu]
  sdk::X3DExecutionContext &context = session->context();
  std::vector<sdk::NodeId> targets;
  for (const sdk::ViewpointDesc &viewpoint : context.sceneViewpoints()) {
    if (!viewpoint.listed) continue; // hidden by a ViewpointGroup
    menu.push_back((viewpoint.bound ? "* " : "  ") + viewpoint.description);
    targets.push_back(viewpoint.id);
  }

  // The user picked the second entry. The bind happens in the next tick.
  // nodeById() is null once the node left the scene.
  if (sdk::X3DNode *chosen = session->nodeById(targets[1]))
    context.postEvent(chosen, "set_bind", true);
  // --8<-- [end:viewpoint-menu]
  check(menu == std::vector<std::string>{"* Front", "  Side"}, "menu");
  session->tick(0.1);
  check(session->navigationState().boundViewpoint == 1, "bound the second viewpoint");
}

void pointer() {
  sdk::SessionOptions options;
  options.interaction.pointingSensors = true;
  auto session = open(std::move(options));
  session->context().setSurface({800, 600});
  session->fullSnapshot();
  session->tick(0);
  const int widthPx = 800, heightPx = 600;
  const float cursorX = 400, cursorY = 300;
  // --8<-- [start:pointer]
  // cursorY counts up from the bottom of the window.
  const sdk::Ray ray = sdk::cameraRay(session->extractor().camera(),
                                      {0, 0, widthPx, heightPx}, cursorX, cursorY);
  session->context().setPointer(ray);
  session->context().setPointerPresent(true);

  const sdk::RuntimeSession::PointerTarget target = session->pointerTarget();
  const bool showHand = target.sensor || target.anchor;

  for (const sdk::PickHit &hit : session->pickAll(ray).hits) {
    // hit.itemId names the drawn placement, hit.point the world position.
    std::cout << "item " << hit.itemId << " at distance " << hit.distance << "\n";
  }
  // --8<-- [end:pointer]
  check(target.hit && showHand, "the cursor is over the TouchSensor");
  check(session->pickAll(ray).hits.size() == 1, "one surface under the cursor");
}

void clickAndWalk() {
  sdk::SessionOptions options;
  options.interaction.pointingSensors = true;
  options.interaction.navigation = true;
  auto session = open(std::move(options));
  double now = 0;
  session->tick(now);
  session->fullSnapshot();
  const float mouseX = 400, mouseY = 300;
  std::vector<double> clicks;
  // --8<-- [start:click-and-walk]
  sdk::X3DExecutionContext &world = session->context();
  world.setSurface({800, 600}); // the window, again when its size changes
  const auto button = session->findDef("Touch");
  world.observe(button.get(), "touchTime", [&](const auto &) {
    clicks.push_back(sdk::readField<x3d::core::SFTime>(*button, "touchTime").value_or(0));
  });

  for (const bool pressed : {true, false}) {
    sdk::RuntimeSession::WindowPointer mouse;
    mouse.x = mouseX; // from the window's top left corner
    mouse.y = mouseY;
    mouse.button = pressed;
    session->setPointer(mouse);
    session->tick(now += 1.0 / 60);
  }

  world.keys().setKey(sdk::NavigationSystem::kKeyForward, true); // W went down
  session->tick(now += 1.0 / 60);
  session->tick(now += 1.0 / 60);
  world.keys().setKey(sdk::NavigationSystem::kKeyForward, false);
  // --8<-- [end:click-and-walk]
  check(clicks.size() == 1, "one click");
  check(session->extractor().camera().viewMatrix.m[14] > -10, "the viewer came closer");
}

void fields() {
  auto session = open();
  std::vector<float> heights;
  std::string error;
  // --8<-- [start:fields]
  sdk::X3DExecutionContext &context = session->context();
  sdk::X3DNode *mover = session->findByPath(*sdk::parseNodePath("Mover", error));
  sdk::X3DNode *clock = session->findByPath(*sdk::parseNodePath("Clock", error));

  // Hear every write to one field, whoever makes it.
  const auto listener = context.observe(
      mover, "translation",
      [&](const sdk::X3DExecutionContext::FieldEvent &event) {
        heights.push_back(std::any_cast<const x3d::core::SFVec3f &>(event.value).y);
      });

  // Change storage now. A wrong name or type is reported, never ignored.
  const sdk::FieldWriteResult written =
      context.writeField(mover, "scale", x3d::core::SFVec3f{2, 2, 2});
  if (written != sdk::FieldWriteResult::Ok)
    std::cerr << "scale: " << sdk::fieldWriteResultName(written) << "\n";

  // Send an input event instead; the next tick delivers it.
  context.postEvent(clock, "set_enabled", false);

  session->tick(1.0);
  context.removeListener(listener);
  // --8<-- [end:fields]
  check(written == sdk::FieldWriteResult::Ok, "wrote scale");
  check(context.writeField(mover, "scale", 2.0) == sdk::FieldWriteResult::TypeMismatch,
        "a wrong type is reported");
  check(!heights.empty(), "observed the translation");
  check(sdk::readField<bool>(*clock, "enabled") == false, "the event arrived");
}

void sceneEdits() {
  auto session = open();
  Renderer renderer;
  renderer.apply(session->extractor(), session->fullSnapshot());
  std::string error;
  sdk::X3DNode *props = session->findByPath(*sdk::parseNodePath("Props", error));
  bool refused = false;
  // --8<-- [start:scene-edits]
  const auto nodes = session->createNodes(
      "<Transform translation='3 0 0'><Shape><Sphere/></Shape></Transform>");
  session->insertNode(props, "children", 0, nodes.front());

  try {
    session->insertNode(props, "childern", 0, nodes.front());
  } catch (const sdk::SceneEditError &refusal) { // the scene is unchanged
    refused = refusal.kind == sdk::SceneEditError::Kind::UnknownField;
  }

  session->tick(0.1); // the new sphere is in this tick's delta
  renderer.apply(session->extractor(), session->delta());

  session->removeNode(props, "children", 0);
  // --8<-- [end:scene-edits]
  check(refused, "a misspelt field is refused");
  check(renderer.draws.size() == 2, "the sphere was drawn");
  check(renderer.order.size() == 2, "both are in drawing order");
  session->tick(0.2);
  renderer.apply(session->extractor(), session->delta());
  check(renderer.draws.size() == 1, "the sphere is gone");
}

void batchEdit() {
  auto session = open();
  // --8<-- [start:batch-edit]
  using Edit = x3d::sdk::SceneEdit;
  const auto shelf = session->createNodes("<Transform translation='0 2 0'/>").front();
  const auto ball = session->createNodes("<Shape><Sphere/></Shape>").front();

  // Both edits are made, or neither: the second needs the first.
  const std::vector<Edit> edits{
      {.kind = Edit::Kind::Insert, .node = shelf}, // among the root nodes
      {.kind = Edit::Kind::Insert, .node = ball, .into = shelf, .field = "children"},
  };
  session->editScene(edits);

  const std::string saved = session->writeScene(); // XML, with both nodes
  // --8<-- [end:batch-edit]
  check(session->placements(ball).size() == 1, "the ball stands on the shelf");
  check(saved.find("<Sphere") != std::string::npos, "the text has the ball");
}

void nodeInspection() {
  auto session = open();
  std::vector<std::string> labels;
  // --8<-- [start:node-inspection]
  sdk::forEachNode(session->scene(), [&](sdk::X3DNode *node) {
    if (node->nodeTypeName() == "TouchSensor")
      labels.push_back(sdk::readField<x3d::core::SFString>(*node, "description")
                           .value_or(""));
  });
  // --8<-- [end:node-inspection]
  check(labels == std::vector<std::string>{"Press me"}, "found the TouchSensor");
}

void meshes() {
  auto session = open();
  const auto first = session->fullSnapshot();
  std::size_t vertices = 0;
  // --8<-- [start:item-mesh]
  for (sdk::RenderItemId id : first.added) {
    const sdk::RenderItem &item = session->extractor().item(id);
    if (item.geometry_ext.is_packed()) {
      const sdk::PackedMesh &packed = *item.geometry_ext.packed; // host-supplied buffers
      vertices += packed.vertex_count;
      continue;
    }
    const sdk::MeshData &mesh = *item.mesh; // never null; empty for a packed item
    vertices += mesh.positions.size();      // normals and texcoords are parallel to it
  }
  // --8<-- [end:item-mesh]
  check(vertices == 24 || vertices == 36, "a box");
}

} // namespace

int main() {
  frameLoop();
  resources();
  sceneMenu();
  pointer();
  clickAndWalk();
  fields();
  sceneEdits();
  batchEdit();
  nodeInspection();
  meshes();
  if (failures) return 1;
  std::cout << "reference examples ok\n";
  return 0;
}
