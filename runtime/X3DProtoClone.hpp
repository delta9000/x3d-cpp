// runtime/X3DProtoClone.hpp
#ifndef X3D_RUNTIME_PROTO_CLONE_HPP
#define X3D_RUNTIME_PROTO_CLONE_HPP

#include "FieldRead.hpp"
#include "FieldValueVisit.hpp"
#include "HAnimMotionFieldPresence.hpp"
#include "ResourceBudget.hpp"
#include "X3DProto.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "x3d/core/X3DReflection.hpp"

#include <any>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include "CoreTypes.hpp"

namespace x3d::runtime {

/// Explicit services for one clone transaction. With no stores, cloning is
/// generated-fields-only. Pass both stores to include author fields; their
/// lifetime is borrowed only for the synchronous call. No ambient factory.
struct CloneContext {
  const DynamicFieldStore *sourceFields = nullptr;
  DynamicFieldStore *destinationFields = nullptr;
  FallbackNodeCreator createNode;
};

namespace clone_detail {
using CloneMap = std::unordered_map<const X3DNode *, SFNode>;

// Unknown nodes and extensions can carry fields outside the generated schema.
inline void copyReflectedFields(const X3DNode &src, X3DNode &dst,
                                nodes::factory_detail::Remap &remap) {
  for (const FieldInfo &f : src.fields()) {
    if (!f.get || !f.set) continue;
    if (!hanim::explicitMotionField(src, f.x3dName).value_or(true)) continue;
    if (f.type == X3DFieldType::SFNode) {
      FieldRef<SFNode> child(src, f);
      if (child) f.set(dst, std::any(remap(*child)));
    } else if (f.type == X3DFieldType::MFNode) {
      FieldRef<MFNode> kids(src, f);
      if (kids) f.set(dst, std::any(remap(*kids)));
    } else {
      f.set(dst, f.get(src));
    }
  }
}

class NodeRemap final : public nodes::factory_detail::Remap {
public:
  NodeRemap(CloneMap &clones, const CloneContext &context)
      : clones_(clones), context_(context) {
    if (!!context.sourceFields != !!context.destinationFields)
      throw std::invalid_argument("clone author fields require source and destination owners");
  }

  std::size_t chargedNodes() const { return chargedNodes_; }

  void bind(const X3DNode &src, const SFNode &dst) override {
    parse_meter::chargeNode();
    ++chargedNodes_;
    // The copy follows: charge its field data first.
    if (parse_meter::active())
      for (const FieldInfo &f : src.fields())
        visitDataField(src, f, [](const auto &value) {
          parse_meter::chargeClonedFieldBytes(fieldDataBytes(value));
        });
    clones_.emplace(&src, dst);
    dst->setDEF(src.getDEF());
    dst->setSourceLine(src.sourceLine());
  }

  SFNode clone(const SFNode &src) override {
    if (auto it = clones_.find(src.get()); it != clones_.end()) return it->second;
    SFNode dst = nodes::factory_detail::tryClone(*src, *this);
    if (!dst) dst = cloneGeneric(src);
    if (dst && context_.sourceFields) copyAuthorFields(*src, dst);
    return dst;
  }

private:
  SFNode cloneGeneric(const SFNode &src) {
    SFNode dst;
    const auto &source = *src;
    if (typeid(source) == typeid(UnknownNode)) {
      const auto &unknown = static_cast<const UnknownNode &>(source);
      if (parse_meter::active()) {
        std::size_t bytes = unknown.text.size();
        for (const auto &[name, value] : unknown.attributes) bytes += name.size() + value.size();
        parse_meter::chargeClonedFieldBytes(bytes);
      }
      auto copy = std::make_shared<UnknownNode>(unknown.typeName);
      copy->containerField = unknown.containerField;
      copy->attributes = unknown.attributes;
      copy->text = unknown.text;
      copy->setDEF(src->getDEF());
      copy->setSourceLine(src->sourceLine());
      clones_.emplace(src.get(), copy);
      for (const auto &child : unknown.children)
        copy->children.push_back({child.containerField, (*this)(child.node)});
      dst = std::move(copy);
    } else {
      dst = nodes::X3DNodeFactory::create(src->nodeTypeName());
      // A resolver may opt this declaration into extension cloning only.
      if (!dst && context_.createNode) dst = context_.createNode(src->nodeTypeName());
      if (!dst) return nullptr;
      bind(*src, dst);
    }
    copyReflectedFields(*src, *dst, *this);
    return dst;
  }

  void copyAuthorFields(const X3DNode &src, const SFNode &dst) {
    for (const FieldInfo &field : context_.sourceFields->authorFields(src)) {
      std::any value = context_.sourceFields->getValue(src, field.x3dName);
      parse_meter::chargeClonedFieldBytes(boxedFieldDataBytes(value));
      if (value.has_value() && field.type == X3DFieldType::SFNode)
        value = (*this)(std::any_cast<const SFNode &>(value));
      else if (value.has_value() && field.type == X3DFieldType::MFNode)
        value = (*this)(std::any_cast<const MFNode &>(value));
      context_.destinationFields->addAuthorField(dst,
          {field.x3dName, field.type, field.access, value});
      // Preserve any already-stored event value, too. Registration seeds only
      // initializeOnly/inputOutput; direct store writes validate every type.
      if (value.has_value() && (field.access == AccessType::InputOnly ||
                                field.access == AccessType::OutputOnly))
        context_.destinationFields->setValue(*dst, field.x3dName, std::move(value));
    }
  }

  CloneMap &clones_;
  const CloneContext &context_;
  std::size_t chargedNodes_ = 0;
};
} // namespace clone_detail

/// Deep-clone a node tree. `cloneMap` (original ptr -> clone) preserves
/// intra-tree DEF/USE shared identity: a node referenced twice clones once.
inline SFNode deepClone(const SFNode &src, clone_detail::CloneMap &cloneMap,
                        const CloneContext &context = {}) {
  return clone_detail::NodeRemap(cloneMap, context)(src);
}

inline SFNode deepClone(const SFNode &src, const CloneContext &context = {}) {
  clone_detail::CloneMap clones;
  return deepClone(src, clones, context);
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PROTO_CLONE_HPP
