// Preserve a poet's intentional blank page when a JSON manuscript becomes
// canonical XML. The old editor uses form feeds to mark page boundaries.
#include "x3d/nodes/WorldInfo.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;
using x3d::core::MFString;

int main() try {
  auto book = sdk::parseDocument(R"({"X3D":{"@profile":"Full","@version":"4.0",
    "Scene":{"-children":[{"WorldInfo":{"@DEF":"Poem","@title":"Tide",
      "@info":["Day's end\f\fSalt & mist\fReturn\fDawn"]}}]}}})",
                                 sdk::Encoding::JSON);
  auto &entry =
      dynamic_cast<x3d::nodes::WorldInfo &>(*book.scene.defs.at("Poem"));
  const auto text = entry.getInfo().at(0);
  const auto reload = [](const sdk::X3DDocument &draft) {
    const auto xml = sdk::CanonicalXmlWriter{}.writeDocument(draft);
    auto printed = sdk::parseDocument(xml, sdk::Encoding::XML);
    return sdk::readField<MFString>(*printed.scene.defs.at("Poem"), "info")
        .value();
  };
  const auto flat = reload(book);
  const auto apparent = 1 + std::ranges::count(flat.at(0), '\f');
  MFString pages(1);
  for (char c : text) {
    if (c == '\f')
      pages.emplace_back();
    else
      pages.back() += c;
  }
  entry.setInfo(pages);
  const auto proof = reload(book);
  // Print one page per side, starting every copy on its own sheet.
  const auto sheets = 60 * ((proof.size() + 1) / 2);
  std::cout << "Page count before splitting " << apparent
            << ", after splitting " << proof.size() << ", blank pages "
            << std::ranges::count(proof, "") << ", " << sheets
            << " duplex sheets for 60 copies\n";
  if (apparent != 1 || flat.at(0).find("\uFFFD") == std::string::npos ||
      proof != MFString{"Day's end", "", "Salt & mist", "Return", "Dawn"} ||
      sheets != 180)
    throw std::runtime_error("incorrect zine pagination");
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
