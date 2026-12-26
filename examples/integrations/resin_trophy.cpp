// Plan a rectangular resin trophy around a floating metal plaque. Only
// the mould and insert envelopes are needed for this cutaway preview.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
using namespace x3d::core;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <RigidBodyCollection DEF="Mould" visible="false" bboxDisplay="true" bboxCenter=".05 .025 .01" bboxSize=".1 .05 .02">
  <MetadataFloat containerField="metadata" name="cover" reference="urn:trophy:mm" value="4"/>
  <RigidBody DEF="Plaque" containerField="bodies" visible="false" bboxDisplay="true"
   bboxCenter=".055 .025 .012" bboxSize=".08 .03 .01"/>
 </RigidBodyCollection></Scene></X3D>)",
                         sdk::Encoding::XML));
  session->tick(0);
  const auto &defs = session->scene().defs;
  auto mould = defs.at("Mould"), plaque = defs.at("Plaque");
  if (sdk::readField<bool>(*mould, "visible").value() ||
      sdk::readField<bool>(*plaque, "visible").value() ||
      !session->fullSnapshot().added.empty())
    return 1;
  auto boxes = session->extractor().boundingBoxDisplays();
  std::cout << "Displayed boxes " << boxes.size() << '\n';
  // The collection is placed. Retrieve its nested physics body directly.
  const auto &insert = dynamic_cast<const x3d::nodes::RigidBody &>(*plaque);
  if (boxes.size() != 1 || boxes[0].node != mould.get() ||
      !insert.getBboxDisplay())
    return 1;
  auto spec = sdk::readField<SFNode>(*mould, "metadata").value();
  const double minimum = sdk::readField<MFFloat>(*spec, "value").value().at(0);
  auto volume = [](SFVec3f size) { return 1e6 * size.x * size.y * size.z; };
  auto a = boxes[0].center, b = insert.getBboxCenter(), m = boxes[0].size,
       p = insert.getBboxSize();
  const double resin = volume(m) - volume(p);
  const double cover = 1000 * std::min({(m.x - p.x) / 2 - std::abs(a.x - b.x),
                                        (m.y - p.y) / 2 - std::abs(a.y - b.y),
                                        (m.z - p.z) / 2 - std::abs(a.z - b.z)});
  std::cout << resin << " mL fill, thinnest wall " << cover << " mm, required "
            << minimum << " mm\n";
  if (session->context().postEvent(mould.get(), "set_bboxDisplay", false) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  session->tick(1);
  return !(std::abs(resin - 76) < .001 && std::abs(cover - 3) < .001 &&
           cover < minimum &&
           session->extractor().boundingBoxDisplays().empty() &&
           insert.getBboxDisplay());
}
