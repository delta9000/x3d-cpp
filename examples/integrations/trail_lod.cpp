// A park kiosk shows the footbridge as a straight line from afar. As a
// visitor approaches, replace it with both surveyed legs around the bend.
#include "AssetDocumentResolvers.hpp"
#include "x3d/nodes/GeoLOD.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
namespace {
constexpr auto park = R"(<X3D profile="Full" version="4.0"><Scene>
  <Viewpoint DEF="Visitor" position="0 0 30"/>
  <GeoLOD DEF="Bridge" center="47.6 -122.3 0" range="15"
      child1Url='"west.x3d"' child2Url='"live.x3d" "backup.x3d"'>
    <GeoOrigin containerField="geoOrigin" geoCoords="47.6 -122.3 0" rotateYUp="true"/>
    <Shape containerField="rootNode"><IndexedLineSet coordIndex="0 1 -1">
      <Coordinate point="-4 0 0 4 0 0"/>
    </IndexedLineSet></Shape>
  </GeoLOD>
</Scene></X3D>)";

sdk::AssetResult leg(const std::string &points) {
  auto xml = R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Shape><IndexedLineSet coordIndex="0 1 -1"><Coordinate point=")" +
             points + R"("/></IndexedLineSet></Shape></Scene></X3D>)";
  return sdk::AssetResult::makeReady({xml.begin(), xml.end()});
}
} // namespace

int main() try {
  bool offline = false;
  int polls = 0, backups = 0;
  auto loaders = x3d::codec::assetResolversFrom(
      [&](const std::string &url, sdk::AssetKind kind) {
        if (kind == sdk::AssetKind::Inline) {
          if (url == "memory://park/west.x3d")
            return leg("-4 0 0 0 0 -3");
          if (url == "memory://park/live.x3d") {
            ++polls;
            return offline ? sdk::AssetResult::makeFailed()
                           : sdk::AssetResult::makePending();
          }
          if (url == "memory://park/backup.x3d") {
            ++backups;
            return leg("0 0 -3 4 0 0");
          }
        }
        throw std::runtime_error("unexpected request for " + url);
      });
  sdk::SessionOptions options;
  options.baseUrl = "memory://park";
  options.inlineResolver = loaders.inlineScene;
  auto doc = sdk::parseDocument(park, sdk::Encoding::XML, options.baseUrl,
                                loaders.proto, loaders.inlineScene);
  auto session =
      sdk::RuntimeSession::create(std::move(doc), std::move(options));
  const auto eye = session->scene().resolve("Visitor");
  const auto *lod = dynamic_cast<const x3d::nodes::GeoLOD *>(
      session->scene().resolve("Bridge").get());
  if (!eye || !lod)
    throw std::runtime_error("missing viewpoint or bridge");
  double now = 0;
  session->tick(now);
  std::cout << "distance_m,level,bridge_m,live_polls,backup_loads\n";
  const auto visit = [&](float z, int level, int loads) {
    if (session->context().writeField(eye.get(), "position",
                                      x3d::core::SFVec3f{0, 0, z}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("visitor position rejected");
    session->tick(++now);
    const auto frame = session->fullSnapshot();
    double length = 0;
    for (auto id : frame.added) {
      const auto &mesh = session->extractor().item(id).mesh;
      if (!mesh || mesh->topology != sdk::Topology::Lines ||
          mesh->indices.size() != 2)
        throw std::runtime_error("expected one segment per bridge leg");
      const auto a = mesh->positions.at(mesh->indices[0]);
      const auto b = mesh->positions.at(mesh->indices[1]);
      length += std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
    }
    std::cout << z << ',' << lod->getLevel_changed() << ',' << length << ','
              << polls << ',' << backups << '\n';
    // The survey has two 3-4-5 triangles. A partial handover would show 5 m.
    if (lod->getLevel_changed() != level || length != (level ? 10 : 8) ||
        backups != loads)
      throw std::runtime_error("incorrect bridge detail at " +
                               std::to_string(z) + " m");
  };
  visit(15, 0, 0);
  if (polls)
    throw std::runtime_error("prefetched at the range boundary");
  visit(14, 0, 0);
  if (!polls)
    throw std::runtime_error("missing request inside range");
  offline = true;
  visit(13, 1, 1);
  visit(15, 0, 1);
  visit(14, 1, 2);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Trail map failed: " << e.what() << '\n';
  return 1;
}
