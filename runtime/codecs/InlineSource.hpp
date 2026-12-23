// InlineSource.hpp — the nodes whose program text can sit in the document:
// Script, ShaderPart and ShaderProgram. XML carries it as CDATA, JSON as
// "#sourceCode" lines. namespace x3d::codec.
#ifndef X3D_CODECS_INLINE_SOURCE_HPP
#define X3D_CODECS_INLINE_SOURCE_HPP

#include "x3d/nodes/Script.hpp"
#include "x3d/nodes/ShaderPart.hpp"
#include "x3d/nodes/ShaderProgram.hpp"

#include <string>
#include <utility>

namespace x3d::codec {

/// The node's inline source, or nullptr for a node type that has none.
inline const std::string *inlineSource(const x3d::nodes::X3DNode &node) {
  if (const auto *script = dynamic_cast<const x3d::nodes::Script *>(&node))
    return &script->getSourceCode();
  if (const auto *part = dynamic_cast<const x3d::nodes::ShaderPart *>(&node))
    return &part->getSourceCode();
  if (const auto *program = dynamic_cast<const x3d::nodes::ShaderProgram *>(&node))
    return &program->getSourceCode();
  return nullptr;
}

/// Store inline source on a node that has it; other node types ignore it.
inline void setInlineSource(x3d::nodes::X3DNode &node, const std::string &source) {
  if (auto *script = dynamic_cast<x3d::nodes::Script *>(&node))
    script->setSourceCode(source);
  else if (auto *part = dynamic_cast<x3d::nodes::ShaderPart *>(&node))
    part->setSourceCode(source);
  else if (auto *program = dynamic_cast<x3d::nodes::ShaderProgram *>(&node))
    program->setSourceCode(source);
}

} // namespace x3d::codec

#endif // X3D_CODECS_INLINE_SOURCE_HPP
