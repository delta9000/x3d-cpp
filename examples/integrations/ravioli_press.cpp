// Estimate dough for the two faces of one raviolo, ignoring trim.
// Local die coordinates are centimetres. The mesh cache keeps a copy
// of the first profile for comparison after the tool is reshaped.
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
float squareCm(const sdk::MeshRef &mesh) {
  float area = 0;
  for (size_t i = 0; i < mesh->indices.size(); i += 3) {
    const auto a = mesh->positions.at(mesh->indices.at(i));
    const auto b = mesh->positions.at(mesh->indices.at(i + 1));
    const auto c = mesh->positions.at(mesh->indices.at(i + 2));
    area += std::abs((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)) / 2;
  }
  return area;
}

int main() {
  constexpr auto sheets = R"(<X3D profile="Full" version="4.1"><Scene>
    <Transform scale=".01 .01 .01">
      <Shape DEF="Sheet"><QuadSet solid="false" ccw="true" normalPerVertex="false">
        <Coordinate DEF="Die" point="0 0 0  6 0 0  6 4 0  0 4 0"/>
      </QuadSet></Shape>
      <Transform translation="0 0 1"><Shape USE="Sheet"/></Transform>
    </Transform>
  </Scene></X3D>)";
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(sheets, sdk::Encoding::XML));
  const auto &feed = s->extractor();
  auto ids = s->fullSnapshot().added;
  auto *die = s->scene().defs.at("Die").get();
  if (ids.size() != 2 || feed.geomDepsOf(die).size() != 2)
    return 1;
  const auto square = feed.item(ids[0]).mesh;
  const auto key = feed.item(ids[0]).geometry;
  if (square != feed.item(ids[1]).mesh || squareCm(square) != 24)
    return 2;
  const x3d::core::MFVec3f taper{{0, 0, 0}, {6, 0, 0}, {5, 4, 0}, {1, 4, 0}};
  if (s->context().writeField(die, "point", taper) != sdk::FieldWriteResult::Ok)
    return 3;
  s->tick(1);
  const auto update = s->delta();
  if (update.updatedGeometry.size() != 2 || update.replacement)
    return 4;
  const auto &a = feed.item(ids[0]), &b = feed.item(ids[1]);
  if (a.geometry == key || a.geometry != b.geometry || a.mesh != b.mesh ||
      a.mesh == square)
    return 5;
  const auto used = squareCm(a.mesh) + squareCm(b.mesh);
  const auto saved = 2 * squareCm(square) - used;
  std::cout << "Both wrappers " << used << " cm^2, saved " << saved
            << " cm^2 per raviolo\n";
  return used != 40 || saved != 8;
}
