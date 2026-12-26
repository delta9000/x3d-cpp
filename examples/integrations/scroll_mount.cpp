// Cut a backing for a Japanese scroll with a blank dedication column.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto scroll = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Text DEF="Poem" string='"月光" "" "松風"' length="0.08 0.12 0.06">
      <FontStyle horizontal="false" leftToRight="false" topToBottom="true"
        language="ja" size="0.04" spacing="1.5" justify='"BEGIN" "FIRST"'/>
    </Text></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto poem = scroll->scene().defs.at("Poem");
  scroll->tick(0);
  const auto id = scroll->fullSnapshot().added.at(0);
  const auto &mesh = scroll->extractor().item(id).mesh;
  if (!mesh || mesh->positions.size() != 16)
    return 1;
  sdk::Aabb ink;
  for (auto p : mesh->positions)
    ink.expand(p);
  const auto block =
      sdk::readField<x3d::core::SFVec2f>(*poem, "textBounds").value();
  const auto columns =
      sdk::readField<x3d::core::MFVec2f>(*poem, "lineBounds").value();
  const auto close = [](float metres, int mm) {
    return std::abs(metres * 1000 - mm) < 0.01f;
  };
  // The blank column extends 40 mm beyond the printed cells.
  if (columns.size() != 3 || !close(columns[1].y, 120) ||
      !close(ink.size().y, 80) || !close(block.x, 160) ||
      !close(block.y, 120) || !close(ink.max.x, 0) ||
      !close(mesh->positions[0].x - mesh->positions[8].x, 120))
    return 2;
  const float border = 10;
  std::cout << "Backing " << block.x * 1000 + 2 * border << " by "
            << block.y * 1000 + 2 * border << " mm, spare depth "
            << (block.y - ink.size().y) * 1000 << " mm\n";

  // Fill the dedication later without changing the backing.
  if (scroll->context().postEvent(
          poem.get(), "set_string",
          x3d::core::MFString{"月光", "春の夜", "松風"}) !=
      sdk::FieldWriteResult::Ok)
    return 3;
  scroll->tick(1);
  const auto update = scroll->delta();
  if (update.updatedGeometry.size() != 1 ||
      update.updatedGeometry.front() != id)
    return 4;
  const auto &complete = scroll->extractor().item(id).mesh;
  return !complete || complete->positions.size() != 28 ||
         !close(complete->positions.at(16).y, -120);
}
