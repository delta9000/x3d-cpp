// Compare an excavator's inventory with a museum's re-ordered catalogue.
// Accession numbers identify the coins even when their tray order changes.
#include "x3d/extract.hpp"

#include <exception>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;
using namespace x3d::core;

namespace {
constexpr auto first = R"(<MetadataSet containerField="value" name="1987/004">
  <MetadataString containerField="value" name="findspot" value='"Pot A &amp; lid"'/>
  <MetadataInteger containerField="value" name="mass_mg" value="3510"/>
</MetadataSet>)";
constexpr auto second = R"(<MetadataSet containerField="value" name="1987/040">
  <MetadataString containerField="value" name="findspot" value='"Pit 7, fill 2"'/>
  <MetadataInteger containerField="value" name="mass_mg" value="3335"/>
</MetadataSet>)";

sdk::X3DDocument tray(const std::string &a, const std::string &b) {
  return sdk::parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <Group><MetadataSet DEF="Inventory" containerField="metadata" name="coins">)" +
                                a + b + "</MetadataSet></Group></Scene></X3D>",
                            sdk::Encoding::XML);
}

struct Find {
  std::string findspot;
  int massMg;
  bool operator==(const Find &) const = default;
};
using Catalogue = std::map<std::string, Find>;

Catalogue indexCoins(const sdk::X3DDocument &doc) {
  const auto &root = *doc.scene.defs.at("Inventory");
  Catalogue result;
  const auto coins = sdk::readField<MFNode>(root, "value").value();
  for (const auto &coin : coins) {
    const auto accession = sdk::readField<std::string>(*coin, "name").value();
    Find record{};
    const auto fields = sdk::readField<MFNode>(*coin, "value").value();
    for (const auto &field : fields) {
      const auto name = sdk::readField<std::string>(*field, "name").value();
      if (name == "findspot")
        record.findspot =
            sdk::readField<MFString>(*field, "value").value().at(0);
      if (name == "mass_mg")
        record.massMg = sdk::readField<MFInt32>(*field, "value").value().at(0);
    }
    if (record.findspot.empty() || record.massMg <= 0)
      throw std::runtime_error("incomplete coin record");
    if (!result.emplace(accession, record).second)
      throw std::invalid_argument("duplicate accession " + accession);
  }
  return result;
}
} // namespace

int main() try {
  const auto excavation = tray(first, second);
  const auto json = sdk::JsonWriter{}.writeDocument(excavation);
  const auto exchange = sdk::parseDocument(json, sdk::Encoding::JSON);
  const auto museum = tray(second, first);
  sdk::CanonicalXmlWriter writer;
  const auto canonical = writer.writeDocument(excavation);
  if (writer.writeDocument(exchange) != canonical ||
      writer.writeDocument(museum) == canonical)
    throw std::runtime_error("unexpected canonical record order");

  const auto catalogue = indexCoins(museum);
  const Catalogue expected{{"1987/004", {"Pot A & lid", 3510}},
                           {"1987/040", {"Pit 7, fill 2", 3335}}};
  if (catalogue != expected || catalogue != indexCoins(exchange))
    throw std::runtime_error("lost accession, mass or findspot");
  int total = 0;
  for (const auto &[id, coin] : catalogue) {
    total += coin.massMg;
    std::cout << id << " at " << coin.findspot << ", " << coin.massMg
              << " mg\n";
  }
  if (total != 6845)
    throw std::runtime_error("hoard mass mismatch");
  try {
    indexCoins(tray(first, first));
    throw std::runtime_error("accepted a duplicate coin");
  } catch (const std::invalid_argument &e) {
    std::cout << total << " mg archived, rejected " << e.what() << '\n';
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Hoard comparison failed: " << e.what() << '\n';
  return 1;
}
