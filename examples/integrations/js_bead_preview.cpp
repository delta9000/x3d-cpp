// Adjust a glass bead preview to the measured frame rate. Leave the mesh
// alone in the middle band so small changes do not keep rebuilding it.
#include "QuickJsBackend.hpp"
#include "x3d/sdk.hpp"

#include <cstddef>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape>
      <Appearance><Material diffuseColor='0.2 0.6 0.8' transparency='0.3'/></Appearance>
      <Sphere radius='0.005'/>
    </Shape>
    <Script DEF='Detail'>
      <![CDATA[ecmascript:
        function prepareEvents() {
          var fps = Browser.currentFrameRate;
          if (fps > 0 && fps < 12) Browser.setBrowserOption("PrimitiveQuality","Low");
          if (fps >= 30) Browser.setBrowserOption("PrimitiveQuality","High");
        }
      ]]>
    </Script>
  </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::SessionOptions options;
  options.meshOptions.sphereRings = 12;
  options.meshOptions.sphereSegments = 24;
  options.scripts.engines.push_back(
      std::make_shared<x3d::runtime::QuickJsBackend>());
  auto preview = sdk::RuntimeSession::create(std::move(doc), options);
  preview->tick(0);
  const auto initial = preview->fullSnapshot();
  if (initial.added.size() != 1)
    return 1;
  const auto bead = initial.added.front();
  auto triangles = [&] {
    return preview->extractor().item(bead).mesh->indices.size() / 3;
  };
  // Two triangles per longitude per interior band, one at either pole.
  if (triangles() != 528)
    return 1;
  struct Frame {
    double fps;
    std::string quality;
    std::size_t faces, updates;
  };
  double now = 0;
  for (const auto &f : std::vector<Frame>{{8, "Low", 120, 1},
                                          {16, "Low", 120, 0},
                                          {32, "High", 2208, 1},
                                          {16, "High", 2208, 0}}) {
    now += 1 / f.fps;
    preview->tick(now);
    auto delta = preview->delta();
    const auto mode =
        preview->context().browser().option("PrimitiveQuality").value();
    std::cout << f.fps << " fps, " << mode << " detail, " << triangles()
              << " triangles\n";
    if (mode != f.quality || triangles() != f.faces ||
        delta.updatedGeometry.size() != f.updates)
      return 1;
  }
}
