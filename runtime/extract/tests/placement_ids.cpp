// Process boundary probe for placement IDs. With a file, replay a 180 m walk.
#include "x3d/session.hpp"

#include <iostream>
#include <string>

namespace sdk = x3d::sdk;

int main(int argc, char **argv) {
  const bool fixture = argc == 1;
  std::string xml = "<X3D profile='Immersive' version='4.0'><Scene>";
  for (int i = 0; i < 32; ++i)
    xml += "<LOD DEF='L" + std::to_string(i) +
           "' range='5'><Shape><Box/></Shape><Shape><Sphere/></Shape></LOD>";
  xml += "</Scene></X3D>";
  auto session = sdk::RuntimeSession::create(
      fixture ? sdk::parseDocument(xml, x3d::codec::Encoding::XML) : sdk::parseFile(argv[1]));
  auto &ctx = session->context();
  auto dump = [&](const sdk::RenderDelta &d) {
    for (auto ids : {&d.added, &d.removed, &d.updatedTransform, &d.updatedGeometry,
                     &d.updatedSkinPose, &d.updatedMaterial}) {
      std::cout << '|';
      for (auto id : *ids) std::cout << id << ',';
    }
    std::cout << '|' << d.cameraChanged << d.backgroundChanged << d.fogChanged
              << d.lightsChanged << d.truncated << '\n';
    // A permutation of freshly allocated IDs can leave the sorted lists identical.
    for (auto id : d.added) {
      const auto &item = session->extractor().item(id);
      std::cout << id;
      for (auto node : item.path) std::cout << '/' << node->getDEF();
      for (auto value : item.worldTransform.m) std::cout << ' ' << std::hexfloat << value;
      std::cout << '\n';
    }
  };
  const auto start = fixture ? x3d::runtime::Mat4::identity() : ctx.boundViewpointWorldPose();
  ctx.setViewerWorldPose(start);
  auto first = session->fullSnapshot();
  if (fixture && first.added.size() != 32) return 1;
  dump(first);
  for (int i = 1; i <= (fixture ? 2 : 600); ++i) {
    const float z = fixture ? (i == 1 ? 10.f : 0.f) : -0.3f * i;
    ctx.setViewerWorldPose(start * x3d::runtime::Mat4::translation({0, 0, z}));
    session->tick(i / 90.);
    auto delta = session->delta();
    if (fixture && (delta.added.size() != 32 || delta.removed.size() != 32)) return 2;
    dump(delta);
  }
}
