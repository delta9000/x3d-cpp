// How far can a ball centre stray from the middle of a portable futsal goal?
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto court = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <StaticGroup DEF="Frame" visible="false" bboxDisplay="true" bboxCenter="0 1.04 0" bboxSize="3.16 2.08 .08">
      <MetadataFloat name="ball_diameter_m" reference="urn:indoor:practice" value=".2" containerField="metadata"/>
      <Transform translation="-1.54 1 0"><Shape DEF="Post"><Box size=".08 2 .08"/></Shape></Transform>
      <Transform DEF="Right" translation="1.54 1 0"><Shape USE="Post"/></Transform>
      <Transform translation="0 2.04 0"><Shape><Box size="3.16 .08 .08"/></Shape></Transform>
    </StaticGroup>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  if (!court->fullSnapshot().added.empty())
    return 1;
  const auto &defs = court->scene().defs;
  auto &ctx = court->context();
  // Reject moving just one upright in the rigid frame.
  if (ctx.postEvent(defs.at("Right").get(), "translation",
                    x3d::core::SFVec3f{1, 1, 0}) !=
          sdk::FieldWriteResult::Filtered ||
      ctx.postEvent(defs.at("Frame").get(), "visible", true) !=
          sdk::FieldWriteResult::Ok)
    return 2;
  court->tick(1);
  const auto delta = court->delta();
  const auto &feed = court->extractor();
  const auto frame = feed.boundingBoxDisplays().at(0);
  const auto record =
      sdk::readField<x3d::core::SFNode>(*frame.node, "metadata").value();
  const auto diameter =
      sdk::readField<x3d::core::MFFloat>(*record, "value").value().at(0);
  float left = -frame.size.x / 2, right = frame.size.x / 2;
  for (auto id : delta.added) {
    const auto &item = feed.item(id);
    if (item.path.back() != defs.at("Post").get())
      continue;
    auto box = feed.localBounds(id).transformed(item.worldTransform);
    if (box.center().x < 0)
      left = box.max.x;
    else
      right = box.min.x;
  }
  const double limit = (right - left - diameter) / 2;
  const auto floor = frame.center.y - frame.size.y / 2;
  std::cout << right - left << " m mouth, " << limit
            << " m centre offset at contact\n";
  return !(delta.added.size() == 3 && std::abs(limit - 1.4) < 1e-5 &&
           std::abs(floor) < 1e-6);
}
