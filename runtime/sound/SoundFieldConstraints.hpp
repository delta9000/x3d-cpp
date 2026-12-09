#ifndef X3D_RUNTIME_SOUND_FIELD_CONSTRAINTS_HPP
#define X3D_RUNTIME_SOUND_FIELD_CONSTRAINTS_HPP

#include "x3d/nodes/X3DSoundProcessingNode.hpp"

namespace x3d::runtime {

// X3D Part 1 §§16.4.1 and 16.4.12 fix the inherited tailTime at zero.
inline const x3d::nodes::X3DSoundProcessingNode *fixedZeroTailProcessor(
    const x3d::nodes::X3DNode &node) {
  const auto *processor = dynamic_cast<const x3d::nodes::X3DSoundProcessingNode *>(&node);
  return processor && processor->hasFixedZeroTailTime() ? processor : nullptr;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SOUND_FIELD_CONSTRAINTS_HPP
