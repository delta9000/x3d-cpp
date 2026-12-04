#ifndef X3D_UNIT_SERIALIZATION_HPP
#define X3D_UNIT_SERIALIZATION_HPP

#include "UnitConversion.hpp"
#include "X3DScene.hpp"

#include <any>
#include <optional>
#include <vector>

namespace x3d::codec {
// Under nonidentity units, an explicitly authored factory-default number may
// have a different physical meaning from an omitted (canonical) default. Keep
// authored scalar defaults conservatively, including fields whose dimensional
// metadata is not yet modeled. Never synthesize unauthored defaults.
inline const runtime::AuthoredScalarFields *authoredUnitDefaults(
    const runtime::AuthoredScalarFields &fields,
    const std::vector<runtime::Unit> &units) {
  for (const auto &unit : units)
    if (unit.conversionFactor != 1.0)
      return &fields;
  return nullptr;
}

// After runtime normalization a scene holds runtime units. A writer emitting
// it under the document's `units` converts each dimensional value back; the
// result is nullopt when nothing changes (no normalization, no dimension, or a
// factor of 1). Default elision compares the runtime value, since an omitted
// field reads back as the canonical default.
inline std::optional<std::any> authoringValue(const runtime::Scene *scene,
                                              const std::vector<runtime::Unit> *units,
                                              const x3d::nodes::X3DNode &node,
                                              const x3d::core::FieldInfo &field) {
  if (!scene || !units || !scene->hasNormalizedUnitValues || !*scene->hasNormalizedUnitValues)
    return std::nullopt;
  std::any value = field.get(node);
  if (!runtime::unit_detail::rescale(node, field, value, *units, true))
    return std::nullopt;
  return value;
}
} // namespace x3d::codec
#endif
