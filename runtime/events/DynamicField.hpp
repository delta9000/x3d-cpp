// Event value checks and predicate-based lookup on generated and authored fields.
#ifndef X3D_RUNTIME_DYNAMIC_FIELD_HPP
#define X3D_RUNTIME_DYNAMIC_FIELD_HPP

#include "DynamicFieldStore.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <algorithm>
#include <any>
#include <optional>
#include <type_traits>
#include <utility>

namespace x3d::runtime {

// Validate the boxed value against its declared X3D field type.
bool anyMatchesFieldType(const std::any &value, X3DFieldType type);

/**
 * @brief The boxed default value of an X3D field type (fieldTypes.md §5).
 * @details A field declared without a value holds its type's default, so a
 *          Script reads `""`, `0`, `[]`, `0 0 1 0` and so on rather than
 *          `undefined`. Matrices default to identity, SFRotation to `0 0 1 0`,
 *          SFImage to `0 0 0`, SFNode to NULL. The result matches
 *          anyMatchesFieldType() for every type it covers.
 */
std::any fieldTypeDefault(X3DFieldType type);

// A newer Script built-in can be shadowed by a declared field. Other
// exact reflected matches already identify the effective field.
inline bool isEffectiveReflectedField(const X3DNode &node, const FieldInfo &field) {
  return field.since <= core::X3DVersion{3, 0} || node.nodeTypeName() != "Script";
}

/**
 * Returns the first matching generated or authored field, preferring an authored
 * Script declaration when the generated interface also has that name.
 * The generated table is read in place to keep per-event lookups inexpensive.
 */
template <class Match>
  requires std::is_invocable_r_v<bool, Match &, const FieldInfo &>
std::optional<FieldInfo> findEffectiveField(const X3DNode &node,
                                            const DynamicFieldStore &store,
                                            Match &&match) {
  for (const FieldInfo &info : node.fields()) {
    if (!match(info)) continue;
    if (node.nodeTypeName() == "Script" && info.since > core::X3DVersion{3, 0}) {
      auto author = store.authorFields(node);
      for (FieldInfo &declared : author)
        if (match(declared)) return std::move(declared);
      if (std::ranges::any_of(author, [&](const FieldInfo &declared) {
            return declared.x3dName == info.x3dName;
          }))
        continue;
    }
    return info;
  }
  for (FieldInfo &info : store.authorFields(node))
    if (match(info)) return std::move(info);
  return std::nullopt;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_DYNAMIC_FIELD_HPP
