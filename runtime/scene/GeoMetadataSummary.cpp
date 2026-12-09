#include "GeoMetadataSummary.hpp"
#include "FieldRead.hpp"
#include "FieldValueIO.hpp"
#include "x3d/nodes/GeoMetadata.hpp"
#include "x3d/nodes/MetadataSet.hpp"
#include "x3d/nodes/MetadataString.hpp"
#include "x3d/nodes/X3DMetadataObject.hpp"

#include <algorithm>
#include <iterator>
#include <string_view>

namespace x3d::runtime::geo {

static bool isGeoMetadataKeyword(std::string_view name) {
  constexpr std::string_view keywords[] = {
      "title", "description", "coordinateSystem", "horizontalDatum", "verticalDatum",
      "ellipsoid", "extent", "resolution", "originator", "copyright", "date",
      "metadataFormat", "dataUrl", "dataFormat"};
  return std::ranges::find(keywords, name) != std::end(keywords);
}

std::vector<std::pair<std::string, std::string>>
metadataSummary(const nodes::GeoMetadata &metadata) {
  std::vector<std::pair<std::string, std::string>> result;
  const auto &summary = metadata.getSummary();
  for (std::size_t i = 0; i + 1 < summary.size(); i += 2)
    if (isGeoMetadataKeyword(summary[i]))
      result.emplace_back(summary[i], summary[i + 1]);

  if (const auto *set = dynamic_cast<const nodes::MetadataSet *>(metadata.getMetadata().get())) {
    for (const auto &field : set->getValue()) {
      const auto *value = dynamic_cast<const nodes::X3DMetadataObject *>(field.get());
      if (!value || !isGeoMetadataKeyword(value->getName())) continue;
      if (const auto *strings = dynamic_cast<const nodes::MetadataString *>(field.get())) {
        for (const auto &text : strings->getValue())
          result.emplace_back(value->getName(), text);
        continue;
      }
      const auto *info = findField(*field, "value");
      if (!info || !info->get) continue;
      switch (info->type) {
      case core::X3DFieldType::MFBool:
      case core::X3DFieldType::MFInt32:
      case core::X3DFieldType::MFFloat:
      case core::X3DFieldType::MFDouble: {
        auto text = codec::formatValue(info->type, info->get(*field));
        if (!text.empty()) result.emplace_back(value->getName(), std::move(text));
        break;
      }
      default:
        break;
      }
    }
  }
  return result;
}

} // namespace x3d::runtime::geo
