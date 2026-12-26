// How many straight passes can a floor cleaner make beside a runner?
// A flat mat can be crossed, a rolled edge requires a buffer on each side.
#include "BodyShape.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
namespace xn = x3d::nodes;
int main() {
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <CollidableShape DEF="Runner" enabled="false" translation="1.25 0 0"
     bboxDisplay="true" bboxCenter=".125 0 0" bboxSize="1.5 .1 6">
   <MetadataFloat containerField="metadata" name="headWidth" reference="urn:cleaner:m" value=".25"/>
   <Shape containerField="shape"><Box size="1 .02 6"/></Shape>
  </CollidableShape>
 </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto runner = s->scene().defs.at("Runner");
  const auto &mat = dynamic_cast<const xn::CollidableShape &>(*runner);
  const auto width = dynamic_cast<const xn::MetadataFloat &>(*mat.getMetadata())
                         .getValue()
                         .at(0);
  if (s->fullSnapshot().added.size() != 1)
    return 1;
  const auto guide = s->extractor().boundingBoxDisplays().at(0);
  const auto buffer = sdk::Aabb::fromCenterSize(guide.center, guide.size)
                          .transformed(guide.world);
  const auto lanes = [&]() {
    x3d::runtime::BodyShape obstacle;
    const bool blocked = x3d::runtime::buildBodyShape(
        x3d::core::MFNode{runner}, s->context().geoProjection(), {}, obstacle);
    int count = 0;
    for (float x = 0; x + width <= 3; x += width)
      if (!blocked || x + width <= buffer.min.x || x >= buffer.max.x)
        ++count;
    return count;
  };
  const auto flat = lanes();
  if (s->context().writeField(runner.get(), "enabled", true) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  const auto raised = lanes();
  const auto skipped = (flat - raised) * width * buffer.size().z;
  std::cout << flat << " flat passes, " << raised << " buffered passes, "
            << skipped << " m2 skipped\n";
  return !(guide.authored && flat == 12 && raised == 5 && skipped == 10.5f);
}
