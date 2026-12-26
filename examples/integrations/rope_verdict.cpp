// An umpire checks a tug-of-war replay without executing its ECMAScript.
// The archive accepts one pull command per line in the initialize block.
#include "x3d/nodes/Script.hpp"
#include "x3d/sdk.hpp"
#include <any>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

namespace sdk = x3d::sdk;
int main() {
  auto log = sdk::parseDocument(
      R"json({"X3D":{"@version":"4.1","@profile":"Full","Scene":{
    "-children":[{"Script":{"@DEF":"Match",
      "-metadata":{"MetadataInteger":{"@name":"pullCm","@reference":"urn:ropes:judge","@value":[20]}},
      "field":[{"@name":"line","@type":"SFInt32","@accessType":"initializeOnly","@value":60},
               {"@name":"marker","@type":"SFInt32","@accessType":"outputOnly"}],
      "#sourceCode":["function initialize() {","marker = 0;",
                     "marker += 20;","marker += 20;","marker -= 20;",
                     "marker -= 20;","marker -= 20;","marker -= 20;","marker -= 20;",
                     "marker += 20;","}"]
    }}]}}})json",
      sdk::Encoding::JSON);
  auto copy = sdk::parseDocument(sdk::VrmlWriter{}.writeDocument(log),
                                 sdk::Encoding::ClassicVRML);
  const auto &match =
      dynamic_cast<const x3d::nodes::Script &>(*copy.scene.defs.at("Match"));
  if (!match.getMetadata() || !match.getSourceCode().empty() ||
      match.getUrl().size() != 1)
    return 1;
  int unit = sdk::readField<x3d::core::MFInt32>(*match.getMetadata(), "value")
                 .value()
                 .at(0);
  int limit =
      std::any_cast<int>(copy.scene.authorFields->getValue(match, "line"));
  std::istringstream input(sdk::ScriptSystem::scriptSource(match));
  std::string line;
  if (!std::getline(input, line) || line != "function initialize() {" ||
      !std::getline(input, line) || line != "marker = 0;")
    return 2;
  int pulls = 0, offset = 0, win = 0;
  while (std::getline(input, line) && line != "}") {
    if (line == "marker += 20;")
      offset += unit;
    else if (line == "marker -= 20;")
      offset -= unit;
    else
      return 3;
    ++pulls;
    if (!win && std::abs(offset) >= limit)
      win = offset < 0 ? -pulls : pulls;
  }
  std::cout << (win < 0 ? "Left" : "Right") << " won on pull " << std::abs(win)
            << ", final offset " << offset << " cm\n";
  return win != -7 || pulls != 8 || offset != -40;
}
