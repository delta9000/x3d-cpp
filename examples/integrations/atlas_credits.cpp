// Set the largest print scale for a historical map spread. Every ground
// sample must fit in a quarter millimetre on paper. Credit both surveys.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <iostream>
#include <set>
#include <string>
#include <utility>
namespace sdk = x3d::sdk;
int main() {
  auto press = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
   <GeoMetadata description="Town plan" summary='"originator" "County"'>
    <MetadataSet containerField="metadata" name="survey" reference="urn:atlas:ground-metres">
     <MetadataDouble containerField="value" name="resolution" reference="urn:atlas:metres" value=".125"/>
     <MetadataString containerField="value" name="originator" reference="urn:atlas:credit" value='"College" "Guild"'/>
    </MetadataSet>
   </GeoMetadata>
   <GeoMetadata description="Hill shading" summary='"originator" "College" "resolution" "0.5"'/>
 </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto copy = sdk::parseDocument(
      sdk::JsonWriter{}.writeDocument(press->document()), sdk::Encoding::JSON);
  auto proof = sdk::RuntimeSession::create(std::move(copy));
  std::set<std::string> names;
  double coarsest = 0;
  int credits = 0;
  for (const auto &sheet : proof->extractor().geoMetadata()) {
    double metres = 0;
    for (const auto &[tag, text] : sheet.summary) {
      if (tag == "originator") {
        ++credits;
        names.insert(text);
      }
      if (tag == "resolution")
        metres = std::stod(text);
    }
    if (!(metres > 0) || sheet.description.empty())
      return 1;
    if (sheet.description == "Town plan" && metres != .125)
      return 2;
    std::cout << sheet.description << " " << metres << " m/sample\n";
    coarsest = std::max(coarsest, metres);
  }
  double denominator = coarsest * 1000 / .25;
  std::cout << "Scale 1 in " << denominator << ", " << names.size()
            << " distinct credits from " << credits << " bylines\n";
  return !(denominator == 2000 && credits == 4 &&
           names == std::set<std::string>{"College", "County", "Guild"});
}
