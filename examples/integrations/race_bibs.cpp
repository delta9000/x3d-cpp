// A race vendor stores bibs as extension attributes. Junior bibs are
// zero-padded, so junior 007 and senior 7 must remain distinct on export.
#include "x3d/sdk.hpp"
#include <exception>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;

int main() try {
  const auto results = [](bool quote) {
    const std::string junior = quote ? R"("007")" : "007";
    const std::string senior = quote ? R"("7")" : "7";
    const std::string xml = "<X3D profile='Full' version='4.0'><Scene>"
                            "<VendorSplit bib='" +
                            junior +
                            "' millis='68125'/>"
                            "<VendorSplit bib='" +
                            senior +
                            "' millis='66500'/>"
                            "</Scene></X3D>";
    const auto finish = sdk::parseDocument(xml, sdk::Encoding::XML);
    for (const auto &warning : finish.readerWarnings)
      if (!warning.preserved)
        throw std::runtime_error("lost finish record during intake");
    const auto wire = sdk::JsonWriter{}.writeDocument(finish);
    const auto copy = sdk::parseDocument(wire, sdk::Encoding::JSON);
    std::map<std::string, int> times;
    int collisions = 0;
    for (const auto &node : copy.scene.rootNodes) {
      const auto &split =
          dynamic_cast<const x3d::runtime::UnknownNode &>(*node);
      std::string bib;
      int ms = 0;
      for (const auto &[name, value] : split.attributes) {
        if (name == "bib")
          std::istringstream(value) >> std::quoted(bib);
        if (name == "millis")
          ms = std::stoi(value);
      }
      if (bib.empty() || ms <= 0 || split.typeName != "VendorSplit")
        throw std::runtime_error("invalid timing record");
      if (!times.emplace(bib, ms).second)
        ++collisions;
    }
    return std::pair{times, collisions};
  };
  const auto [bare, duplicate] = results(false);
  const auto [quoted, conflicts] = results(true);
  const int gap = quoted.at("007") - quoted.at("7");
  std::cout << duplicate << " duplicate bib after numeric conversion, "
            << quoted.size() << " ranked finishers after quoting, " << gap
            << " ms apart\n";
  if (bare.size() != 1 || !bare.contains("7") || duplicate != 1 ||
      quoted.size() != 2 || conflicts || gap != 1625)
    throw std::runtime_error("lost race identity");
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
