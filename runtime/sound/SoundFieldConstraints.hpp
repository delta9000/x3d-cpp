#ifndef X3D_RUNTIME_SOUND_FIELD_CONSTRAINTS_HPP
#define X3D_RUNTIME_SOUND_FIELD_CONSTRAINTS_HPP

#include "x3d/nodes/Analyser.hpp"
#include "x3d/nodes/Gain.hpp"

namespace x3d::runtime {

// X3D Part 1 §§16.4.1 and 16.4.12 fix the inherited tailTime at zero.
inline const x3d::nodes::X3DSoundProcessingNode *fixedZeroTailProcessor(
    const x3d::nodes::X3DNode &node) {
  if (const auto *analyser = dynamic_cast<const x3d::nodes::Analyser *>(&node))
    return analyser;
  return dynamic_cast<const x3d::nodes::Gain *>(&node);
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SOUND_FIELD_CONSTRAINTS_HPP
