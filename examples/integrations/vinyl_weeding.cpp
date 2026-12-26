// Estimate the width of waste vinyl to lift along a horizontal test cut.
// A protective liner in the same drawing must not count as removable film.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
using namespace x3d::core;

int main() {
  auto sheet =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
 <LayerSet order="1"><LayoutLayer DEF="Film" objectType='"WASTE"'>
   <MetadataFloat name="mm_per_unit" reference="urn:plotter:units" value="8" containerField="metadata"/>
   <Transform DEF="Strip"><Shape><Box size="1.5 1 .2"/></Shape></Transform>
   <LinePickSensor DEF="Blade" objectType='"WASTE"' intersectionType="GEOMETRY">
     <IndexedLineSet containerField="pickingGeometry" coordIndex="0 1 -1">
       <Coordinate point="-2 .2 0  2 .2 0"/>
     </IndexedLineSet>
     <Transform USE="Strip" containerField="pickTarget"/>
   </LinePickSensor>
 </LayoutLayer></LayerSet>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  auto *layer = sheet->scene().defs.at("Film").get();
  const auto &sensor = *sheet->scene().defs.at("Blade");
  const auto units = sdk::readField<SFNode>(*layer, "metadata").value();
  const auto mm = sdk::readField<MFFloat>(*units, "value").value().at(0);
  sheet->tick(0);
  const auto hits = sdk::readField<MFVec3f>(sensor, "pickedPoint").value();
  if (hits.size() != 2 || !sdk::readField<bool>(sensor, "isActive").value())
    return 1;
  const auto width = mm * std::abs(hits[1].x - hits[0].x);
  // Reclassify the same strip after peeling, leaving just the liner.
  if (sheet->context().postEvent(layer, "set_objectType", MFString{"LINER"}) !=
      sdk::FieldWriteResult::Ok)
    return 2;
  sheet->tick(1);
  const bool duringChange = sdk::readField<bool>(sensor, "isActive").value();
  sheet->tick(2);
  const auto liner = sdk::readField<bool>(sensor, "isActive").value();
  std::cout << "Waste width " << width << " mm, pick at change " << duringChange
            << ", liner detected " << liner << "\n";
  return !(std::abs(width - 12) < .001 && duringChange && !liner &&
           sheet->fullSnapshot().added.size() == 1);
}
