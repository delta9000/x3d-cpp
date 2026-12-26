// Report trees at least 10 cm in diameter per hectare. The inventory
// linked to this quadrat encodes one trunk diameter in cm per byte.
#include "x3d/nodes/GeoMetadata.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto forest = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape DEF="Plot"><Box size="20 .01 25"/></Shape>
    <GeoMetadata DEF="Census" load="false" url='"survey" "backup"'>
      <Shape containerField="data" USE="Plot"/>
    </GeoMetadata>
  </Scene></X3D>)";
  auto doc = sdk::parseDocument(forest, sdk::Encoding::XML, "memory://forest");
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  std::vector<std::string> requests;
  bool closed = false;
  sdk::SceneExtractor view(
      ctx, doc.scene, {}, {}, {}, "memory://forest",
      [&](const sdk::ResourceRequest &q) {
        if (q.kind != sdk::AssetKind::Metadata ||
            q.baseUrl != "memory://forest" || q.candidates != 2)
          return sdk::AssetResult::makeFailed();
        requests.push_back(q.url);
        if (q.candidate == 0)
          return closed ? sdk::AssetResult::makeFailed()
                        : sdk::AssetResult::makePending();
        return sdk::AssetResult::makeReady({9, 10, 17, 6, 13, 28});
      });
  if (view.fullSnapshot().added.size() != 1)
    return 1;
  auto record = view.geoMetadata().at(0);
  auto *sensor = doc.scene.defs.at("Census").get();
  if (!record.node || record.data.size() != 1 ||
      record.data.front() != doc.scene.defs.at("Plot").get())
    return 1;
  std::size_t chosen = 0;
  auto resolve = [&] { return view.resolveGeoMetadata(*record.node, &chosen); };
  if (!resolve().pending() || chosen != 2 || !requests.empty())
    return 1;
  if (ctx.writeField(sensor, "load", true) != sdk::FieldWriteResult::Ok ||
      !resolve().pending() || chosen != 0 || requests.size() != 1)
    return 1;
  closed = true;
  const auto data = resolve();
  if (!data.ready() || chosen != 1 ||
      requests != std::vector<std::string>{"survey", "survey", "backup"})
    return 1;
  const auto count = std::count_if(data.bytes.begin(), data.bytes.end(),
                                   [](auto cm) { return cm >= 10; });
  auto size = view.sceneWorldBounds().size();
  const double density = static_cast<double>(count) * 10000 / (size.x * size.z);
  std::cout << count << " trees in " << size.x * size.z << " m^2, " << density
            << " trees/ha\n";
  return count == 4 && density == 80 ? 0 : 1;
}
