// Reconstruct a seven-judge dive from an archived panel without running its
// script.
#include "DynamicField.hpp"
#include "x3d/nodes/Script.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <any>
#include <iostream>
#include <numeric>
#include <string>
namespace sdk = x3d::sdk;
int main() {
  auto sheet = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Script DEF="Panel" description="Platform final" load="false">
      <MetadataDouble containerField="metadata" name="difficulty" reference="urn:dive:rules" value="3.2"/>
      <field name="marks" type="MFFloat" accessType="initializeOnly" value="9 8 8 7 9 8.5 8.5"/>
      <field name="subtotal" type="SFFloat" accessType="outputOnly"/>
      <![CDATA[function initialize() {
        marks.sort(function(a,b) {return a-b;});
        subtotal = marks[2] + marks[3] + marks[4];
      }]]>
    </Script>
  </Scene></X3D>)",
                                  sdk::Encoding::XML);
  auto copy = sdk::parseDocument(sdk::JsonWriter{}.writeDocument(sheet),
                                 sdk::Encoding::JSON);
  const auto &panel = *copy.scene.defs.at("Panel");
  using namespace x3d::core;
  // ClassicVRML carries the body as an inline URL. Inspect it without
  // executing.
  const auto source = sdk::ScriptSystem::scriptSource(
      dynamic_cast<const x3d::nodes::Script &>(panel));
  auto meta = sdk::readField<SFNode>(panel, "metadata").value();
  if (!meta || sdk::readField<bool>(panel, "load").value() ||
      source.find("marks[4]") == std::string::npos ||
      sdk::readField<MFFloat>(panel, "marks").has_value())
    return 1;
  auto marks =
      std::any_cast<MFFloat>(copy.scene.authorFields->getValue(panel, "marks"));
  if (marks.size() != 7 ||
      sdk::readField<SFString>(*meta, "name") != "difficulty")
    return 2;
  // Drop exactly two positions at either end, even with ties at the cut.
  std::sort(marks.begin(), marks.end());
  const auto points = std::accumulate(marks.begin() + 2, marks.end() - 2, 0.0) *
                      sdk::readField<MFDouble>(*meta, "value").value().at(0);
  std::cout << sdk::readField<SFString>(panel, "description").value()
            << " scored " << points << " points\n";
  return points != 80 || marks.at(1) != marks.at(2);
}
