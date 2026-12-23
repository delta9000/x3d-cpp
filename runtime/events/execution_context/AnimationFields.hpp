// Direct writers for the generated fields that animations commonly drive.
#ifndef X3D_RUNTIME_ANIMATION_FIELDS_HPP
#define X3D_RUNTIME_ANIMATION_FIELDS_HPP

#include "X3DEventCascadeDecl.hpp"

#include <string_view>

namespace x3d::runtime {

/// Fill `effects.slot` and `effects.write` when the exact generated type has a
/// direct writer for the field. Every other field keeps Slot::Generic and the
/// reflected delivery path.
void prepareAnimationWrite(const X3DNode &node, std::string_view field, FieldWriteEffects &effects);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_ANIMATION_FIELDS_HPP
