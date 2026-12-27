// Field validation, event posting and dirty tracking.

#include "execution_context/AnimationFields.hpp"
#include "execution_context/X3DExecutionContextDetail.hpp"
#include "execution_context/X3DEventCascadeDetail.hpp"
#include "AppearanceFieldTypes.hpp"
#include "FieldRead.hpp"
#include "FieldTypeMatch.hpp"
#include "FieldValue.hpp"
#include "FieldValueIO.hpp"
#include "HAnimFieldConstraints.hpp"
#include "HAnimJointPlacement.hpp"
#include "HAnimMotionLayout.hpp"
#include "InlineExpand.hpp"
#include "NodeKind.hpp"
#include "NodeListDiff.hpp"
#include "SoundFieldConstraints.hpp"
#include "TransformSensorTarget.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/AcousticProperties.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/FontStyle.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimMotion.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/LineProperties.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/ScreenFontStyle.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/StaticGroup.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/TransformSensor.hpp"
#include "x3d/nodes/X3DFontStyleNode.hpp"
#include "x3d/nodes/X3DTexture2DNode.hpp"
#include "x3d/nodes/X3DTextureProjectorNode.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <typeinfo>

namespace x3d::runtime {

const char * fieldWriteResultName(FieldWriteResult r) {
  switch (r) {
  case FieldWriteResult::Ok:           return "Ok";
  case FieldWriteResult::NullNode:     return "NullNode";
  case FieldWriteResult::DetachedNode: return "DetachedNode";
  case FieldWriteResult::UnknownField: return "UnknownField";
  case FieldWriteResult::NotWritable:  return "NotWritable";
  case FieldWriteResult::TypeMismatch: return "TypeMismatch";
  case FieldWriteResult::Filtered:     return "Filtered";
  }
  return "?";
}

bool EventCascade::normalizeEnumList(const X3DNode &node, const FieldInfo &field, std::any &value) {
  const auto *list = std::any_cast<MFString>(&value);
  if (!list || field.type != X3DFieldType::MFEnum) return true;
  auto wire = x3d::codec::enumInputTokens(x3d::codec::formatValue(X3DFieldType::MFString, value),
                                        node.nodeTypeName(), field.x3dName);
  // The token setter accepts several separators, but one X3D MFString
  // element must stay one token. Only codec field defaults may replace an
  // empty element, such as FontStyle.justify's two default axes.
  if (!std::ranges::equal(*list, parseEnumTokens(wire), [](const auto &item, const auto &token) {
        return item.empty() || item == token;
      }))
    return false;
  value = std::move(wire);
  return true;
}

const std::string &EventCascade::normalizedEnumInput(const X3DNode &node, const FieldInfo &field,
                                                    const std::string &tokens,
                                                    std::string &normalized) {
  if (field.x3dName != "justify" || tokens.find("\"\"") == std::string::npos)
    return tokens;
  normalized = x3d::codec::enumInputTokens(tokens, node.nodeTypeName(), field.x3dName);
  return normalized;
}

namespace {
// True when `value` holds what the field's setter takes: its C++ storage type,
// or token text for an enum field (the cascade checks the tokens). An empty
// value is a re-read request.
bool valueFitsField(const X3DNode &node, const FieldInfo &info, const std::any &value) {
  if (!value.has_value()) return true; // a re-read: delivers the field as it stands
  if (info.isEnum() && value.type() == typeid(std::string)) return true;
  if (info.type == X3DFieldType::MFEnum && value.type() == typeid(MFString)) return true;
  if (anyMatchesFieldType(value, info.type)) return true;
  return info.get && info.get(node).type() == value.type();
}

bool acceptsAppearanceInput(const X3DNode &node, std::string_view field, const std::any &value) {
  if ((value.type() != typeid(SFNode) && value.type() != typeid(MFNode)) ||
      !dynamic_cast<const nodes::Appearance *>(&node))
    return true;
  const auto accepts = [&](const SFNode &child) {
    return !child || incompatibleAppearanceChild(field, *child).empty();
  };
  if (const auto *child = std::any_cast<SFNode>(&value)) return accepts(*child);
  return std::ranges::all_of(std::any_cast<const MFNode &>(value), accepts);
}

bool acceptsProjectorTextureInput(const X3DNode &node, std::string_view field,
                                  const std::any &value) {
  const auto *texture = std::any_cast<SFNode>(&value);
  return field != "texture" || !texture || !*texture ||
         !dynamic_cast<const nodes::X3DTextureProjectorNode *>(&node) ||
         dynamic_cast<const nodes::X3DTexture2DNode *>(texture->get());
}

bool acceptsTransformSensorInput(const X3DNode &node, std::string_view field, const std::any &value) {
  const auto *target = std::any_cast<SFNode>(&value);
  return field != "targetObject" || !target || !*target ||
         !dynamic_cast<const nodes::TransformSensor *>(&node) || isTransformSensorTarget(**target);
}

std::optional<core::X3DVersion> sourceVersionOf(const X3DExecutionContext &ctx, const Scene *scene,
                                                const X3DNode &node) {
  if (!scene) return std::nullopt;
  if (scene->expandedInlineScenes.empty()) return scene->sourceVersion;
  return inline_detail::containingScene(*scene, ctx.sceneNodeRef(&node)).sourceVersion;
}

bool hasX3D40Source(const X3DExecutionContext &ctx, const Scene *scene, const X3DNode &node) {
  return sourceVersionOf(ctx, scene, node) == core::X3DVersion{4, 0};
}

bool acceptsHAnimJointArrayInput(const X3DExecutionContext &ctx, const Scene *scene,
                                const X3DNode &node, std::string_view field, const std::any &value) {
  const bool hint = field == "llimit" || field == "ulimit" || field == "stiffness";
  if ((!hint && field != "skinCoordIndex" && field != "skinCoordWeight") ||
      !dynamic_cast<const nodes::HAnimJoint *>(&node))
    return true;
  if (const auto *indices = std::any_cast<MFInt32>(&value); indices && field == "skinCoordIndex")
    return hanim::validCoordinateIndices(*indices) || !hasX3D40Source(ctx, scene, node);
  const auto *values = std::any_cast<MFFloat>(&value);
  const bool valid = !values ||
      ((!hint || hanim::validJointHintLength(*values)) &&
       ((field != "stiffness" && field != "skinCoordWeight") || hanim::validJointUnitValues(*values)));
  return valid || !hasX3D40Source(ctx, scene, node);
}

// ISO/IEC 19774-2 §6.3. Field setters, observers and ROUTEs must see the
// bounded selection, even before a playback publishes its first frameCount.
void normalizeMotionFrame(const FieldAddress &address, std::any &value) {
  const std::string_view field = address.field;
  if (field != "frameIndex" && field != "startFrame" && field != "endFrame") return;
  auto *index = std::any_cast<SFInt32>(&value);
  const auto *motion = dynamic_cast<const nodes::HAnimMotion *>(address.node);
  if (!index || !motion) return;
  if (*index <= 0) {
    if (field == "frameIndex") *index = 0;
    return;
  }
  const int count = hanim::motionFrameCount(*motion);
  if (count || field == "frameIndex")
    *index = std::min(*index, std::max(0, count - 1));
}

bool acceptsHAnimMotionInput(const X3DExecutionContext &ctx, const Scene *scene,
                             const X3DNode &node, std::string_view field, const std::any &value) {
  if (field != "startFrame" && field != "endFrame" && field != "loa" &&
      field != "frameDuration" && field != "values")
    return true;
  if (!dynamic_cast<const nodes::HAnimMotion *>(&node)) return true;

  bool valid = true;
  if (const auto *index = std::any_cast<SFInt32>(&value))
    valid = field == "loa" ? *index >= -1 && *index <= hanim::maxLoa40 : *index >= 0;
  else if (const auto *duration = std::any_cast<SFTime>(&value))
    valid = std::isfinite(*duration) && *duration > 0;
  else if (const auto *values = std::any_cast<MFFloat>(&value))
    valid = std::ranges::all_of(*values, [](float sample) { return std::isfinite(sample); });
  return valid || !hasX3D40Source(ctx, scene, node);
}

bool acceptsHAnimHumanoidValue(const X3DExecutionContext &ctx, const Scene *scene,
                               const X3DNode &node, std::string_view field, const std::any &value) {
  if ((field != "loa" && field != "version" && field != "jointBindingScales") ||
      !dynamic_cast<const nodes::HAnimHumanoid *>(&node))
    return true;
  bool valid = true;
  if (field == "loa") {
    if (const auto *level = std::any_cast<SFInt32>(&value))
      valid = *level >= -1 && *level <= hanim::maxLoa40;
  } else if (field == "jointBindingScales") {
    if (const auto *scales = std::any_cast<MFVec3f>(&value))
      valid = hanim::validJointBindingScales(*scales);
  } else if (const auto *version = std::any_cast<core::HanimVersionChoices>(&value)) {
    valid = *version == core::HanimVersionChoices::_2_0;
  } else if (const auto *token = std::any_cast<SFString>(&value)) {
    valid = *token != "2.1"; // Unrecognized tokens are checked by the enum setter.
  }
  return valid || !hasX3D40Source(ctx, scene, node);
}

bool acceptsHAnimGeometryInput(const X3DExecutionContext &ctx, const Scene *scene,
                               const X3DNode &node, std::string_view field, const std::any &value) {
  const auto nonnegative = [](float number) { return std::isfinite(number) && number >= 0; };
  const auto finite = [](const SFVec3f &v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
  };
  bool valid = true;
  if ((field == "mass" || field == "momentsOfInertia" || field == "centerOfMass") &&
      dynamic_cast<const nodes::HAnimSegment *>(&node)) {
    if (const auto *mass = std::any_cast<SFFloat>(&value); field == "mass" && mass)
      valid = nonnegative(*mass);
    if (const auto *tensor = std::any_cast<MFFloat>(&value); field == "momentsOfInertia" && tensor)
      valid = hanim::validSegmentInertiaSize(*tensor) && std::ranges::all_of(*tensor, nonnegative);
    if (const auto *center = std::any_cast<SFVec3f>(&value); field == "centerOfMass" && center)
      valid = finite(*center);
  } else if ((field == "coordIndex" || field == "displacements" || field == "weight") &&
             dynamic_cast<const nodes::HAnimDisplacer *>(&node)) {
    if (const auto *indices = std::any_cast<MFInt32>(&value); field == "coordIndex" && indices)
      valid = hanim::validCoordinateIndices(*indices);
    if (const auto *offsets = std::any_cast<MFVec3f>(&value); field == "displacements" && offsets)
      valid = std::ranges::all_of(*offsets, finite);
    if (const auto *weight = std::any_cast<SFFloat>(&value); field == "weight" && weight)
      valid = std::isfinite(*weight);
  }
  return valid || !hasX3D40Source(ctx, scene, node);
}

bool acceptsHAnimInput(const X3DExecutionContext &ctx, const Scene *scene, const X3DNode &node,
                       const FieldInfo &field, const std::any &value) {
  if (!scene || !field.isNode()) return true;
  const auto &name = field.x3dName;
  const auto *one = std::any_cast<SFNode>(&value);
  const auto *list = std::any_cast<MFNode>(&value);
  if (!one && !list) return true;

  // §26.3.3 constrains all three MFNode inputs. §10.2.1 prohibits
  // duplicates in children, and the add/remove operations ignore repeats.
  bool legal = true;
  if (list && (name == "children" || name == "addChildren" || name == "removeChildren") &&
      dynamic_cast<const nodes::HAnimJoint *>(&node)) {
    std::unordered_set<const X3DNode *> seen;
    legal = std::ranges::all_of(*list, [&](const auto &child) {
      if (!child) return true;
      if (!dynamic_cast<const nodes::HAnimJoint *>(child.get()) &&
          !dynamic_cast<const nodes::HAnimSegment *>(child.get()))
        return false;
      return name != "children" || seen.insert(child.get()).second;
    });
  } else if (name != "removeChildren" && field.access != AccessType::OutputOnly) {
    const auto isJoint = [](const SFNode &child) {
      const X3DNode *joint = child.get();
      return joint && typeid(*joint) == typeid(nodes::HAnimJoint);
    };
    legal = (one ? !isJoint(*one) : std::ranges::none_of(*list, isJoint)) ||
            hanim::allowsJointInField(node, name);
  }
  if (legal && dynamic_cast<const nodes::HAnimHumanoid *>(&node)) {
    const auto validReference = [&](const auto &child) {
      return !child || hanim::validHumanoidReference(name, *child);
    };
    legal = one ? validReference(*one) : std::ranges::all_of(*list, validReference);
  }
  return legal || !hasX3D40Source(ctx, scene, node);
}

// §12.4.1: all four acoustic coefficients are finite and lie in [0, 1].
bool acceptsAcousticInput(const X3DNode &node, std::string_view field, const std::any &value) {
  if (field != "absorption" && field != "diffuse" && field != "refraction" && field != "specular")
    return true;
  const auto *coefficient = std::any_cast<SFFloat>(&value);
  if (!coefficient || !dynamic_cast<const nodes::AcousticProperties *>(&node))
    return true;
  return *coefficient >= 0.0f && *coefficient <= 1.0f;
}

bool acceptsSoundInput(const X3DNode &node, std::string_view field, const std::any &value) {
  if (field == "pitch" && dynamic_cast<const nodes::AudioClip *>(&node)) {
    const auto *pitch = std::any_cast<SFFloat>(&value);
    return !pitch || (std::isfinite(*pitch) && *pitch > 0.0f);
  }
  if (field == "source" && dynamic_cast<const nodes::Sound *>(&node)) {
    const auto *source = std::any_cast<SFNode>(&value);
    return !source || !*source || isClassicSoundSource(**source);
  }
  if (field != "tailTime") return true;
  const auto *tail = std::any_cast<SFTime>(&value);
  return !tail || *tail == 0 || !fixedZeroTailProcessor(node);
}

// §12.4.4: values above 5 can name host-supported optional line styles.
bool acceptsLineInput(const X3DNode &node, std::string_view field, const std::any &value) {
  if (field != "linetype") return true;
  const auto *style = std::any_cast<SFInt32>(&value);
  return !style || *style >= 1 ||
         !dynamic_cast<const nodes::LineProperties *>(&node);
}

// §15.4.1, §15.4.2 and §36.4.4. Reader reflection may retain invalid
// authored values for diagnostics. Live inputs must stay within these ranges.
bool acceptsTextInput(const X3DNode &node, std::string_view field, const std::any &value) {
  const auto nonnegative = [](float number) { return std::isfinite(number) && number >= 0; };
  if (field == "size" || field == "pointSize" || field == "spacing" || field == "maxExtent") {
    const auto *number = std::any_cast<SFFloat>(&value);
    if (!number) return true;
    if ((field == "size" && dynamic_cast<const nodes::FontStyle *>(&node)) ||
        (field == "pointSize" && dynamic_cast<const nodes::ScreenFontStyle *>(&node)))
      return std::isfinite(*number) && *number > 0;
    if ((field == "spacing" && (dynamic_cast<const nodes::FontStyle *>(&node) ||
                               dynamic_cast<const nodes::ScreenFontStyle *>(&node))) ||
        (field == "maxExtent" && dynamic_cast<const nodes::Text *>(&node)))
      return nonnegative(*number);
  }
  if (field == "length" && dynamic_cast<const nodes::Text *>(&node))
    if (const auto *lengths = std::any_cast<MFFloat>(&value))
      return std::ranges::all_of(*lengths, nonnegative);
  if (field == "fontStyle" && dynamic_cast<const nodes::Text *>(&node))
    if (const auto *font = std::any_cast<SFNode>(&value))
      return !*font || dynamic_cast<const nodes::X3DFontStyleNode *>(font->get());
  return true;
}

// Only node-valued inputs can introduce containment edges or change a
// projector, appearance or sensor reference.
bool carriesNodes(const std::any &value) {
  const auto &type = value.type();
  return type == typeid(SFNode) || type == typeid(MFNode);
}

bool acceptsFieldValue(const X3DExecutionContext &ctx, const Scene *scene, const X3DNode &node,
                       std::string_view field, const std::any &value, bool nodeValue) {
  if (nodeValue && (!acceptsAppearanceInput(node, field, value) ||
                    !acceptsProjectorTextureInput(node, field, value) ||
                    !acceptsTransformSensorInput(node, field, value))) return false;
  return acceptsTextInput(node, field, value) &&
         acceptsHAnimJointArrayInput(ctx, scene, node, field, value) &&
         acceptsHAnimMotionInput(ctx, scene, node, field, value) &&
         acceptsHAnimHumanoidValue(ctx, scene, node, field, value) &&
         acceptsHAnimGeometryInput(ctx, scene, node, field, value) &&
         acceptsAcousticInput(node, field, value) &&
         acceptsSoundInput(node, field, value) &&
         acceptsLineInput(node, field, value);
}

bool isStaticGroupField(const X3DNode *node, std::string_view field) {
  return (field == "children" || field == "bboxCenter" || field == "bboxSize") &&
      dynamic_cast<const x3d::nodes::StaticGroup *>(node) != nullptr;
}

// A value for an interface field: its declared type, or token text where the
// body field may be an enum.
bool interfaceAccepts(const X3DExecutionContext::ProtoInterfaceField &iface,
                      const std::any &value) {
  if (anyMatchesFieldType(value, iface.type)) return true;
  return value.type() == typeid(std::string) &&
         (iface.type == X3DFieldType::SFString || iface.type == X3DFieldType::MFString);
}
} // namespace

bool X3DExecutionContext::declaresVersion(const X3DNode &node, core::X3DVersion version) const {
  const auto declared = sourceVersionOf(*this, scene_, node);
  return declared && !(*declared < version);
}

FieldWriteResult X3DExecutionContext::postEvent(X3DNode *node, const std::string &field, std::any value) {
  const auto iface = protoInterfaceField(node, field, false);
  if (!iface) return postPhysicalEvent(node, field, std::move(value));
  if (removedNode(node)) return FieldWriteResult::DetachedNode;
  if (isStaticDescendant(node)) return FieldWriteResult::Filtered;
  if (!interfaceAccepts(*iface, value)) return FieldWriteResult::TypeMismatch;
  if (const auto r = nodeWriteResult(iface->targets, value); r != FieldWriteResult::Ok) return r;
  FieldWriteResult result = FieldWriteResult::Ok;
  for (const FieldAddress &target : iface->targets)
    if (auto r = postPhysicalEvent(target.node, target.field, value); r != FieldWriteResult::Ok)
      result = r;
  return result;
}

FieldWriteResult X3DExecutionContext::postEvent(const std::shared_ptr<X3DNode> &node,
                                                const std::string &field, std::any value) {
  auto &pending = cascade_.pending_;
  auto queued = pending.size();
  const auto result = postEvent(node.get(), field, std::move(value));
  // The context owns the nodes of the scene until their events are dropped.
  if (sceneNodes_.contains(node.get())) return result;
  for (; queued < pending.size(); ++queued)
    if (auto *boxed = std::get_if<EventCascade::Boxed>(&pending[queued].payload)) boxed->nodes = node;
  return result;
}

FieldWriteResult X3DExecutionContext::postPhysicalEvent(
    X3DNode *node, const std::string &field, std::any value) {
  if (!node) return FieldWriteResult::NullNode;
  if (removedNode(node)) return FieldWriteResult::DetachedNode;
  if (isStaticDescendant(node)) return FieldWriteResult::Filtered;
  // Reuse a previous delivery's binding only for the same generated type
  // at this address. Keep every occurrence as a seed so filters, observers
  // and ROUTEs still run at delivery.
  const auto *next = cascade_.endpoints_.nextPost(node, field);
  if (next && next->binding != EventCascade::noIndex) {
    const auto &binding = cascade_.generated_[next->binding];
    if (binding.effects.animationValue && binding.builtin == &typeid(*node) &&
        anyMatchesFieldType(value, binding.field->type)) {
      cascade_.pending_.emplace_back(cascade_.endpoints_.takeNext(*next), std::move(value),
                                     EventCascade::Origin::Seed);
      return FieldWriteResult::Ok;
    }
  }
  // Check the value now: a wrong type queued here would throw out of the
  // cascade at the next tick.
  const auto *reflected = findField(*node, field);
  std::string resolved;
  if (!reflected) resolved = resolveFieldAlias(node, *authorFields_, field);
  const auto &canonical = reflected ? field : resolved;
  if (isStaticGroupField(node, canonical)) return FieldWriteResult::Filtered;
  const auto *info = reflected;
  std::optional<FieldInfo> effective;
  if (!info || !isEffectiveReflectedField(*node, *info)) {
    effective = findEffectiveField(*node, *authorFields_, [&](const FieldInfo &f) {
      return f.x3dName == canonical || f.x3dName == field;
    });
    info = effective ? &*effective : nullptr;
  }
  if (!info) return FieldWriteResult::UnknownField;
  if (!valueFitsField(*node, *info, value)) return FieldWriteResult::TypeMismatch;
  const auto *physical = info->isNode() ? (reflected ? reflected : findField(*node, canonical)) : nullptr;
  if (!acceptsFieldValue(*this, scene_, *node, canonical, value, carriesNodes(value)) ||
      (physical && !acceptsHAnimInput(*this, scene_, *node, *physical, value)))
    return FieldWriteResult::Filtered;
  return cascade_.postEvent(node, field, std::move(value))
      ? FieldWriteResult::Ok : FieldWriteResult::TypeMismatch;
}

std::optional<X3DFieldType> X3DExecutionContext::fieldType(const X3DNode *node, const std::string &field) const {
  if (!node) return std::nullopt;
  for (const bool asSource : {false, true})
    if (const auto iface = protoInterfaceField(node, field, asSource)) return iface->type;
  const std::string canonical = resolveFieldAlias(node, *authorFields_, field);
  const auto info = findEffectiveField(*node, *authorFields_, [&](const FieldInfo &f) {
    return f.x3dName == canonical || f.x3dName == field;
  });
  if (info) return info->type;
  return std::nullopt;
}

FieldWriteResult X3DExecutionContext::postEvent(X3DNode *node, const std::string &field, const FieldValue &value) {
  if (auto declared = fieldType(node, field); declared && !sameWireType(*declared, value.type()))
    return FieldWriteResult::TypeMismatch;
  if (value.type() == X3DFieldType::MFEnum)
    return postEvent(node, field, std::any(*value.get<MFString>()));
  return postEvent(node, field, value.toAny());
}

FieldWriteResult X3DExecutionContext::writeField(X3DNode *node, const std::string &field,
                                                 const FieldValue &value) {
  if (auto declared = fieldType(node, field); declared && !sameWireType(*declared, value.type()))
    return FieldWriteResult::TypeMismatch;
  if (value.type() == X3DFieldType::MFEnum)
    return writeField(node, field, std::any(*value.get<MFString>()));
  return writeField(node, field, value.toAny());
}

void X3DExecutionContext::postOutputEvent(X3DNode *node, const std::string &field, std::any value) {
  if (removedNode(node) || isStaticDescendant(node)) return;
  cascade_.postOutputEvent(node, field, std::move(value));
}

FieldWriteResult X3DExecutionContext::writeField(X3DNode *node,
                                                 const std::string &field,
                                                 std::any value) {
  const auto iface = protoInterfaceField(node, field, false);
  if (!iface) return writePhysicalField(node, field, std::move(value));
  auto invocation = callbacks_.enter();
  if (removedNode(node)) return FieldWriteResult::DetachedNode;
  if (isStaticDescendant(node)) return FieldWriteResult::Filtered;
  if (iface->access == AccessType::OutputOnly) return FieldWriteResult::NotWritable;
  if (!interfaceAccepts(*iface, value)) return FieldWriteResult::TypeMismatch;
  if (const auto r = nodeWriteResult(iface->targets, value); r != FieldWriteResult::Ok) return r;
  FieldWriteResult result = FieldWriteResult::Ok;
  for (const FieldAddress &target : iface->targets)
    if (auto r = writePhysicalField(target.node, target.field, value); r != FieldWriteResult::Ok)
      result = r;
  return result;
}

// Nodes go to every body field that a PROTO field feeds, or to none.
FieldWriteResult X3DExecutionContext::nodeWriteResult(const std::vector<FieldAddress> &targets,
                                                      const std::any &value) {
  if (targets.size() > 1 && carriesNodes(value))
    for (const FieldAddress &target : targets)
      if (const auto r = nodeWriteResult(target.node, target.field, value); r != FieldWriteResult::Ok) return r;
  return FieldWriteResult::Ok;
}

// What writePhysicalField would answer for a value that holds nodes.
FieldWriteResult X3DExecutionContext::nodeWriteResult(X3DNode *node, const std::string &field,
                                                      const std::any &value) {
  if (!node) return FieldWriteResult::NullNode;
  if (removedNode(node)) return FieldWriteResult::DetachedNode;
  if (isStaticDescendant(node)) return FieldWriteResult::Filtered;
  const auto name = resolveFieldAlias(node, *authorFields_, field);
  const auto info = findEffectiveField(*node, *authorFields_, name);
  if (!info) return FieldWriteResult::UnknownField;
  if (info->access == AccessType::OutputOnly || !info->set) return FieldWriteResult::NotWritable;
  if (!valueFitsField(*node, *info, value)) return FieldWriteResult::TypeMismatch;
  return cascade_.acceptsInput({node, name}, value) ? FieldWriteResult::Ok : FieldWriteResult::Filtered;
}

FieldWriteResult X3DExecutionContext::writePhysicalField(
    X3DNode *node, const std::string &field, std::any value) {
  auto invocation = callbacks_.enter();
  if (!node) return FieldWriteResult::NullNode;
  if (removedNode(node)) return FieldWriteResult::DetachedNode;
  if (isStaticDescendant(node)) return FieldWriteResult::Filtered;
  FieldAddress address{node, field};
  const auto *info = findField(*node, field);
  FieldTable authorFields;
  if (!info) {
    authorFields = authorFields_->authorFields(*node);
    const auto named = [&](const FieldInfo &candidate) { return candidate.x3dName == field; };
    if (std::none_of(authorFields.begin(), authorFields.end(), named)) {
      address.field = resolveFieldAlias(node, field);
      info = findField(*node, address.field);
    }
  }
  if (info) {
    if (info->access == AccessType::OutputOnly || !info->set)
      return FieldWriteResult::NotWritable;
    if (!cascade_.acceptsInput(address, value)) return FieldWriteResult::Filtered;
    normalizeMotionFrame(address, value);
    std::any retained = info->get && info->isNode() ? info->get(*node) : std::any{};
    // add/remove MFNode inputs edit the stored list; retain what they drop.
    if (info->access == AccessType::InputOnly && info->type == X3DFieldType::MFNode)
      retained = cascade_.editNodeList(address, value, false);
    bool wroteEnumTokens = false;
    if (info->isEnum() && EventCascade::carriesEnumTokens(value)) {
      auto normalized = value;
      if (!EventCascade::normalizeEnumList(*node, *info, normalized))
        return FieldWriteResult::TypeMismatch;
      if (const auto *tokens = std::any_cast<std::string>(&normalized)) {
        if (!EventCascade::acceptsEnumString(*node, *info, *tokens))
          return FieldWriteResult::TypeMismatch;
        EventCascade::setEnumInput(*node, *info, *tokens);
        wroteEnumTokens = true;
      }
    }
    if (!wroteEnumTokens) {
      try {
        info->set(*node, value);
      } catch (const std::bad_any_cast &) {
        // The generated setter casts before changing storage.
        return FieldWriteResult::TypeMismatch;
      }
    }
    onFieldWritten(address, std::move(retained), value);
    // As a routed delivery does: set_spine replaces spine, and so on.
    if (!wroteEnumTokens)
      cascade_.replaceInitialValue(address, *info, value);
    return FieldWriteResult::Ok;
  }
  address.field = resolveFieldAlias(authorFields, field);
  for (const auto &authored : authorFields) {
    if (authored.x3dName != address.field) continue;
    if (authored.access == AccessType::OutputOnly) return FieldWriteResult::NotWritable;
    if (!cascade_.acceptsInput(address, value)) return FieldWriteResult::Filtered;
    if (!anyMatchesFieldType(value, authored.type)) return FieldWriteResult::TypeMismatch;
    std::any retained = authored.get && authored.isNode() ? authored.get(*node) : std::any{};
    authorFields_->setValue(*node, address.field, value);
    onFieldWritten(address, std::move(retained), value);
    return FieldWriteResult::Ok;
  }
  return FieldWriteResult::UnknownField;
}

namespace {
FieldWriteEffects prepareField(const X3DNode &, const FieldInfo &);
}

void X3DExecutionContext::installFieldWriteObserver() {
  cascade_.context_ = this;
  cascade_.prepareField_ = prepareField;
  cascade_.normalizeInput_ = normalizeMotionFrame;
  cascade_.observer_ = [this](const FieldAddress &a, std::any retained, const std::any &value,
                              const FieldWriteEffects *effects) {
    onFieldWritten(a, std::move(retained), value, effects);
  };
  // A node is never its own ancestor (§4.3.2): a node-field write that would
  // make it one (a Script adding a Group's ancestor to its children) is
  // refused, as the load-time CycleBreaker severs such an edge.
  cascade_.fieldFilter_ = [this](const FieldAddress &a, const std::any &value, const FieldWriteEffects *effects) {
    if (!a.node) return true;
    if (retiringBindingSources_.contains(a.node))
      return a.field == "isBound" || a.field == "bindTime";
    const bool nodeValue = carriesNodes(value);
    if (effects && effects->animationValue && !nodeValue) return true;
    if (isStaticGroupField(a.node, a.field)) return false;
    if (!acceptsFieldValue(*this, scene_, *a.node, a.field, value, nodeValue)) return false;
    if (!nodeValue) return true;
    const FieldInfo *f = findField(*a.node, a.field);
    const std::any added = f ? addedNodes(*a.node, *f, value) : value;
    if (a.field != "removeChildren" && wouldCrossStaticGroup(cascade_.frozen_.empty() ? added : value)) return false;
    // The field must be a containment field of the node itself.
    if (!f || !f->isNode() || reportsOnly(*f)) return true;
    return acceptsHAnimInput(*this, scene_, *a.node, *f, value) && !wouldContain(*a.node, added);
  };
}

const DirtyTracker &X3DExecutionContext::dirtyTracker() const { return dirty_; }

bool X3DExecutionContext::hasPendingFieldChanges() const {
  return !pendingDirty_.changedNodes().empty();
}

void X3DExecutionContext::markActiveChildChanged(X3DNode *n) {
  if (n) dirty_.markDirty(n, DirtyActiveChild);
}

void X3DExecutionContext::markContentRefreshed(const X3DNode *n) {
  if (n) dirty_.markDirty(n, DirtyField);
}

static bool isChildList(std::string_view field) {
  return field == "children" || field == "addChildren" || field == "removeChildren";
}

void X3DExecutionContext::onFieldWritten(const FieldAddress &a, std::any retained, const std::any &value,
                                         const FieldWriteEffects *effects) {
  // The nodes the write replaced: when all are still children of the node,
  // the write only added nodes (see classifyDirty).
  ChildEdit edit;
  const auto before = sceneTopologyRevision_;
  edit.parent = a.node;
  bool known = false;
  if (retained.has_value()) {
    if (const auto *one = std::any_cast<SFNode>(&retained)) {
      known = true;
      if (*one) edit.replaced.push_back(one->get());
    } else if (const auto *list = std::any_cast<MFNode>(&retained)) {
      known = true;
      // A routed addChildren or removeChildren queues a second write of the
      // final children list. Only fold that publication into an unchanged edit.
      if (a.field == "children" &&
          (draining_ ? draining_->parent == a.node
                     : placementEdit_.added && placementEdit_.parents.front() == a.node &&
                           placementEdit_.after == before))
        if (const auto *current = std::any_cast<MFNode>(&value)) edit.echo = *current == *list;
      for (const auto &n : *list)
        if (n) edit.replaced.push_back(n.get());
    }
    // ISO/IEC 19775-1 §4.4.3: retain removed nodes until their callbacks return.
    if (ticking_ || cascade_.processDepth_ != 0)
      retainedNodeValues_.push_back(std::move(retained));
  }
  classifyDirty(a, known ? &edit : nullptr, effects);
  if (sceneTopologyRevision_ == before + 1 + edit.steps) {
    if (draining_ && draining_->parent == a.node)
      ++draining_->steps;
    else if (edit.echo)
      placementEdit_.after = sceneTopologyRevision_;
    else if (edit.scoped)
      if (typeid(*a.node) == typeid(nodes::Group) || typeid(*a.node) == typeid(nodes::Transform))
        recordChildEdit(a.node, isChildList(a.field) ? edit.replaced : std::vector<const X3DNode *>{},
                        core::nodeCast<const nodes::X3DGroupingNode>(*a.node).getChildren(), before, std::move(edit));
  }
  if (!state_->fieldListeners_.empty() || state_->protoInterfaces_.hasSources()) notifyFieldListeners(a, value);
}

// Record a child list that lost members, gained them, or both. A reordered
// list is not recorded: its placements must be replaced.
void X3DExecutionContext::recordChildEdit(const X3DNode *parent, const std::vector<const X3DNode *> &before,
                                          const MFNode &now,
                                          std::uint64_t revision, ChildEdit &&edit) {
  auto &last = placementEdit_;
  // Edits of one list between two ticks, or within one, act as a single edit.
  const bool joins = last.after == revision && last.added && last.parents.front() == parent &&
                     last.generation == tickGeneration_ && last.ticking == ticking_;
  // Only the first USE of a node in one list is drawn.
  const auto diff = diffNodeLists(before, now);
  if (!diff.ordered) return;
  NodeSet added;
  for (const std::size_t at : diff.joined) added.insert(now[at].get());
  // A member can leave and come back while the removals drain, or in a later
  // edit. What an earlier one dropped was not in `before`.
  NodeLookup current(now);
  if (std::ranges::any_of(edit.dropped, [&](const auto *node) { return current.contains(node); }) ||
      (joins && !added.empty() && std::ranges::any_of(last.dropped, [&](const auto *node) { return added.contains(node); })))
    return;
  if (!joins) last = {revision, 0, {parent}, NodeSet{}, {}, tickGeneration_};
  last.after = sceneTopologyRevision_;
  for (const auto *node : diff.left) last.added->erase(node);
  last.added->merge(added);
  last.ticking = ticking_;
  const auto append = [](auto &to, const auto &from) { to.insert(to.end(), from.begin(), from.end()); };
  append(last.dropped, edit.dropped);
  append(last.retired, edit.retired);
  append(last.kept, edit.kept);
}

// PROTO body nodes beside the scene place nothing, so the edit that brought
// their instance still says which placements changed.
void X3DExecutionContext::recordPeerEdit(const Scene &scene, const std::vector<const X3DNode *> &peers,
                                         std::uint64_t revision, ChildEdit &&edit) {
  auto &last = placementEdit_;
  if (last.after != revision || !last.added || last.generation != tickGeneration_ || last.ticking != ticking_)
    recordChildEdit(nullptr, rawNodes(scene.rootNodes), scene.rootNodes, revision, {});
  last.after = sceneTopologyRevision_;
  const auto append = [](auto &to, const auto &from) { to.insert(to.end(), from.begin(), from.end()); };
  append(last.peers, peers);
  append(last.retired, edit.retired);
  append(last.kept, edit.kept);
}

namespace {
constexpr std::uint64_t kPickSources = kKindPickMeshSource | kKindLayoutFrameSource | kKindDrawnWidth;

FieldWriteEffects dirtyEffect(std::string_view field, std::uint64_t kind, const FieldInfo *info) {
  const bool isNodeField = info && info->isNode();
  // Sensor reports still own references and deliver events. Neither spatial
  // index follows these edges. GeoLOD.children, which places tiles, is excluded
  // by reportsOnly(). Any ROUTE destination gets its own write effects.
  if (isNodeField && reportsOnly(*info))
    return {DirtyField, true, true, true, bool(kind & kKindTransform), bool(kind & kPickSources)};
  // X3D 4.1 load reports describe the loaded image without changing what is drawn.
  if ((kind & kKindTextureLoad) &&
      (field == "width" || field == "height" || field == "depth" ||
       field == "colorDepth" || field == "hasSound"))
    return {DirtyNone, false, false, false, bool(kind & kKindTransform), bool(kind & kPickSources)};
  // §40: these controls and the isActive report affect the live frame.
  // Its bounds follow the simulation, while the placement and template stay put.
  if ((kind & kKindParticleSystem) &&
      (field == "enabled" || field == "isActive" || field == "createParticles" ||
       field == "maxParticles" || field == "particleLifetime" || field == "lifetimeVariation" ||
       field == "particleSize"))
    return {DirtyBounds, false, false, false, bool(kind & kKindTransform), bool(kind & kPickSources)};
  // The §15.4.2 outputs report a layout that was already made: the mesh stays,
  // but the box and the pick mesh follow the fonts.
  if ((kind & kKindText) && (field == "origin" || field == "lineBounds" || field == "textBounds"))
    return {DirtyBounds, false, false, false, bool(kind & kKindTransform), bool(kind & kPickSources)};
  static constexpr std::string_view kTRS[] = {
      "translation", "rotation", "scale", "center", "scaleOrientation"};
  static constexpr std::string_view kChildren[] = {"children", "addChildren", "removeChildren"};
  unsigned flags = DirtyField;
  bool nodeReferencesChanged = false;
  const bool isTransformNode = kind & kKindTransform;
  for (std::string_view f : kChildren)
    if (field == f) { flags = DirtyChildren; nodeReferencesChanged = true; }
  // Other node-valued fields participate in the scene indexes, not just
  // grouping children. Shape.geometry and geometry.coord replacements can
  // release their old node immediately and must refresh both indexes.
  if (isNodeField) {
    flags |= DirtyChildren;
    nodeReferencesChanged = true;
  }
  // Switch selection changes preserve node references and the transform
  // index. A PROTO/Script field that happens to be named whichChoice is an
  // ordinary field write and keeps DirtyField.
  if ((kind & kKindSwitch) && field == "whichChoice")
    flags = DirtyActiveChild;
  // visible changes active traversal even when the hidden branch emitted no
  // RenderItems, so it must invalidate the extraction baseline.
  if (field == "visible") flags |= DirtyChildren;
  // ISO/IEC 19775-1 §35.4.2: order selects the rendered Layer placements.
  if ((kind & kKindLayerSet) && field == "order")
    flags |= DirtyChildren;
  if (isTransformNode)
    for (std::string_view f : kTRS)
      if (field == f) flags = DirtyLocalTransform;
  if ((kind & kKindHAnimJoint) &&
      (field == "llimit" || field == "ulimit" ||
       field == "limitOrientation" || field == "stiffness"))
    flags = DirtyHint;
  if (isTransformNode && (field == "geoCoords" || field == "geoCenter"))
    flags = DirtyLocalTransform; // §25.3.3 / §25.3.10 dynamic tangent anchors
  // geoSystem selects the frame's spatial reference, so it changes the local
  // matrix too; TransformSystem's cached local matrix refreshes only on this bit.
  if (isTransformNode && field == "geoSystem") flags |= DirtyLocalTransform;

  static constexpr std::string_view kBounds[] = {"size", "radius", "height", "bottomRadius",
      "point", "coord", "controlPoint", "crossSection", "spine", "scale",
      "geometry", "bboxSize", "string", "maxExtent"};
  // A Transform's scale moves its box in the parent's frame, as its translation
  // does. BoundsSystem reads that from DirtyLocalTransform.
  if (flags != DirtyLocalTransform)
    for (std::string_view f : kBounds)
      if (field == f) { flags |= DirtyBounds; break; }
  if (flags & DirtyChildren) flags |= DirtyBounds;
  return {flags, isNodeField, false, nodeReferencesChanged, isTransformNode,
          bool(kind & kPickSources)};
}

FieldWriteEffects prepareField(const X3DNode &node, const FieldInfo &info) {
  const auto kind = nodeKind(&node);
  auto effects = dirtyEffect(info.x3dName, kind, &info);
  // These native animation channels have a value setter, no paired
  // initializeOnly field, and no domain-specific input constraint.
  if (info.set && !info.isNode() && !info.isEnum()) {
    const auto &name = info.x3dName;
    effects.animationValue =
        ((kind & kKindTimeSensor) && info.access == AccessType::OutputOnly) ||
        ((kind & kKindInterpolator) && (name == "set_fraction" || name == "value_changed")) ||
        (typeid(node) == typeid(nodes::Transform) && effects.flags == DirtyLocalTransform) ||
        ((kind & kKindCollidable) && (name == "translation" || name == "rotation")) ||
        (typeid(node) == typeid(nodes::RigidBody) &&
         (name == "position" || name == "orientation" ||
          name == "linearVelocity" || name == "angularVelocity"));
    prepareAnimationWrite(node, name, effects);
  }
  return effects;
}

FieldWriteEffects fieldDirtyEffect(const FieldAddress &a, const DynamicFieldStore &authorFields) {
  const auto *type = &typeid(*a.node);
  // A few fields recur across thousands of instances. Check the type and
  // full name on a hit so collisions only cost another reflection lookup.
  struct RecentField {
    const std::type_info *type = nullptr;
    std::string_view name;
    FieldWriteEffects effect;
  };
  thread_local std::array<RecentField, 64> recent{};
  auto &hint = recent[((reinterpret_cast<std::uintptr_t>(type) >> 3) + a.field.size()) % recent.size()];
  if (hint.type == type && hint.name == a.field) return hint.effect;
  const auto kind = nodeKind(a.node);
  const auto *info = findField(*a.node, a.field);
  if (info && isEffectiveReflectedField(*a.node, *info)) {
    const auto effect = dirtyEffect(a.field, kind, info);
    // Only the factory's concrete types have an immutable table. The hint
    // borrows its canonical name and never holds a node or an authored field.
    if (isGeneratedType(*a.node)) hint = {type, info->x3dName, effect};
    return effect;
  }
  const auto effective = findEffectiveField(*a.node, authorFields, a.field);
  return dirtyEffect(a.field, kind, effective ? &*effective : nullptr);
}
} // namespace

void X3DExecutionContext::classifyDirty(const FieldAddress &a,
                                        ChildEdit *edit,
                                        const FieldWriteEffects *prepared) {
  if (!a.node) return;
  // An unattached node can be edited immediately without its lifetime
  // extending to the next scene tick.
  const bool track = ticking_ || !sceneGraphBuilt_ || sceneNodes_.contains(a.node) ||
                     (draining_ && draining_->arriving && draining_->arriving->contains(a.node)) ||
                     (state_->arriving_ && state_->arriving_->contains(a.node));
  FieldWriteEffects effect;
  if (prepared) {
    effect = *prepared;
  } else if (track) {
    effect = fieldDirtyEffect(a, *authorFields_);
  } else {
    const auto kind = nodeKind(a.node);
    effect.transform = kind & kKindTransform;
    effect.pickSource = kind & kPickSources;
  }
  if (track && effect.flags != DirtyNone) {
    if (effect.nodeField) {
      ++sceneTopologyRevision_; // updateChildReferences follows the edges
      if (!effect.reportsNodes) structureChanges_.add(sceneTopologyRevision_, a.node);
    }
    dirty_.markDirty(a.node, effect.flags);
    if (!ticking_) pendingDirty_.markDirty(a.node, effect.flags);
    if (effect.pickSource && hasNodeKind(a.node, kKindGeoOrigin))
      for (const auto *frame : transforms_.framesOf(a.node)) {
        dirty_.markDirty(frame, DirtyLocalTransform);
        if (!ticking_) pendingDirty_.markDirty(frame, DirtyLocalTransform);
      }
    if (edit && edit->echo) {
      if (layersTopology_ + 1 == sceneTopologyRevision_) ++layersTopology_;
    } else if (effect.referencesChanged) {
      updateChildReferences(a, edit);
      if (a.field == "children" || a.field == "layers") state_->pick_.invalidateOrder();
    }
  }
  if (effect.transform) state_->viewpointFrame_.transformWritten(a.node);
  if (effect.pickSource) state_->pick_.fieldWritten(a.node);
}

} // namespace x3d::runtime
