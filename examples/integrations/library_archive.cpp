// Preserve an old VRML97 facsimile. Move its page scans into a local
// collection while keeping links to the library's catalogue untouched.
#include "x3d/extract.hpp"

#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
using x3d::core::MFString;

namespace {
constexpr auto book = R"(#VRML V2.0 utf8
DEF Edition WorldInfo { title "Atlas & Index" }
DEF Record Anchor {
  url ["catalogue.html#A17"]
  children [
    Transform { translation -0.16 0 0 children [
      DEF Page Shape {
        appearance Appearance {
          texture DEF Scan ImageTexture { url ["folio.png" "folio.jpg"] }
        }
        geometry Box { size 0.3 0.4 0.01 }
      }
    ] }
    Transform { translation 0.16 0 0 children [ USE Page ] }
  ]
}
)";

MFString urls(const sdk::X3DDocument &doc, const char *name) {
  return sdk::readField<MFString>(*doc.scene.defs.at(name), "url").value();
}
} // namespace

int main() try {
  auto master = sdk::parseDocument(book, sdk::Encoding::VRML97);
  master.version = "4.0";
  master.head.meta.push_back({"identifier", "A17", {}, {}, {}, {}});
  std::vector<MFString> resources;
  sdk::WriterOptions migration;
  migration.seeResourceUrls = [&](const MFString &list) {
    resources.push_back(list);
  };
  // mapUrl also sees navigation links, so only rewrite known scan names.
  migration.mapUrl = [](const std::string &url) -> std::optional<std::string> {
    if (url == "folio.png" || url == "folio.jpg")
      return "scans/A17/" + url;
    return std::nullopt;
  };
  auto json = sdk::JsonWriter(migration).writeDocument(master);
  auto upgraded = sdk::parseDocument(json, sdk::Encoding::JSON);
  const auto xml = sdk::XmlWriter{}.writeDocument(upgraded);
  auto copy = sdk::parseDocument(xml, sdk::Encoding::XML);

  if (resources != std::vector<MFString>{{"folio.png", "folio.jpg"}} ||
      urls(master, "Scan") != resources.front() ||
      urls(copy, "Scan") !=
          MFString{"scans/A17/folio.png", "scans/A17/folio.jpg"} ||
      urls(copy, "Record") != MFString{"catalogue.html#A17"})
    throw std::runtime_error("unexpected link rewrite or fallback order");
  const auto title =
      sdk::readField<std::string>(*copy.scene.defs.at("Edition"), "title");
  if (title != "Atlas & Index" || copy.head.meta.size() != 1 ||
      copy.head.meta.front().name != "identifier" ||
      copy.head.meta.front().content != "A17")
    throw std::runtime_error("lost bibliographic data");
  const auto children = [](const x3d::core::SFNode &group) {
    return sdk::readField<x3d::core::MFNode>(*group, "children").value();
  };
  const auto placements = children(copy.scene.defs.at("Record"));
  if (placements.size() != 2)
    throw std::runtime_error("expected both page placements");
  for (const auto &placement : placements) {
    const auto models = children(placement);
    if (models.size() != 1 || models.front() != copy.scene.defs.at("Page"))
      throw std::runtime_error("the two placements should share a page model");
  }

  // Audit the downgrade. A VRML97 derivative cannot carry the new head
  // metadata.
  sdk::Vrml97Writer exporter;
  auto derivative =
      sdk::parseDocument(exporter.writeDocument(copy), sdk::Encoding::VRML97);
  if (!derivative.head.meta.empty() ||
      urls(derivative, "Scan") != urls(copy, "Scan") ||
      exporter.warnings().size() != 1 ||
      exporter.warnings().front().kind !=
          sdk::Vrml97WriteWarning::Kind::Metadata)
    throw std::runtime_error("unexpected downgrade losses");
  std::cout << *title << ", " << resources.size() << " scan list, "
            << resources.front().size() << " formats, "
            << exporter.warnings().size()
            << " metadata omission on downgrade\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Archive migration failed: " << e.what() << '\n';
  return 1;
}
