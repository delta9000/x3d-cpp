// examples/02_extract_render_feed.cpp
// extract → feed-a-renderer, headless, using only the x3d::sdk façade.
//
// The steps of a renderer that drives the context itself: load a scene, build
// an execution context, take a full snapshot, "upload" each RenderItem, then
// tick and read what changed. Instead of issuing GL/Vulkan calls it prints what
// a renderer would consume. x3d::sdk::RuntimeSession does the same wiring in
// one call (examples/embed_minimal/main.cpp).
//
// Run: x3d_example_02_extract_render_feed [path/to/scene]
#include "x3d/extract.hpp"

#include <exception>
#include <iostream>
#include <string>

namespace sdk = x3d::sdk;

static const char *kInlineScene = R"X3D(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0">
  <Scene>
    <Viewpoint position="0 0 12"/>
    <DirectionalLight direction="0 -1 -1" intensity="0.8"/>
    <Transform translation="-2 0 0">
      <Shape>
        <Appearance><Material diffuseColor="0.9 0.2 0.2"/></Appearance>
        <Box size="2 2 2"/>
      </Shape>
    </Transform>
    <Transform DEF="Ball" translation="2 0 0">
      <Shape>
        <Appearance><Material diffuseColor="0.2 0.2 0.9"/></Appearance>
        <Sphere radius="1.2"/>
      </Shape>
    </Transform>
    <TimeSensor DEF="Clock" cycleInterval="2" loop="true"/>
    <PositionInterpolator DEF="Path" key="0 0.5 1" keyValue="2 0 0  2 2 0  2 0 0"/>
    <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Path" toField="set_fraction"/>
    <ROUTE fromNode="Path" fromField="value_changed" toNode="Ball" toField="translation"/>
  </Scene>
</X3D>)X3D";

static const char *topoName(sdk::Topology t) {
  switch (t) {
  case sdk::Topology::Triangles: return "Triangles";
  case sdk::Topology::Lines:     return "Lines";
  case sdk::Topology::Points:    return "Points";
  }
  return "?";
}

int main(int argc, char **argv) {
  // 1. Load.
  sdk::X3DDocument doc;
  try {
    doc = (argc > 1) ? sdk::parseFile(argv[1])
                     : sdk::parseDocument(kInlineScene, sdk::Encoding::XML);
  } catch (const std::exception &e) {
    std::cerr << "Load failed: " << e.what() << "\n";
    return 1;
  }

  // 2. Wire the runtime: index the graph, resolve ROUTEs and attach the
  //    built-in behaviors (TimeSensors, interpolators, ...).
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  const auto routes = ctx.buildFrom(doc.scene);
  if (!routes.rejected.empty())
    std::cerr << routes.rejected.size() << " ROUTE(s) could not be wired\n";
  x3d::runtime::attachStandardRuntime(doc.scene, ctx);
  ctx.tick(0.0);

  // 3. Full snapshot — this is the consumer's "upload everything" frame.
  //    MeshBuildOptions lets a renderer pick tessellation density.
  sdk::MeshBuildOptions opts;
  opts.sphereRings = 24;
  opts.sphereSegments = 24;
  sdk::SceneExtractor ex(ctx, doc.scene, opts);
  sdk::RenderDelta frame0 = ex.fullSnapshot();

  std::cout << "== Snapshot: " << frame0.added.size() << " render item(s) ==\n";
  for (sdk::RenderItemId id : frame0.added) {
    const sdk::RenderItem &ri = ex.item(id);
    const sdk::MeshData &m = *ri.mesh;
    const auto color = ri.material.toRGBA();
    const auto origin = ri.worldTransform.transformPoint({0, 0, 0});
    std::cout << "  item #" << id << " : " << topoName(m.topology)
              << "  verts=" << m.positions.size()
              << " idx=" << m.indices.size()
              << " normals=" << (m.hasNormals ? "y" : "n")
              << "  color=(" << color.r << "," << color.g << "," << color.b
              << ")  at=(" << origin.x << "," << origin.y << "," << origin.z
              << ")\n";
  }

  // 4. Camera + lights + scene bounds (per-frame descriptors).
  sdk::CameraDesc cam = ex.camera();
  std::cout << "\nCamera fov=" << cam.fieldOfView << " near=" << cam.nearPlane
            << " far=" << cam.farPlane << "\n";
  auto lights = ex.lights();
  std::cout << "Lights: " << lights.size() << "\n";
  sdk::Aabb b = ex.sceneWorldBounds();
  if (b.empty)
    std::cout << "World bounds: empty\n";
  else
    std::cout << "World bounds: (" << b.min.x << "," << b.min.y << "," << b.min.z
              << ") to (" << b.max.x << "," << b.max.y << "," << b.max.z << ")\n";

  // 5. The per-frame loop: tick, then read one delta. Only the moving ball
  //    changes, so each frame re-uploads one matrix.
  std::cout << "\n";
  for (int frame = 1; frame <= 3; ++frame) {
    const double now = frame / 60.0; // seconds
    ctx.tick(now);
    const sdk::RenderDelta d = ex.delta();
    std::cout << "Delta of frame " << frame << ": added=" << d.added.size()
              << " removed=" << d.removed.size()
              << " updatedTransform=" << d.updatedTransform.size()
              << " updatedGeometry=" << d.updatedGeometry.size()
              << " updatedMaterial=" << d.updatedMaterial.size() << "\n";
  }

  std::cout << "\nOK\n";
  return 0;
}
