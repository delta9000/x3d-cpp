// X3DProtoExpand.cpp — out-of-line definitions for X3DProtoExpand.hpp.
// PROTO instance expansion.

#include "X3DProtoExpand.hpp"
#include "DynamicField.hpp"
#include "FieldRead.hpp"
#include "FieldTypeMatch.hpp"
#include "FieldValueIO.hpp"
#include "InlineExpand.hpp"
#include "ProtoNameMaps.hpp"
#include "RecursionLimits.hpp"
#include "ResourceBudget.hpp"
#include "X3DDocument.hpp"
#include "X3DProtoClone.hpp"
#include "X3DProtoFieldOrder.hpp"
#include "parse/AssetDocumentResolvers.hpp"
#include "validate/ProfileFit.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <any>
#include <cstddef>
#include <exception>
#include <new>
#include <span>
#include <string_view>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace x3d::runtime::proto_detail {

void collectDefinitionDepthIssues(const ProtoDeclaration &root, Profile profile,
                                  std::set<std::string> &issues) {
  if (profile != Profile::Full && profile != Profile::Immersive) return;
  std::unordered_map<const ProtoDeclaration *, unsigned> checkedDepths;
  const auto walk = [&](auto &&self, const ProtoDeclaration &decl, unsigned depth) -> void {
    auto &deepest = checkedDepths[&decl];
    if (depth <= deepest) return;
    deepest = depth;
    if (depth > 5) {
      issues.insert("PROTO '" + decl.name + "' exceeds 5 definition levels in " +
                    toString(profile));
      return;
    }
    // A PROTO instance can reach another definition scope. Only declarations
    // authored under this declaration increase its lexical depth.
    forEachAuthoredStatement(decl.body, [&](const ProtoBodyStatement &statement) {
      if (statement.proto) self(self, *statement.proto, depth + 1);
    });
  };
  walk(walk, root, 1);
}

static void bindProgrammaticProto(ProtoInstance &instance, const Scene &scene) {
  if (!instance.declarationUnavailableAtRead && !instance.declaration && !instance.externDeclaration)
    instance.declaration = scene.findProto(instance.name);
}

std::optional<FieldInfo> findIsBodyField(const X3DNode &n,
                                        const std::string &name,
                                        AccessType interfaceAccess,
                                        const DynamicFieldStore &store) {
  const auto find = [&](std::string_view fieldName) {
    return findEffectiveField(n, store, fieldName);
  };
  if (auto exact = find(name)) return exact;
  std::string base;
  if (interfaceAccess == AccessType::InputOnly && name.rfind("set_", 0) == 0)
    base = name.substr(4);
  else if (interfaceAccess == AccessType::OutputOnly && name.size() > 8 &&
           name.compare(name.size() - 8, 8, "_changed") == 0)
    base = name.substr(0, name.size() - 8);
  if (base.empty()) return std::nullopt;
  auto field = find(base);
  return field && field->access == AccessType::InputOutput ? field : std::nullopt;
}

const ProtoField * interfaceField(const ProtoDeclaration &d,
                                  const std::string &name) {
  for (const auto &p : d.interface) if (p.name == name) return &p;
  return nullptr;
}

const ProtoField *findNestedIsField(const std::vector<ProtoField> &fields,
                                    const std::string &name, AccessType outerAccess) {
  if (outerAccess == AccessType::InputOnly)
    return findProtoRouteField(fields, name, false);
  if (outerAccess == AccessType::OutputOnly)
    return findProtoRouteField(fields, name, true);
  for (const auto &field : fields)
    if (field.name == name) return &field;
  return nullptr;
}

const ProtoFieldValue * instanceValue(const ProtoInstance &inst,
                                             const std::string &name) {
  for (const auto &v : inst.fieldValues) if (v.name == name) return &v;
  return nullptr;
}

void setInstanceFieldValue(ProtoInstance &inst, ProtoFieldValue &&fv) {
  for (auto &v : inst.fieldValues) {
    if (v.name == fv.name) {
      v = std::move(fv);
      return;
    }
  }
  inst.fieldValues.push_back(std::move(fv));
}

bool resolveForwardedValue(const ProtoFieldValue *override_,
                           const ProtoField &pf, ProtoFieldValue &out) {
  if (override_) {
    out.sourceUnits = override_->sourceUnits;
    out.sourceBaseUrl = override_->sourceBaseUrl;
  }
  if (pf.type == X3DFieldType::SFNode || pf.type == X3DFieldType::MFNode) {
    if (override_ && override_->value.has_value())
      out.value = override_->value; // mistyped input: let the setter diagnose it
    else
      out.nodeValue = override_ ? override_->nodeValue : pf.nodeDefault;
    return true;
  }
  if (override_ && override_->value.has_value()) {
    out.value = override_->value;
  } else if (override_ && !override_->nodeValue.empty()) {
    out.nodeValue = override_->nodeValue;
  } else if (pf.value.has_value()) {
    out.value = pf.value;
  } else if (!pf.nodeDefault.empty()) {
    out.nodeValue = pf.nodeDefault;
  } else {
    return false;
  }
  return true;
}

void attachToParent(const std::shared_ptr<X3DNode> &parent,
                    const std::string &field,
                    const std::shared_ptr<X3DNode> &primary) {
  if (auto *opaqueParent = dynamic_cast<UnknownNode *>(parent.get())) {
    opaqueParent->children.push_back(
        {field == primary->defaultContainerField() ? std::string() : field, primary});
    return;
  }
  std::string slot = field.empty() ? primary->defaultContainerField() : field;
  // A metadata node's "value" default applies only under a MetadataSet.
  if (field.empty() && slot == "value" && !findField(*parent, slot)) slot = "metadata";
  const FieldInfo *fi = findField(*parent, slot);
  if (!fi || !fi->set) return;
  if (fi->type == X3DFieldType::SFNode) {
    fi->set(*parent, std::any(primary));
  } else if (fi->type == X3DFieldType::MFNode) {
    auto kids =
        std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(fi->get(*parent));
    kids.push_back(primary);
    fi->set(*parent, std::any(std::move(kids)));
  }
}

std::shared_ptr<X3DNode> materializeCallerNode(
    const std::shared_ptr<X3DNode> &source, Scene &scene,
    const x3d::codec::ProtoDeclarationResolver &resolver,
    const std::string &baseUrl, ExpandGuard &guard,
    std::vector<ProtoWarning> &warnings, ExpandContext &context) {
  if (!source) return nullptr;
  if (auto wrapper = std::dynamic_pointer_cast<ProtoInstanceTemplate>(source)) {
    if (auto found = context.callerResults.find(source);
        found != context.callerResults.end())
      return found->second;
    if (context.replaceOnly) return source;
    if (!context.activeCallerTemplates.insert(source).second) {
      warnings.push_back({ProtoWarning::Kind::RecursionLimit,
                          wrapper->instance.name, "cyclic node fieldValue"});
      return source;
    }
    try {
      ProtoInstance nested = wrapper->instance;
      nested.DEF = wrapper->getDEF();
      const auto originalPlacement = nested.placementTemplate;
      nested.placementTemplate = source;
      bindProgrammaticProto(nested, scene);
      for (auto &value : nested.fieldValues)
        for (auto &node : value.nodeValue)
          node = materializeCallerNode(node, scene, resolver, baseUrl, guard,
                                       warnings, context);
      std::shared_ptr<X3DNode> primary;
      {
        DepthScope ds(guard);
        primary = expandInstance(nested, scene, resolver, baseUrl, guard,
                                 warnings, &context);
      }
      nested.placementTemplate = originalPlacement;
      // A failed EXTERN or missing declaration remains a serializable template.
      // The transaction still remembers the attempt, so USE aliases warn once.
      auto result = primary ? primary : source;
      context.callerResults[source] = result;
      if (primary) {
        if (!nested.builtinFallback) scene.expandedSources[primary.get()] = std::move(nested);
        if (!wrapper->getDEF().empty()) {
          auto def = scene.defs.find(wrapper->getDEF());
          if (def != scene.defs.end() && def->second == source)
            def->second = primary;
        }
      }
      context.activeCallerTemplates.erase(source);
      return result;
    } catch (...) {
      context.callerResults[source] = source;
      context.activeCallerTemplates.erase(source);
      throw;
    }
  }
  if (!context.visitedCallerNodes.insert(source).second) return source;
  if (auto *opaqueNode = dynamic_cast<UnknownNode *>(source.get()))
    for (auto &child : opaqueNode->children)
      child.node = materializeCallerNode(child.node, scene, resolver, baseUrl, guard,
                                         warnings, context);
  const auto replaceField = [&](const FieldInfo &field, auto set) {
    if (field.type == X3DFieldType::SFNode) {
      auto child = std::any_cast<std::shared_ptr<X3DNode>>(field.get(*source));
      auto result = materializeCallerNode(child, scene, resolver, baseUrl,
                                          guard, warnings, context);
      if (result != child) set(std::any(result));
    } else if (field.type == X3DFieldType::MFNode) {
      auto children = std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(
          field.get(*source));
      bool changed = false;
      for (auto &child : children) {
        auto result = materializeCallerNode(child, scene, resolver, baseUrl,
                                            guard, warnings, context);
        changed |= result != child;
        child = std::move(result);
      }
      if (changed) set(std::any(std::move(children)));
    }
  };
  for (const FieldInfo &field : source->fields()) {
    if (!field.get || !field.set) continue;
    replaceField(field, [&](auto value) { field.set(*source, std::move(value)); });
  }
  for (const FieldInfo &field : scene.authorFields->authorFields(*source)) {
    if (!field.get || field.access == AccessType::OutputOnly) continue;
    replaceField(field, [&](auto value) {
      scene.authorFields->setValue(*source, field.x3dName, std::move(value));
    });
  }
  return source;
}

// True when `target` is `root` or a node beneath it, through reflected node
// fields, author node fields or unknown-node children.
bool containsNode(const std::shared_ptr<X3DNode> &root, const X3DNode *target,
                  const DynamicFieldStore &authorFields) {
  std::unordered_set<const X3DNode *> seen;
  std::vector<const X3DNode *> pending{root.get()};
  while (!pending.empty()) {
    const X3DNode *node = pending.back();
    pending.pop_back();
    if (!node || !seen.insert(node).second) continue;
    if (node == target) return true;
    forEachChildNode(*node, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) {
      pending.push_back(child.get());
    });
    for (const FieldInfo &field : authorFields.authorFields(*node)) {
      const std::any value = authorFields.getValue(*node, field.x3dName);
      if (const auto *child = std::any_cast<SFNode>(&value))
        pending.push_back(child->get());
      else if (const auto *children = std::any_cast<MFNode>(&value))
        for (const auto &child : *children) pending.push_back(child.get());
    }
    if (const auto *opaque = dynamic_cast<const UnknownNode *>(node))
      for (const auto &child : opaque->children) pending.push_back(child.node.get());
  }
  return false;
}

} // namespace x3d::runtime::proto_detail
namespace x3d::runtime {

ProtoPeersByPrimary protoPeersInSceneOrder(const Scene &scene) {
  if (scene.protoPeerPlacements.empty()) return {};
  std::unordered_map<const X3DNode *, const X3DNode *> inlinePlacements;
  for (const auto &[group, original] : scene.expandedInlines)
    inlinePlacements.emplace(original.get(), group);
  const auto placed = [&](const X3DNode *node) {
    const auto replacement = inlinePlacements.find(node);
    return replacement == inlinePlacements.end() ? node : replacement->second;
  };
  ProtoPeersByPrimary peers;
  for (const auto &entry : scene.protoPeerPlacements) {
    const auto primary = entry.primary.lock();
    const auto peer = entry.peer.lock();
    // An expired primary leaves a detached peer, which must not be listed
    // as an independent scene root.
    if (peer) peers[placed(primary.get())].push_back(placed(peer.get()));
  }
  return peers;
}

static void addPendingPrototypeFields(const ProtoInstance &instance, Scene &scene) {
  const auto placeholder = instance.placementTemplate.lock();
  const auto *declaration = instance.declaration.get();
  if (!placeholder || (!instance.externDeclaration && !declaration)) return;
  const auto &interface = instance.externDeclaration
      ? instance.externDeclaration->interface : declaration->interface;
  if (interface.empty()) return;
  std::vector<AuthorFieldDecl> fields;
  std::unordered_map<const X3DNode *, SFNode> clones;
  for (const auto &field : interface) {
    std::any value;
    if (field.access == AccessType::InputOutput || field.access == AccessType::InitializeOnly) {
      value = fieldTypeDefault(field.type);
      if (const auto *authored = proto_detail::instanceValue(instance, field.name)) {
        if (anyMatchesFieldType(authored->value, field.type)) {
          value = authored->value;
        } else if (field.type == X3DFieldType::SFNode && !authored->nodeValue.empty()) {
          value = authored->nodeValue.front();
        } else if (field.type == X3DFieldType::MFNode) {
          value = authored->nodeValue;
        }
      } else if (!instance.externDeclaration) {
        const CloneContext cloneContext{declaration->authorFields.get(), scene.authorFields.get(),
                                        declaration->createNode};
        if (field.type == X3DFieldType::SFNode && !field.nodeDefault.empty()) {
          value = deepClone(field.nodeDefault.front(), clones, cloneContext);
        } else if (field.type == X3DFieldType::MFNode) {
          MFNode nodes;
          for (const auto &node : field.nodeDefault)
            nodes.push_back(deepClone(node, clones, cloneContext));
          value = std::move(nodes);
        } else if (field.value.has_value()) {
          value = field.value;
        }
      }
    }
    fields.push_back({field.name, field.type, field.access, std::move(value)});
  }
  scene.authorFields->addAuthorFields(placeholder, fields);
  for (const auto &field : fields)
    if (field.access == AccessType::OutputOnly)
      scene.authorFields->setValue(*placeholder, field.x3dName, fieldTypeDefault(field.type));
}

static void checkExternInterface(const ProtoInstance &instance, const ProtoDeclaration &definition,
                                 const std::string &base, std::vector<ProtoWarning> &warnings) {
  const auto &external = *instance.externDeclaration;
  for (const auto &field : external.interface) {
    if (field.name == "metadata") continue; // every prototype instance has this field
    const auto *provided = proto_detail::interfaceField(definition, field.name);
    if (provided && sameWireType(field.type, provided->type)) continue;
    const std::string prefix = "EXTERNPROTO field '" + field.name + "'";
    std::string detail = provided
        ? prefix + " has type " + x3d::codec::fieldTypeName(field.type) +
            ", but implementation declares " + x3d::codec::fieldTypeName(provided->type)
        : prefix + " is missing from the implementation";
    warnings.push_back({ProtoWarning::Kind::InterfaceMismatch, instance.name, std::move(detail),
                        {extract::ResourceDiagnostic::Reason::InterfaceMismatch,
                         external.sourceBaseUrl.value_or(base), {}, "ExternProtoDeclare",
                         external.name, field.name}});
  }
}

static ModelCapabilities declaringCapabilities(const ProtoInstance &instance, const Scene &scene) {
  const auto &external = *instance.externDeclaration;
  return (external.sourceBaseUrl || external.sourceVersion)
      ? ModelCapabilities{external.sourceProfile, external.sourceVersion, external.sourceComponents}
      : ModelCapabilities{scene.sourceProfile, scene.sourceVersion, scene.sourceComponents};
}

static std::shared_ptr<ProtoDeclaration> resolveCompatibleExtern(
    const ProtoInstance &instance, const Scene &scene,
    const x3d::codec::ProtoDeclarationResolver &resolve, const std::string &base,
    std::vector<ProtoWarning> &warnings, std::size_t &candidateIndex) {
  const auto &external = *instance.externDeclaration;
  const auto sourceBase = external.sourceBaseUrl.value_or(base);
  const auto source = declaringCapabilities(instance, scene);
  if (!source.limitsReferences()) return resolve(external.url, sourceBase);

  for (; candidateIndex < external.url.size(); ++candidateIndex) {
    const auto &url = external.url[candidateIndex];
    if (url.empty()) continue;
    auto candidate = resolve({url}, sourceBase);
    if (!candidate) continue;
    const ModelCapabilities model{candidate->sourceProfile, candidate->sourceVersion,
                                  candidate->sourceComponents};
    const auto shortfalls = modelComponentShortfalls(source, model);
    if (shortfalls.empty()) return candidate;
    for (const auto &[component, level] : shortfalls) {
      const std::string detail = "external PROTO requires component " + component + ":" +
          std::to_string(level) + " above the declaring document's capabilities";
      if (std::any_of(warnings.begin(), warnings.end(), [&](const ProtoWarning &warning) {
            return warning.kind == ProtoWarning::Kind::CapabilityMismatch &&
                   warning.resource.sourceUrl == sourceBase && warning.resource.url == url &&
                   warning.resource.nodeDEF == external.name && warning.detail == detail;
          }))
        continue;
      warnings.push_back({ProtoWarning::Kind::CapabilityMismatch, instance.name, detail,
                          {extract::ResourceDiagnostic::Reason::CapabilityMismatch, sourceBase,
                           url, "ExternProtoDeclare", external.name, "url"}});
    }
  }
  return nullptr;
}

struct PreparedPrototype {
  Scene::ProtoExpansionFrame frame;
  std::vector<ProtoBodyStatement> body;
  std::optional<UnreadableDocument> unreadable = {}; // why an external frame has no declaration
};

static const std::string &declarationOrigin(const Scene::ProtoExpansionFrame &frame) {
  const auto &source = frame.declaration->sourceDocumentUrl;
  return source.empty() ? frame.candidateDocument : source;
}

static bool sameDeclaration(const Scene::ProtoExpansionFrame &left,
                            const Scene::ProtoExpansionFrame &right) {
  if (left.declaration == right.declaration) return true;
  if (left.declaration->name != right.declaration->name) return false;
  const auto &leftSource = declarationOrigin(left);
  return !leftSource.empty() && leftSource == declarationOrigin(right);
}

static void warnRecursiveDeclaration(const ProtoInstance &instance,
                                     const Scene::ProtoExpansionFrame &frame,
                                     const std::string &base, std::vector<ProtoWarning> &warnings) {
  const bool external = bool(instance.externDeclaration);
  warnings.push_back({ProtoWarning::Kind::RecursionLimit, instance.name,
      "recursive prototype declaration '" + frame.declaration->name + "'",
      {extract::ResourceDiagnostic::Reason::Cycle, base, declarationOrigin(frame),
       external ? "ExternProtoDeclare" : "ProtoDeclare", instance.name, external ? "url" : ""}});
}

struct ActiveDeclaration {
  ExpandGuard &guard;
  ActiveDeclaration(ExpandGuard &guard, const Scene::ProtoExpansionFrame &frame) : guard(guard) {
    guard.activeDeclarations.push_back(frame);
  }
  ~ActiveDeclaration() { guard.activeDeclarations.pop_back(); }
};

static auto firstBodyNode(const std::vector<ProtoBodyStatement> &body) {
  return std::ranges::find_if(body, [](const ProtoBodyStatement &statement) {
    return statement.kind == ProtoBodyStatement::Kind::Node ||
           statement.kind == ProtoBodyStatement::Kind::Instance;
  });
}

// The first node fixes the placement's concrete type. Resolve that chain
// before materializing peers, author fields or ROUTEs for an incomplete body.
// The resulting declarations are consumed by their matching primary calls.
static std::optional<Scene::PendingExternInstance> preparePrimaryChain(
    ProtoInstance instance, const Scene &scene, const x3d::codec::ProtoDeclarationResolver &resolver,
    std::string base, std::vector<ProtoWarning> &warnings, const ExpandGuard &guard,
    std::optional<Scene::ExternCandidate> &resume, std::vector<PreparedPrototype> &prepared) {
  const auto repeats = [&](const Scene::ProtoExpansionFrame &frame) {
    if (!frame.declaration) return false;
    const auto matches = [&](const auto &ancestor) { return sameDeclaration(frame, ancestor); };
    return std::ranges::any_of(guard.activeDeclarations, matches) ||
           std::ranges::any_of(prepared, [&](const auto &earlier) { return matches(earlier.frame); });
  };
  int remainingDepth = guard.maxDepth - guard.depth;
  while (remainingDepth-- > 0 && !instance.builtinFallback) {
    if (!prepared.empty()) parse_meter::chargeProtoInstance();
    Scene::ProtoExpansionFrame frame{instance.declaration, {}};
    auto &declaration = frame.declaration;
    LoadFailureScope failures;
    std::optional<UnreadableDocument> unreadable; // met before a pending candidate
    if (const auto &external = instance.externDeclaration) {
      Scene::ExternCandidate candidate{external, external->sourceBaseUrl.value_or(base)};
      const bool separateCandidates = declaringCapabilities(instance, scene).limitsReferences();
      if (resume && resume->base == candidate.base && resume->declaration->name == external->name &&
          resume->declaration->url == external->url) {
        candidate.index = resume->index;
        unreadable = std::move(resume->unreadable);
        resume.reset();
      }
      bool rejectedRecursion = false;
      for (;;) {
        try {
          declaration = resolveCompatibleExtern(instance, scene, resolver, base, warnings, candidate.index);
        } catch (const x3d::codec::ProtoPendingError &pending) {
          candidate.unreadable = unreadable ? std::move(unreadable) : failures.first();
          return Scene::PendingExternInstance{{}, pending.url(), std::move(candidate),
                                               guard.activeDeclarations, guard.depth};
        }
        frame.candidateDocument.clear();
        if (declaration && declaration->sourceDocumentUrl.empty() &&
            (separateCandidates || external->url.size() == 1)) {
          const auto &raw = external->url[candidate.index];
          const auto url = raw.substr(0, raw.find('#'));
          if (!url.empty())
            frame.candidateDocument = x3d::codec::asset_document_detail::resolveUrl(url, candidate.base);
        }
        if (!repeats(frame)) break;
        warnRecursiveDeclaration(instance, frame, candidate.base, warnings);
        rejectedRecursion = true;
        declaration.reset();
        if (!separateCandidates || ++candidate.index >= external->url.size()) break;
      }
      if (!declaration && rejectedRecursion) {
        prepared.clear();
        return std::nullopt;
      }
    } else if (repeats(frame)) {
      warnRecursiveDeclaration(instance, frame, base, warnings);
      prepared.clear();
      return std::nullopt;
    }
    prepared.push_back({frame, declaration ? declaration->body.orderedStatements()
                                           : std::vector<ProtoBodyStatement>{},
                        unreadable ? std::move(unreadable) : failures.first()});
    if (!declaration) break;
    const auto &body = prepared.back().body;
    const auto first = firstBodyNode(body);
    if (first == body.end()) break;
    if (first->kind == ProtoBodyStatement::Kind::Instance &&
        first->instanceIndex < declaration->body.nestedInstances.size()) {
      instance = declaration->body.nestedInstances[first->instanceIndex];
    } else if (const auto wrapper = std::dynamic_pointer_cast<ProtoInstanceTemplate>(first->node)) {
      instance = wrapper->instance;
    } else {
      break;
    }
    proto_detail::bindProgrammaticProto(instance, scene);
    base = declaration->sourceBaseUrl.value_or(base);
  }
  return std::nullopt;
}

// A body's nested instance is copied, values included, per outer expansion.
static void chargeInstanceValues(const ProtoInstance &instance) {
  if (!parse_meter::active()) return;
  for (const auto &value : instance.fieldValues)
    parse_meter::chargeClonedFieldBytes(boxedFieldDataBytes(value.value));
}

// An enclosing PROTO can reuse its first nested instance's concrete primary.
// Their private interface fields still need separate storage on that node.
struct SharedPrimaryScope {
  const ProtoDeclaration &declaration;
  const SharedPrimaryScope *outer;

  bool declares(std::string_view name) const {
    for (auto scope = this; scope; scope = scope->outer)
      for (const auto &field : scope->declaration.interface)
        if (field.name == name) return true;
    return false;
  }
};

template <class Connection> static std::string unknownIsField(const Connection &is) {
  return is.nodeField + " IS " + is.protoField + ": the prototype has no field '" +
         is.protoField + "'";
}

// ISO/IEC 19775-1 Table 4.4: which access types an IS may connect.
template <class Connection>
static std::string isMismatch(const Connection &is, X3DFieldType type, AccessType access,
                              const ProtoField &field) {
  return is.nodeField + " IS " + is.protoField + ": the node field is " +
         x3d::codec::accessTypeName(access) + " " + x3d::codec::fieldTypeName(type) +
         ", the prototype field is " + x3d::codec::accessTypeName(field.access) + " " +
         x3d::codec::fieldTypeName(field.type);
}

// Give the warnings an instance's expansion added the instance's line. A nested
// instance has already claimed its own; another file's warnings keep theirs.
static void locateWarnings(std::vector<ProtoWarning> &warnings, std::size_t first,
                           std::uint32_t line) {
  for (std::size_t i = first; i < warnings.size(); ++i)
    if (warnings[i].kind != ProtoWarning::Kind::SourceWarning &&
        warnings[i].kind != ProtoWarning::Kind::CapabilityMismatch)
      setWarningLine(warnings[i], line);
}

static std::shared_ptr<X3DNode> expandInstanceWithPendingBody(
    ProtoInstance &inst, Scene &scene, const x3d::codec::ProtoDeclarationResolver &resolver,
    const std::string &baseUrl, ExpandGuard &guard, std::vector<ProtoWarning> &warnings,
    proto_detail::ExpandContext *context, std::shared_ptr<X3DNode> *pendingBodyPlacement,
    std::span<const PreparedPrototype> primaryChain = {},
    const SharedPrimaryScope *outerPrimary = nullptr) {
  // An instance of a quarantined built-in-shadowing PROTO, at any nesting
  // (scene, body, or node fieldValue), becomes the built-in (ADR-0033).
  if (inst.builtinFallback) return instantiateBuiltin(inst, warnings, &scene.authoredScalarFields);
  proto_detail::ExpandContext localContext;
  if (!context) context = &localContext;
  if (primaryChain.empty()) parse_meter::chargeProtoInstance();
  if (guard.depth >= guard.maxDepth) {
    warnings.push_back(
        {ProtoWarning::Kind::RecursionLimit, inst.name,
         "instances nest more than " + std::to_string(guard.maxDepth) + " levels deep; not expanded"});
    return nullptr;
  }
  std::vector<PreparedPrototype> prepared;
  if (primaryChain.empty()) {
    auto resume = std::exchange(context->resumeExtern, std::nullopt);
    const bool retrying = resume.has_value();
    if (auto pending = preparePrimaryChain(inst, scene, resolver, baseUrl, warnings,
                                           guard, resume, prepared)) {
      if (inst.externDeclaration) inst.declaration.reset();
      if (pendingBodyPlacement) {
        parse_meter::chargeNode();
        *pendingBodyPlacement = std::make_shared<ProtoInstanceTemplate>(inst);
        inst.placementTemplate = *pendingBodyPlacement;
      }
      if (!retrying) addPendingPrototypeFields(inst, scene);
      auto &urls = scene.pendingExternProtos;
      if (std::ranges::find(urls, pending->pendingUrl) == urls.end())
        urls.push_back(pending->pendingUrl);
      if (!inst.placementTemplate.expired()) {
        pending->instance = inst;
        scene.pendingExternInstances.push_back(std::move(*pending));
      }
      return nullptr;
    }
    if (prepared.empty()) return nullptr;
    primaryChain = prepared;
  }
  const auto &decl = primaryChain.front().frame.declaration;
  if (inst.externDeclaration) {
    inst.declaration = decl;
    if (!decl) {
      extract::ResourceDiagnostic typed;
      typed.sourceUrl = inst.externDeclaration->sourceBaseUrl.value_or(baseUrl);
      typed.nodeType = "ExternProtoDeclare";
      typed.nodeDEF = inst.externDeclaration->name;
      typed.field = "url";
      std::string detail;
      inline_detail::describeLoadFailure(inst.externDeclaration->url, primaryChain.front().unreadable,
                                         detail, typed);
      warnings.push_back({ProtoWarning::Kind::UnresolvedExtern, inst.name, std::move(detail),
                          std::move(typed)});
      return nullptr;
    }
    // Retain the selected external source on the expanded ProtoInstance. The
    // instance is copied into Scene::expandedSources after this call.
    checkExternInterface(inst, *decl, baseUrl, warnings);
    if (decl->sourceProfile && decl->sourceVersion == core::X3DVersion{4, 0})
      proto_detail::collectDefinitionDepthIssues(*decl, *decl->sourceProfile,
                                                scene.externalProtoDefinitionDepthIssues);
    // Each instance resolves (and may re-fetch) its declaration; the fetched
    // document's warnings are reported once per collection, not per instance.
    for (const auto &w : decl->sourceWarnings)
      if (std::none_of(warnings.begin(), warnings.end(), [&](const ProtoWarning &seen) {
            return seen.kind == w.kind && seen.instanceName == w.instanceName &&
                   seen.detail == w.detail;
          }))
        warnings.push_back(w);
  }
  if (!decl) {
    if (!inst.declarationUnavailableAtRead)
      warnings.push_back(
          {ProtoWarning::Kind::MissingDeclaration, inst.name, "no prototype of this name is declared"});
    return nullptr;
  }
  const std::string bodyBaseUrl = decl->sourceBaseUrl.value_or(baseUrl);
  // Without a recorded base, an empty fallback says nothing about the source.
  const auto recordedBase = [&](const std::optional<std::string> &own, const std::string &fallback) {
    return own || !fallback.empty() ? context->sharedUrl(own.value_or(fallback)) : SharedUrl{};
  };
  const auto &bodyStatements = primaryChain.front().body;
  const auto firstNode = firstBodyNode(bodyStatements);
  if (firstNode == bodyStatements.end()) {
    warnings.push_back(
        {ProtoWarning::Kind::MissingDeclaration, inst.name,
         "the prototype body has no node, so the instance is empty"});
    return nullptr;
  }

  for (auto &value : inst.fieldValues)
    for (auto &node : value.nodeValue)
      node = proto_detail::materializeCallerNode(
          node, scene, resolver, baseUrl, guard, warnings, *context);
  ActiveDeclaration active(guard, primaryChain.front().frame);
  const SharedPrimaryScope sharedPrimary{*decl, outerPrimary};

  // Validate an IS access-type mapping per ISO/IEC 19775-1 Table 4.4.
  // inputOutput body fields may map to any interface type; all other body
  // fields must map to an interface of the same access type.
  auto isValidIsMapping = [](AccessType body, AccessType iface) -> bool {
    switch (body) {
      case AccessType::InputOutput:
        return true;
      case AccessType::InitializeOnly:
        return iface == AccessType::InitializeOnly;
      case AccessType::InputOnly:
        return iface == AccessType::InputOnly;
      case AccessType::OutputOnly:
        return iface == AccessType::OutputOnly;
    }
    return false;
  };

  // Materialize template instances before deepClone sees them. All authored
  // graphs in this outer instance share one map, including DEF/USE references
  // between interface defaults, body nodes, and literal fieldValue graphs.
  using InterfaceTargets =
      std::unordered_map<std::string, std::vector<ProtoRedirect>>;
  struct InterfaceSnapshot {
    std::shared_ptr<ProtoDeclaration> declaration;
    std::shared_ptr<ExternProtoDeclaration> externDeclaration;
    InterfaceTargets targets;
  };
  auto captureInterface = [&](const ProtoInstance &source,
                              const std::shared_ptr<X3DNode> &primary) {
    InterfaceSnapshot snapshot{source.declaration, source.externDeclaration, {}};
    if (!primary) return snapshot;
    auto found = scene.protoRedirects.find(primary.get());
    if (found != scene.protoRedirects.end()) snapshot.targets = found->second;

    // An unconnected interface field is backed by author-field storage on
    // the child's primary. Include that endpoint in the snapshot so body
    // ROUTEs and enclosing IS connections can both reach it.
    const auto *fields = source.externDeclaration ? &source.externDeclaration->interface
                         : source.declaration ? &source.declaration->interface : nullptr;
    if (!fields) return snapshot;
    const auto authorFields = scene.authorFields->authorFields(*primary);
    for (const auto &field : *fields) {
      if (field.access == AccessType::InitializeOnly || snapshot.targets.contains(field.name))
        continue;
      const auto matches = [&](const FieldInfo &info) {
        return info.x3dName == field.name && info.access == field.access &&
               sameWireType(info.type, field.type);
      };
      if (std::ranges::any_of(authorFields, matches))
        snapshot.targets[field.name].push_back({primary, field.name});
    }
    return snapshot;
  };
  const auto capturePendingInterface = [](const ProtoInstance &source,
                                          const std::shared_ptr<X3DNode> &placeholder) {
    InterfaceSnapshot snapshot{source.declaration, source.externDeclaration, {}};
    const auto &interface = source.externDeclaration
        ? source.externDeclaration->interface : source.declaration->interface;
    for (const auto &field : interface)
      if (field.access != AccessType::InitializeOnly)
        snapshot.targets[field.name].push_back({placeholder, field.name});
    return snapshot;
  };
  std::unordered_map<const X3DNode *, InterfaceSnapshot> wrapperInterfaces;
  std::unordered_map<const X3DNode *, std::shared_ptr<X3DNode>> cloneMap;
  std::unordered_set<const X3DNode *> visited;
  std::unordered_set<const X3DNode *> activeTemplates;
  std::function<std::shared_ptr<X3DNode>(const std::shared_ptr<X3DNode> &)> cloneGraph;
  std::function<void(ProtoInstance &)> forwardNestedIs;
  std::function<void(const std::shared_ptr<X3DNode> &)> materialize;
  const auto materializeValue = [&](const std::any &value) {
    if (const auto *child = std::any_cast<SFNode>(&value)) materialize(*child);
    else if (const auto *children = std::any_cast<MFNode>(&value))
      for (const auto &child : *children) materialize(child);
  };
  materialize = [&](const std::shared_ptr<X3DNode> &source) {
        if (!source || cloneMap.contains(source.get())) return;
        if (auto wrapper = std::dynamic_pointer_cast<ProtoInstanceTemplate>(source)) {
          if (!activeTemplates.insert(source.get()).second) {
            warnings.push_back({ProtoWarning::Kind::RecursionLimit,
                                wrapper->instance.name, "cyclic node default"});
            cloneMap[source.get()] = nullptr;
            return;
          }
          chargeInstanceValues(wrapper->instance);
          ProtoInstance nested = wrapper->instance;
          nested.DEF = wrapper->getDEF();
          proto_detail::bindProgrammaticProto(nested, scene);
          for (auto &value : nested.fieldValues)
            for (auto &node : value.nodeValue)
              node = cloneGraph(node);
          forwardNestedIs(nested);
          std::shared_ptr<X3DNode> primary;
          std::shared_ptr<X3DNode> pending;
          {
            proto_detail::DepthScope ds(guard);
            const bool suppliesOuterPrimary = firstNode->node == source;
            primary = expandInstanceWithPendingBody(nested, scene, resolver, bodyBaseUrl,
                guard, warnings, context, suppliesOuterPrimary ? nullptr : &pending,
                suppliesOuterPrimary ? primaryChain.subspan(1) : std::span<const PreparedPrototype>{},
                suppliesOuterPrimary ? &sharedPrimary : nullptr);
          }
          cloneMap[source.get()] = primary ? primary : pending;
          if (primary)
            wrapperInterfaces.emplace(source.get(),
                                      captureInterface(nested, primary));
          else if (pending)
            wrapperInterfaces.emplace(source.get(), capturePendingInterface(nested, pending));
          if (primary && !nested.builtinFallback)
            scene.expandedSources[primary.get()] = std::move(nested);
          activeTemplates.erase(source.get());
          return;
        }
        if (!visited.insert(source.get()).second) return;
        for (const FieldInfo &field : source->fields()) {
          if (!field.get || !field.set) continue;
          if (field.isNode()) materializeValue(field.get(*source));
        }
        const DynamicFieldStore &authored =
            decl->authorFields && decl->authorFields->hasAuthorFields(*source)
                ? *decl->authorFields : *scene.authorFields;
        for (const FieldInfo &field : authored.authorFields(*source))
          if (field.isNode() && field.get && field.access != AccessType::OutputOnly)
            materializeValue(authored.getValue(*source, field.x3dName));
      };
  cloneGraph = [&](const std::shared_ptr<X3DNode> &source) {
    materialize(source);
    return deepClone(source, cloneMap,
        {decl->authorFields.get(), scene.authorFields.get(), decl->createNode});
  };
  auto cloneNodes = [&cloneGraph](
      const std::vector<std::shared_ptr<X3DNode>> &sources) {
    std::vector<std::shared_ptr<X3DNode>> copies;
    copies.reserve(sources.size());
    for (const auto &source : sources)
      copies.push_back(cloneGraph(source));
    return copies;
  };
  // An interface default can USE a body node when the ProtoBody precedes the
  // ProtoInterface. A forwarded value that contains its receiving node would
  // make that node contain itself, so it is dropped, as readers drop a USE of
  // an enclosing node.
  auto withoutReceiver = [&](std::vector<std::shared_ptr<X3DNode>> nodes,
                             const X3DNode &receiver, const std::string &field) {
    std::erase_if(nodes, [&](const std::shared_ptr<X3DNode> &node) {
      if (!node || !proto_detail::containsNode(node, &receiver, *scene.authorFields))
        return false;
      warnings.push_back({ProtoWarning::Kind::InterfaceMismatch, inst.name,
                          field + ": value contains its receiving " +
                              receiver.nodeTypeName() +
                              " and was dropped (a node cannot contain itself)"});
      return true;
    });
    return nodes;
  };
  forwardNestedIs = [&](ProtoInstance &nested) {
    for (const auto &is : nested.isConnections) {
      if (is.nodeField.empty() || is.protoField.empty()) continue;
      const ProtoField *outerPf = proto_detail::interfaceField(*decl, is.protoField);
      if (!outerPf) {
        warnings.push_back(
            {ProtoWarning::Kind::UnknownField, inst.name, unknownIsField(is)});
        continue;
      }
      const std::vector<ProtoField> *innerFields = nullptr;
      if (nested.externDeclaration)
        innerFields = &nested.externDeclaration->interface;
      else if (nested.declaration)
        innerFields = &nested.declaration->interface;
      const ProtoField *nestedPf = innerFields
          ? proto_detail::findNestedIsField(*innerFields, is.nodeField, outerPf->access)
          : nullptr;
      // Every prototype instance has a metadata field, declared or not.
      const bool inherited = !nestedPf && is.nodeField == "metadata" &&
                             outerPf->type == X3DFieldType::SFNode;
      if (innerFields && !nestedPf && !inherited) {
        warnings.push_back({ProtoWarning::Kind::UnknownField, inst.name,
                            is.nodeField + " IS " + is.protoField + ": " + nested.name +
                                " has no field '" + is.nodeField + "'"});
        continue;
      }
      if (nestedPf &&
          (!isValidIsMapping(nestedPf->access, outerPf->access) ||
           !sameWireType(nestedPf->type, outerPf->type))) {
        warnings.push_back({ProtoWarning::Kind::InterfaceMismatch, inst.name,
                            isMismatch(is, nestedPf->type, nestedPf->access, *outerPf)});
        continue;
      }
      const ProtoFieldValue *outerOverride =
          proto_detail::instanceValue(inst, outerPf->name);
      ProtoFieldValue forwarded;
      forwarded.name = nestedPf ? nestedPf->name : is.nodeField;
      if (!proto_detail::resolveForwardedValue(
              outerOverride, *outerPf, forwarded))
        continue;
      if (!outerOverride) {
        forwarded.sourceUnits = decl->sourceUnits;
        if (decl->sourceBaseUrl || !baseUrl.empty()) forwarded.sourceBaseUrl = bodyBaseUrl;
      }
      if (!outerOverride && (outerPf->type == X3DFieldType::SFNode ||
                             outerPf->type == X3DFieldType::MFNode))
        forwarded.nodeValue = cloneNodes(forwarded.nodeValue);
      // The nested expansion is placed under its parent's clone.
      if (const auto parent = nested.parent.lock()) {
        const auto clone = cloneMap.find(parent.get());
        if (clone != cloneMap.end() && clone->second)
          forwarded.nodeValue = withoutReceiver(std::move(forwarded.nodeValue),
                                                *clone->second,
                                                is.nodeField + " IS " + is.protoField);
      }
      proto_detail::setInstanceFieldValue(nested, std::move(forwarded));
    }
  };
  // A present override suppresses an unused direct default, including an
  // explicit NULL/[] value. Body USE aliases are traversed independently.
  for (const auto &bn : decl->body.nodes) materialize(bn);
  for (const auto &field : decl->interface)
    if (!proto_detail::instanceValue(inst, field.name))
      for (const auto &node : field.nodeDefault) materialize(node);
  for (const auto &bn : decl->body.nodes) cloneGraph(bn);
  for (const auto &field : decl->interface)
    if (!proto_detail::instanceValue(inst, field.name))
      cloneNodes(field.nodeDefault);
  auto nestedInstances = decl->body.nestedInstances;
  std::vector<bool> clonedNestedValues(nestedInstances.size(), false);
  bool foundNewParent;
  do {
    foundNewParent = false;
    for (std::size_t index = 0; index < nestedInstances.size(); ++index) {
      if (clonedNestedValues[index]) continue;
      auto &nested = nestedInstances[index];
      if (auto parent = nested.parent.lock();
          parent && (!cloneMap.contains(parent.get()) || !cloneMap.at(parent.get())))
        continue;
      for (auto &value : nested.fieldValues)
        value.nodeValue = cloneNodes(value.nodeValue);
      clonedNestedValues[index] = true;
      foundNewParent = true;
    }
  } while (foundNewParent);
  decl->authoredScalarFields.copyClonesTo(cloneMap, scene.authoredScalarFields);
  for (const auto &[source, clone] : cloneMap) {
    if (!clone) continue;
    scene.nodeBaseUrls.try_emplace(clone, recordedBase(decl->sourceBaseUrl, baseUrl));
    for (const FieldInfo &field : clone->fields())
      if (scene.authoredScalarFields.contains(clone, field.x3dName))
        scene.unitFieldSources[clone].try_emplace(field.x3dName, decl->sourceUnits);
  }

  // Generated enums still carry SFString or MFString over an IS connection.
  // Use the reflected token setter for those values, as the readers do.
  auto setScalar = [&scene](const FieldInfo *fi, X3DNode &cloned,
                            const std::any &val) -> bool {
    parse_meter::chargeClonedFieldBytes(boxedFieldDataBytes(val));
    const auto *token = std::any_cast<std::string>(&val);
    const bool tokenList = fi->type == X3DFieldType::MFEnum && val.type() == typeid(MFString);
    if (fi->isEnum() && fi->setEnumString && (token || tokenList)) {
      const std::string tokens = token ? *token
          : x3d::codec::enumInputTokens(x3d::codec::formatValue(X3DFieldType::MFString, val),
                                     cloned.nodeTypeName(), fi->x3dName);
      fi->setEnumString(cloned, tokens);
      return fi->getEnumString &&
             fi->getEnumString(cloned) == x3d::core::canonicalEnumTokens(tokens);
    }
    if (fi->set) fi->set(cloned, val);
    else {
      if (!anyMatchesFieldType(val, fi->type)) return false;
      scene.authorFields->setValue(cloned, fi->x3dName, val);
    }
    return true;
  };

  // Unknown-type children parked beside a body node follow its clone.
  for (const auto &[owner, kids] : decl->opaqueChildren) {
    auto cit = cloneMap.find(owner);
    if (cit == cloneMap.end() || !cit->second) continue;
    auto &parked = scene.opaqueChildren[cit->second.get()];
    for (const auto &kid : kids)
      if (auto copy = cloneGraph(kid)) parked.push_back(std::move(copy));
  }

  // Value-forward initializeOnly / inputOutput interface fields onto the
  // cloned body fields named by each IS connection.
  for (const IsConnection &is : decl->body.isConnections) {
    auto cit = cloneMap.find(is.node.get());
    if (cit == cloneMap.end() || !cit->second) continue;
    X3DNode &cloned = *cit->second;
    const std::size_t firstWarning = warnings.size();
    // A mistake in the declaration is located there, not at the instance.
    const auto report = [&](ProtoWarning::Kind kind, std::string detail) {
      warnings.push_back({kind, inst.name, std::move(detail)});
      locateWarnings(warnings, firstWarning, is.node->sourceLine());
    };
    const ProtoField *pf = proto_detail::interfaceField(*decl, is.protoField);
    if (!pf) {
      report(ProtoWarning::Kind::UnknownField, unknownIsField(is));
      continue;
    }
    if (pf->access != AccessType::InitializeOnly &&
        pf->access != AccessType::InputOutput)
      continue; // event fields become redirects
    const auto fi =
        proto_detail::findIsBodyField(cloned, is.nodeField, pf->access, *scene.authorFields);
    // An unknown node type without an author field of that name takes the
    // forwarded value as opaque content: wire
    // text in place of the field, or children for a node value.
    if (auto *opaqueNode = fi ? nullptr : dynamic_cast<UnknownNode *>(&cloned)) {
      const ProtoFieldValue *override_ = proto_detail::instanceValue(inst, pf->name);
      ProtoFieldValue eff;
      if (!proto_detail::resolveForwardedValue(override_, *pf, eff)) continue;
      if (pf->type == X3DFieldType::SFNode || pf->type == X3DFieldType::MFNode) {
        for (const auto &child :
             withoutReceiver(override_ ? eff.nodeValue : cloneNodes(eff.nodeValue), cloned,
                             is.nodeField + " IS " + is.protoField))
          if (child) opaqueNode->children.push_back({is.nodeField, child});
        continue;
      }
      if (!eff.value.has_value()) continue;
      std::string wire;
      try {
        wire = x3d::codec::formatValue(pf->type, eff.value);
      } catch (const std::bad_any_cast &) {
        continue;
      }
      auto &attrs = opaqueNode->attributes;
      const auto found = std::find_if(attrs.begin(), attrs.end(),
                                      [&](const auto &a) { return a.first == is.nodeField; });
      if (found != attrs.end()) found->second = std::move(wire);
      else attrs.emplace_back(is.nodeField, std::move(wire));
      continue;
    }
    if (!fi) continue;
    if (!isValidIsMapping(fi->access, pf->access) ||
        !sameWireType(fi->type, pf->type)) {
      report(ProtoWarning::Kind::InterfaceMismatch, isMismatch(is, fi->type, fi->access, *pf));
      continue;
    }

    const ProtoFieldValue *override_ =
        proto_detail::instanceValue(inst, pf->name);
    ProtoFieldValue eff;
    if (!proto_detail::resolveForwardedValue(
            override_, *pf, eff))
      continue;
    if (pf->type == X3DFieldType::SFNode || pf->type == X3DFieldType::MFNode)
      eff.nodeValue = withoutReceiver(override_ ? eff.nodeValue : cloneNodes(eff.nodeValue),
                                      cloned, is.nodeField + " IS " + is.protoField);
    // The override value's stored type may not match the body field's setter —
    // e.g. an EXTERN instance whose <fieldValue> the reader could only type as
    // the SFString fallback (no local decl to resolve the real type) being
    // forwarded to a typed setter. A type-erased set then throws bad_any_cast;
    // keep the read lenient by recording an InterfaceMismatch and moving on.
    try {
      if (eff.value.has_value()) {
        if (setScalar(&*fi, cloned, eff.value)) {
          scene.authoredScalarFields.record(cit->second, is.nodeField);
          if (decl->sourceProfile && decl->sourceVersion == core::X3DVersion{4, 0})
            scene.protoInitialValueProfiles.try_emplace(cit->second, *decl->sourceProfile);
          if (is.nodeField == "url")
            scene.nodeBaseUrls[cit->second] =
                recordedBase(eff.sourceBaseUrl ? eff.sourceBaseUrl
                                               : override_ ? std::nullopt : decl->sourceBaseUrl, baseUrl);
          scene.unitFieldSources[cit->second][is.nodeField] =
              eff.sourceUnits.value_or(override_ ? scene.sourceUnits : decl->sourceUnits);
        }
      } else if (fi->type == X3DFieldType::SFNode ||
                 fi->type == X3DFieldType::MFNode) {
        const auto value = fi->type == X3DFieldType::SFNode
            ? std::any(eff.nodeValue.empty() ? std::shared_ptr<X3DNode>{} : eff.nodeValue.front())
            : std::any(eff.nodeValue);
        if (setScalar(&*fi, cloned, value) && decl->sourceProfile &&
            decl->sourceVersion == core::X3DVersion{4, 0})
          scene.protoInitialValueProfiles.try_emplace(cit->second, *decl->sourceProfile);
      }
    } catch (const ParseResourceLimitError &) {
      throw;
    } catch (const std::bad_alloc &) {
      throw; // out of memory is fatal, not a lenient candidate failure
    } catch (const std::exception &) {
      report(ProtoWarning::Kind::InterfaceMismatch,
             is.nodeField + " IS " + is.protoField + ": the value could not be set");
    }
  }

  // Expand ProtoInstances captured inside this body, once per outer
  // instantiation. Each was recorded against an original body node (a cloneMap
  // key) or with an empty parent (a direct body-root child). Recurse through the
  // shared guard — increment/decrement depth so deep/cyclic nesting terminates
  // with a RecursionLimit warning rather than overflowing.
  std::vector<std::shared_ptr<X3DNode>> nestedPrimaries(nestedInstances.size());
  std::vector<std::optional<InterfaceSnapshot>> nestedInterfaces(
      nestedInstances.size());
  for (std::size_t index = 0; index < nestedInstances.size(); ++index) {
    if (!clonedNestedValues[index]) continue;
    chargeInstanceValues(nestedInstances[index]);
    x3d::runtime::ProtoInstance nested = nestedInstances[index];
    proto_detail::bindProgrammaticProto(nested, scene);
    // Forward outer overrides/defaults across the proto boundary: each
    // `nodeField IS protoField` on the nested instance wires the nested
    // interface field to the enclosing proto interface field.
    forwardNestedIs(nested);
    std::shared_ptr<X3DNode> nestedPrimary;
    std::shared_ptr<X3DNode> pending;
    const bool suppliesOuterPrimary = firstNode->kind == ProtoBodyStatement::Kind::Instance &&
                                      firstNode->instanceIndex == index;
    {
      proto_detail::DepthScope ds(guard);
      const std::size_t firstWarning = warnings.size();
      nestedPrimary = expandInstanceWithPendingBody(nested, scene, resolver, bodyBaseUrl,
          guard, warnings, context, suppliesOuterPrimary ? nullptr : &pending,
          suppliesOuterPrimary ? primaryChain.subspan(1) : std::span<const PreparedPrototype>{},
          suppliesOuterPrimary ? &sharedPrimary : nullptr);
      locateWarnings(warnings, firstWarning, nested.sourceLine);
    }
    if (pending) nestedPrimary = pending;
    if (!nestedPrimary) continue;
    nestedPrimaries[index] = nestedPrimary;
    if (nested.builtinFallback) { // a plain built-in, written back as such
      if (auto origParent = nested.parent.lock()) {
        auto pit = cloneMap.find(origParent.get());
        if (pit != cloneMap.end() && pit->second)
          proto_detail::attachToParent(pit->second, nested.parentField, nestedPrimary);
      }
      continue;
    }
    nestedInterfaces[index] = pending ? capturePendingInterface(nested, pending)
                                      : captureInterface(nested, nestedPrimary);
    if (auto origParent = nested.parent.lock()) {
      // Case A: nested under a real body node — splice into that node's clone.
      auto pit = cloneMap.find(origParent.get());
      if (pit != cloneMap.end() && pit->second)
        proto_detail::attachToParent(pit->second, nested.parentField,
                                     nestedPrimary);
      else
        warnings.push_back({ProtoWarning::Kind::UnknownField, nested.name,
                            "nested parent not found in body clone"});
    }
    if (!pending) scene.expandedSources[nestedPrimary.get()] = nested;
  }

  // Body DEFs remain private to this instantiation. A nested PROTO DEF names
  // its interface, whose IS targets were captured before an enclosing PROTO
  // can reuse the same concrete primary pointer for its own interface.
  struct LocalDef {
    std::shared_ptr<X3DNode> node;
    const InterfaceSnapshot *interface = nullptr;
  };
  std::unordered_map<std::string, LocalDef> localDefs;
  for (const auto &[source, clone] : cloneMap) {
    if (!clone || source->getDEF().empty()) continue;
    auto wrapper = wrapperInterfaces.find(source);
    localDefs[source->getDEF()] =
        {clone, wrapper == wrapperInterfaces.end() ? nullptr : &wrapper->second};
  }
  for (std::size_t index = 0; index < nestedInstances.size(); ++index) {
    if (!nestedPrimaries[index] || nestedInstances[index].DEF.empty()) continue;
    localDefs[nestedInstances[index].DEF] =
        {nestedPrimaries[index],
         nestedInterfaces[index] ? &*nestedInterfaces[index] : nullptr};
  }
  struct RouteEndpoint {
    std::vector<ProtoRedirect> targets;
    std::optional<X3DFieldType> nominalType;
  };
  auto resolveBodyEndpoint = [&](const std::string &def,
                                 const std::string &field,
                                 bool asSource,
                                 const std::string &routeName) -> RouteEndpoint {
    auto found = localDefs.find(def);
    if (found == localDefs.end()) {
      // A nested instance that did not expand has been reported already.
      if (std::ranges::none_of(nestedInstances, [&](const auto &nested) { return nested.DEF == def; }))
        warnings.push_back({ProtoWarning::Kind::UnknownField, inst.name,
                            routeName + ": no node in the prototype body is DEF'd as '" + def + "'"});
      return {};
    }
    const auto &[node, iface] = found->second;
    if (!iface) {
      const FieldInfo *reflected = findField(*node, field);
      if (!reflected) {
        std::string base;
        if (!asSource && field.rfind("set_", 0) == 0)
          base = field.substr(4);
        else if (asSource && field.size() > 8 &&
                 field.compare(field.size() - 8, 8, "_changed") == 0)
          base = field.substr(0, field.size() - 8);
        if (!base.empty()) {
          auto alias = findField(*node, base);
          if (alias && alias->access == AccessType::InputOutput)
            reflected = alias;
        }
      }
      if (!reflected)
        return {{{node, field}}, std::nullopt}; // dynamic field: bridge checks it
      if ((asSource && reflected->access != AccessType::OutputOnly &&
           reflected->access != AccessType::InputOutput) ||
          (!asSource && reflected->access != AccessType::InputOnly &&
           reflected->access != AccessType::InputOutput)) {
        warnings.push_back({ProtoWarning::Kind::InterfaceMismatch, inst.name,
                            routeName + ": " + def + "." + field +
                                " is not routable as " +
                                (asSource ? "source" : "sink")});
        return {};
      }
      return {{{node, reflected->x3dName}}, reflected->type};
    }
    const std::vector<ProtoField> *fields = nullptr;
    if (iface->externDeclaration)
      fields = &iface->externDeclaration->interface;
    else if (iface->declaration)
      fields = &iface->declaration->interface;
    if (!fields) return {};
    const ProtoField *pf = findProtoRouteField(*fields, field, asSource);
    if (!pf) {
      const bool implicitMetadata =
          field == "metadata" ||
          (asSource && field == "metadata_changed") ||
          (!asSource && field == "set_metadata");
      if (implicitMetadata) {
        const FieldInfo *metadata = findField(*node, "metadata");
        if (metadata && metadata->type == X3DFieldType::SFNode &&
            metadata->access == AccessType::InputOutput)
          return {{{node, "metadata"}}, X3DFieldType::SFNode};
      }
      warnings.push_back({ProtoWarning::Kind::UnknownField, inst.name,
                          routeName + ": unknown interface endpoint " +
                              def + "." + field});
      return {};
    }
    if ((asSource && pf->access != AccessType::OutputOnly &&
         pf->access != AccessType::InputOutput) ||
        (!asSource && pf->access != AccessType::InputOnly &&
         pf->access != AccessType::InputOutput)) {
      warnings.push_back({ProtoWarning::Kind::InterfaceMismatch, inst.name,
                          routeName + ": " + def + "." + field +
                              " is not routable as " +
                              (asSource ? "source" : "sink")});
      return {};
    }
    auto targets = iface->targets.find(pf->name);
    if (targets == iface->targets.end()) return {};
    return {targets->second, pf->type};
  };
  std::unordered_map<std::string, const Import *> bodyImports;
  for (const auto &imp : decl->body.imports)
    if (!imp.aliasConflict && !localDefs.contains(imp.alias()))
      bodyImports.try_emplace(imp.alias(), &imp);
  std::vector<DeferredProtoRoute> deferredRoutes;
  auto deferredEndpoint = [&](const std::string &name, const std::string &field,
                              bool source, const std::string &routeName) {
    DeferredProtoEndpoint endpoint;
    if (auto imp = bodyImports.find(name); imp != bodyImports.end()) {
      if (auto inl = localDefs.find(imp->second->inlineDEF); inl != localDefs.end())
        endpoint.inlineNode = inl->second.node;
      endpoint.exportedName = imp->second->importedDEF;
      endpoint.field = field;
    } else {
      const auto resolved = resolveBodyEndpoint(name, field, source, routeName);
      endpoint.nominalType = resolved.nominalType;
      for (const auto &target : resolved.targets)
        endpoint.targets.emplace_back(target.targetNode, target.targetField);
    }
    return endpoint;
  };
  for (const Route &route : decl->body.routes) {
    const std::string routeName =
        route.fromNode + "." + route.fromField + " TO " +
        route.toNode + "." + route.toField;
    if (bodyImports.count(route.fromNode) || bodyImports.count(route.toNode)) {
      deferredRoutes.push_back({{},
          deferredEndpoint(route.fromNode, route.fromField, true, routeName),
          deferredEndpoint(route.toNode, route.toField, false, routeName)});
      continue;
    }
    const std::size_t firstWarning = warnings.size();
    auto sources = resolveBodyEndpoint(route.fromNode, route.fromField,
                                       true, routeName);
    auto sinks = resolveBodyEndpoint(route.toNode, route.toField,
                                     false, routeName);
    locateWarnings(warnings, firstWarning, route.sourceLine);
    if (sources.targets.empty() || sinks.targets.empty()) continue;
    if (sources.nominalType && sinks.nominalType &&
        !sameWireType(*sources.nominalType, *sinks.nominalType)) {
      warnings.push_back({ProtoWarning::Kind::InterfaceMismatch, inst.name,
                          routeName + ": type mismatch, " +
                              x3d::codec::fieldTypeName(*sources.nominalType) + " to " +
                              x3d::codec::fieldTypeName(*sinks.nominalType)});
      locateWarnings(warnings, firstWarning, route.sourceLine);
      continue;
    }
    for (const auto &source : sources.targets)
      for (const auto &sink : sinks.targets)
        scene.resolvedProtoRoutes.push_back(
            {source.targetNode, source.targetField,
             sink.targetNode, sink.targetField});
  }

  // Cloning copies ordinary children first, while nested instances are spliced
  // later. Rebuild only MFNode slots containing instances in the authored
  // sequence, retaining the clone map's shared nodes for DEF/USE aliases.
  std::unordered_set<const X3DNode *> reorderedParents;
  for (const auto &nested : nestedInstances) {
    auto originalOwner = nested.parent.lock();
    if (!originalOwner || !reorderedParents.insert(originalOwner.get()).second)
      continue;
    auto cloneIt = cloneMap.find(originalOwner.get());
    if (cloneIt == cloneMap.end() || !cloneIt->second) continue;
    const auto &cloned = cloneIt->second;
    const auto statements = orderedNodeStatements(decl->body, originalOwner);
    std::unordered_map<std::string, std::vector<std::shared_ptr<X3DNode>>> ordered;
    std::unordered_set<std::string> slotsWithInstances;
    for (const auto &statement : statements) {
      if (statement.kind == ProtoBodyStatement::Kind::Node) {
        auto it = cloneMap.find(statement.node.get());
        if (it != cloneMap.end()) ordered[statement.field].push_back(it->second);
      } else if (statement.kind == ProtoBodyStatement::Kind::Instance &&
                 statement.instanceIndex < nestedPrimaries.size()) {
        slotsWithInstances.insert(statement.field);
        if (auto &node = nestedPrimaries[statement.instanceIndex])
          ordered[statement.field].push_back(node);
      }
    }
    for (const auto &slot : slotsWithInstances) {
      const FieldInfo *fi = findField(*cloned, slot);
      if (fi && fi->type == X3DFieldType::MFNode && fi->set)
        fi->set(*cloned, std::any(std::move(ordered[slot])));
    }
  }

  // The first authored node or instance fixes this PROTO's primary type.
  // A failed first instance cannot be replaced by a later peer.
  std::shared_ptr<X3DNode> primary;
  for (const auto &statement : bodyStatements) {
    std::shared_ptr<X3DNode> node;
    if (statement.kind == ProtoBodyStatement::Kind::Node) {
      auto it = cloneMap.find(statement.node.get());
      if (it != cloneMap.end()) node = it->second;
    } else if (statement.kind == ProtoBodyStatement::Kind::Instance &&
               statement.instanceIndex < nestedPrimaries.size()) {
      node = nestedPrimaries[statement.instanceIndex];
    } else {
      continue;
    }
    if (!primary) {
      if (!node) return nullptr;
      primary = node;
    } else if (node) {
      scene.protoPeerNodes.push_back(node);
      scene.protoPeerPlacements.push_back({primary, node});
    }
  }
  if (!primary) return nullptr;
  for (auto &route : deferredRoutes) {
    route.owner = primary;
    scene.deferredProtoRoutes.push_back(std::move(route));
  }
  primary->setDEF(inst.DEF);
  // The metadata that every prototype instance has is the primary's. An outer
  // instance is applied last, so its value wins over a nested one's.
  if (const auto *metadata = proto_detail::instanceValue(inst, "metadata");
      metadata && !metadata->nodeValue.empty() && !proto_detail::interfaceField(*decl, "metadata")) {
    const auto value = withoutReceiver({metadata->nodeValue.front()}, *primary, "metadata");
    const auto *field = findField(*primary, "metadata");
    if (field && field->set && !value.empty()) field->set(*primary, std::any(value.front()));
  }
  // Interface redirects: an interface field maps to the IS-connected body
  // field(s). An initializeOnly one says where its value went (handled above).
  InterfaceTargets outerTargets;
  for (const IsConnection &is : decl->body.isConnections) {
    const ProtoField *pf = proto_detail::interfaceField(*decl, is.protoField);
    if (!pf) continue;
    auto cit = cloneMap.find(is.node.get());
    if (cit == cloneMap.end() || !cit->second) continue;
    const auto fi = proto_detail::findIsBodyField(
        *cit->second, is.nodeField, pf->access, *scene.authorFields);
    if (!fi) continue;
    if (!isValidIsMapping(fi->access, pf->access) ||
        !sameWireType(fi->type, pf->type)) {
      // A mapping that carries a value was already reported by the value pass.
      if (pf->access != AccessType::InputOutput && pf->access != AccessType::InitializeOnly)
        warnings.push_back({ProtoWarning::Kind::InterfaceMismatch, inst.name,
                            isMismatch(is, fi->type, fi->access, *pf)});
      continue;
    }
    outerTargets[is.protoField].push_back({cit->second, fi->x3dName});
  }

  auto forwardNestedEvents = [&](const InterfaceSnapshot &child,
                                 const std::vector<ProtoInstanceIsConnection>
                                     &connections) {
    const std::vector<ProtoField> *innerFields = nullptr;
    if (child.externDeclaration)
      innerFields = &child.externDeclaration->interface;
    else if (child.declaration)
      innerFields = &child.declaration->interface;
    if (!innerFields) return;
    for (const auto &is : connections) {
      const ProtoField *outerPf =
          proto_detail::interfaceField(*decl, is.protoField);
      if (!outerPf) continue;
      const ProtoField *innerPf =
          proto_detail::findNestedIsField(*innerFields, is.nodeField, outerPf->access);
      if (!innerPf) continue;
      if (!isValidIsMapping(innerPf->access, outerPf->access) ||
          !sameWireType(innerPf->type, outerPf->type))
        continue;
      auto targets = child.targets.find(innerPf->name);
      if (targets == child.targets.end()) continue;
      auto &outer = outerTargets[outerPf->name];
      outer.insert(outer.end(), targets->second.begin(), targets->second.end());
    }
  };
  for (std::size_t index = 0; index < nestedInstances.size(); ++index)
    if (nestedInterfaces[index])
      forwardNestedEvents(*nestedInterfaces[index],
                          nestedInstances[index].isConnections);
  for (const auto &[source, snapshot] : wrapperInterfaces) {
    if (auto wrapper = dynamic_cast<const ProtoInstanceTemplate *>(source))
      forwardNestedEvents(snapshot, wrapper->instance.isConnections);
  }
  // Every declared interface field exists on the instance as a real field with
  // its initial value, whether or not the body IS-connects it (§4.4.2.2,
  // §4.4.4.2). A field with an IS mapping is backed by its body clone; the rest
  // keep independent storage and event endpoints on the primary (the
  // dynamic-field store, the same abstraction Script author fields use), so a
  // ROUTE may set an inputOnly/inputOutput field and fan out its value_changed
  // even with no inner node to map onto. Node defaults reuse this instance's
  // clone map; caller overrides retain their already-materialized identity.
  {
    std::unordered_set<std::string> isMapped;
    for (const IsConnection &is : decl->body.isConnections)
      isMapped.insert(is.protoField);
    for (const ProtoInstance &nested : nestedInstances)
      for (const auto &is : nested.isConnections)
        isMapped.insert(is.protoField);
    for (const auto &[name, targets] : outerTargets)
      if (!targets.empty()) isMapped.insert(name);
    std::vector<AuthorFieldDecl> decls;
    for (const ProtoField &field : decl->interface) {
      if (isMapped.count(field.name)) continue;
      AuthorFieldDecl d;
      d.x3dName = field.name;
      if (findEffectiveField(*primary, *scene.authorFields, field.name) ||
          (outerPrimary && outerPrimary->declares(field.name))) {
        d.x3dName = "@proto:" + std::to_string(guard.depth) + ":" + field.name;
        outerTargets[field.name].push_back({primary, d.x3dName});
      }
      d.type = field.type;
      d.access = field.access;
      ProtoFieldValue eff;
      const auto *override_ = proto_detail::instanceValue(inst, field.name);
      if (proto_detail::resolveForwardedValue(override_, field, eff)) {
        if (field.type == X3DFieldType::SFNode ||
            field.type == X3DFieldType::MFNode) {
          eff.nodeValue = withoutReceiver(override_ ? eff.nodeValue : cloneNodes(eff.nodeValue),
                                          *primary, field.name);
          if (field.type == X3DFieldType::SFNode)
            d.initialValue = eff.nodeValue.empty()
                ? std::shared_ptr<X3DNode>{} : eff.nodeValue.front();
          else
            d.initialValue = std::move(eff.nodeValue);
        } else {
          parse_meter::chargeClonedFieldBytes(boxedFieldDataBytes(eff.value));
          d.initialValue = eff.value;
        }
      }
      decls.push_back(std::move(d));
    }
    if (!decls.empty())
      scene.authorFields->addAuthorFields(
          std::static_pointer_cast<const X3DNode>(primary), decls);
  }

  // The outer instance may use the nested instance's concrete primary. Its
  // visible interface replaces the nested interface at that same node pointer.
  scene.protoRedirects[primary.get()] = std::move(outerTargets);

  return primary;
}

std::shared_ptr<X3DNode> expandInstance(ProtoInstance &inst, Scene &scene,
                                       const x3d::codec::ProtoDeclarationResolver &resolver,
                                       const std::string &baseUrl, ExpandGuard &guard,
                                       std::vector<ProtoWarning> &warnings,
                                       proto_detail::ExpandContext *context) {
  const std::size_t firstWarning = warnings.size();
  auto primary = expandInstanceWithPendingBody(inst, scene, resolver, baseUrl, guard, warnings,
                                               context, nullptr);
  locateWarnings(warnings, firstWarning, inst.sourceLine);
  return primary;
}

namespace {

// A value typed by a dropped declaration, as the type the built-in field takes.
// GeoVRML 1.0 declared the Geo nodes with their double-precision values as
// strings ("34.5 -118.2 0", one string per point) or as single floats, since
// VRML 2.0 has no double type. Empty when `value` has no reading as `type`.
std::any valueForBuiltin(X3DFieldType type, const std::any &value) {
  switch (type) {
  case X3DFieldType::SFDouble:
    if (const auto *number = std::any_cast<float>(&value))
      return std::any(static_cast<double>(*number));
    break;
  case X3DFieldType::MFDouble:
    if (const auto *numbers = std::any_cast<std::vector<float>>(&value))
      return std::any(std::vector<double>(numbers->begin(), numbers->end()));
    break;
  case X3DFieldType::SFVec2d:
  case X3DFieldType::MFVec2d:
  case X3DFieldType::SFVec3d:
  case X3DFieldType::MFVec3d:
    break;
  default:
    return {};
  }
  std::string text;
  if (const auto *one = std::any_cast<std::string>(&value)) {
    text = *one;
  } else if (const auto *several = std::any_cast<std::vector<std::string>>(&value)) {
    for (const std::string &part : *several) {
      if (!text.empty()) text += ' ';
      text += part;
    }
  } else {
    return {};
  }
  if (x3d::codec::checkValueSyntax(type, text)) return {};
  return x3d::codec::parseValue(type, text);
}

} // namespace

std::shared_ptr<X3DNode> instantiateBuiltin(const ProtoInstance &inst,
                                            std::vector<ProtoWarning> &warnings,
                                            AuthoredScalarFields *authored) {
  auto node = x3d::nodes::X3DNodeFactory::create(inst.name);
  if (!node) return nullptr;
  parse_meter::chargeNode();
  node->setDEF(inst.DEF);
  for (const ProtoFieldValue &fv : inst.fieldValues) {
    const FieldInfo *fi = nullptr;
    for (const auto &f : node->fields())
      if (f.x3dName == fv.name) { fi = &f; break; }
    if (!fi || !fi->set) {
      warnings.push_back({ProtoWarning::Kind::UnknownField, inst.name,
                          "the built-in node has no writable field '" + fv.name + "'; the value is ignored"});
      continue;
    }
    try {
      if (fi->type == X3DFieldType::SFNode)
        fi->set(*node, std::any(fv.nodeValue.empty() ? std::shared_ptr<X3DNode>{}
                                                     : fv.nodeValue.front()));
      else if (fi->type == X3DFieldType::MFNode)
        fi->set(*node, std::any(fv.nodeValue));
      else if (fi->isEnum() && fi->setEnumString && fv.value.type() == typeid(std::string)) {
        const auto &token = std::any_cast<const std::string &>(fv.value);
        fi->setEnumString(*node, token);
        if (authored && fi->getEnumString &&
            fi->getEnumString(*node) == x3d::core::canonicalEnumTokens(token))
          authored->record(node, fv.name);
      } else if (fv.value.has_value()) {
        const std::any converted = valueForBuiltin(fi->type, fv.value);
        fi->set(*node, converted.has_value() ? converted : fv.value);
        if (authored) authored->record(node, fv.name);
      }
    } catch (const ParseResourceLimitError &) {
      throw;
    } catch (const std::bad_alloc &) {
      throw; // out of memory is fatal, not a lenient candidate failure
    } catch (const std::exception &) {
      warnings.push_back({ProtoWarning::Kind::InterfaceMismatch, inst.name,
                          "the value of field '" + fv.name + "' is not the " + x3d::codec::fieldTypeName(fi->type) +
                              " the built-in node takes; the value is ignored"});
    }
  }
  return node;
}

void expandScene(Scene &scene,
                 const x3d::codec::ProtoDeclarationResolver &resolver,
                 const std::string &baseUrl,
                 std::vector<ProtoWarning> &warnings) {
  proto_detail::ExpandContext context;
  for (ProtoInstance &inst : scene.protoInstances) {
    // Backstop: no expansion failure of one instance may abort the whole parse
    // (lenient-read policy). Any escaping exception becomes a ProtoWarning and
    // the remaining instances still expand.
    const std::size_t firstWarning = warnings.size();
    const bool linkedPlacement = inst.hasPlacementTemplate();
    auto placementTemplate = inst.placementTemplate.lock();
    // A removed authored placeholder must not be recreated by expansion.
    if (linkedPlacement && !placementTemplate) continue;
    if (placementTemplate)
      context.activeCallerTemplates.insert(placementTemplate);
    try {
      std::shared_ptr<X3DNode> primary;
      if (inst.builtinFallback) {
        // Written back as the plain built-in node, not re-emitted as an instance.
        ExpandGuard guard;
        for (auto &value : inst.fieldValues)
          for (auto &node : value.nodeValue)
            node = proto_detail::materializeCallerNode(node, scene, resolver, baseUrl, guard,
                                                       warnings, context);
        primary = instantiateBuiltin(inst, warnings, &scene.authoredScalarFields);
      } else {
        ExpandGuard guard;
        primary = expandInstance(inst, scene, resolver, baseUrl, guard, warnings,
                                 &context);
      }
      if (primary) {
        auto parent = inst.parent.lock();
        if (linkedPlacement) {
          // The reader placed this instance at its authored root or child slot.
          // The final graph traversal replaces that exact wrapper and its USEs.
          const std::string oldDef = placementTemplate->getDEF();
          const std::string newDef = primary->getDEF();
          if (!oldDef.empty()) {
            auto def = scene.defs.find(oldDef);
            if (def != scene.defs.end() && def->second == placementTemplate) {
              if (oldDef == newDef)
                def->second = primary;
              else
                scene.defs.erase(def);
            }
          }
          if (!newDef.empty()) scene.defs[newDef] = primary;
        } else if (parent) {
          proto_detail::attachToParent(parent, inst.parentField, primary);
        } else {
          scene.addRootNode(primary);
        }
        if (!inst.builtinFallback) scene.expandedSources[primary.get()] = inst;
        inst.expanded = true; // writers re-emit via expandedSources
      }
      if (placementTemplate) {
        context.callerResults[placementTemplate] =
            primary ? primary : placementTemplate;
        context.activeCallerTemplates.erase(placementTemplate);
      }
    } catch (const ParseResourceLimitError &) {
      throw;
    } catch (const std::bad_alloc &) {
      throw; // out of memory is fatal, not a lenient candidate failure
    } catch (const std::exception &e) {
      if (placementTemplate) {
        context.callerResults[placementTemplate] = placementTemplate;
        context.activeCallerTemplates.erase(placementTemplate);
      }
      warnings.push_back(
          {ProtoWarning::Kind::InterfaceMismatch, inst.name, e.what()});
    }
    locateWarnings(warnings, firstWarning, inst.sourceLine);
  }
  ExpandGuard rootGuard;
  context.visitedCallerNodes.clear();
  for (auto &node : scene.rootNodes) {
    try {
      node = proto_detail::materializeCallerNode(
          node, scene, resolver, baseUrl, rootGuard, warnings, context);
    } catch (const ParseResourceLimitError &) {
      throw;
    } catch (const std::bad_alloc &) {
      throw; // out of memory is fatal, not a lenient candidate failure
    } catch (const std::exception &e) {
      warnings.push_back({ProtoWarning::Kind::InterfaceMismatch,
                          node ? node->nodeTypeName() : std::string{}, e.what()});
    }
  }
}

std::vector<ExternProtoSplice> retryPendingExterns(
    Scene &scene, const x3d::codec::ProtoDeclarationResolver &resolver,
    const std::string &baseUrl, std::vector<ProtoWarning> &warnings,
    const std::function<bool(const X3DNode *)> &isLive) {
  auto pending = std::exchange(scene.pendingExternInstances, {});
  std::unordered_set<std::string> known;
  for (const auto &entry : pending) known.insert(entry.pendingUrl);
  std::erase_if(scene.pendingExternProtos, [&](const auto &url) { return known.contains(url); });
  proto_detail::ExpandContext context;
  std::vector<ExternProtoSplice> splices;
  for (auto &entry : pending) {
    auto &instance = entry.instance;
    auto placeholder = instance.placementTemplate.lock();
    if (!placeholder) continue;
    if (!isLive(placeholder.get())) {
      if (!entry.unplaced) continue;
      if (std::ranges::find(scene.pendingExternProtos, entry.pendingUrl) == scene.pendingExternProtos.end())
        scene.pendingExternProtos.push_back(entry.pendingUrl);
      scene.pendingExternInstances.push_back(std::move(entry));
      continue;
    }
    std::shared_ptr<X3DNode> primary;
    try {
      ExpandGuard guard;
      guard.activeDeclarations = std::move(entry.activeDeclarations);
      guard.depth = entry.depth;
      context.resumeExtern = std::move(entry.candidate);
      primary = expandInstance(instance, scene, resolver, baseUrl, guard, warnings, &context);
    } catch (const std::bad_alloc &) {
      throw;
    } catch (const std::exception &error) {
      warnings.push_back({ProtoWarning::Kind::UnresolvedExtern, instance.name, error.what()});
      continue;
    }
    if (!primary) continue;
    primary->setDEF(placeholder->getDEF());
    instance.expanded = true;
    scene.expandedSources[primary.get()] = instance;
    for (auto &original : scene.protoInstances) {
      if (original.placementTemplate.lock() != placeholder) continue;
      original.declaration = instance.declaration;
      original.expanded = true;
    }
    splices.push_back({std::move(placeholder), std::move(primary)});
  }
  spliceExternPlacements(scene, splices);
  return splices;
}

void spliceExternPlacements(Scene &scene, const std::vector<ExternProtoSplice> &splices) {
  if (splices.empty()) return;
  proto_detail::ExpandContext context;
  context.replaceOnly = true;
  for (const auto &splice : splices) context.callerResults.emplace(splice.placeholder, splice.primary);
  for (auto &[name, node] : scene.defs)
    if (auto replacement = context.callerResults.find(node); replacement != context.callerResults.end())
      node = replacement->second;
  for (auto &placement : scene.protoPeerPlacements)
    for (auto *node : {&placement.primary, &placement.peer})
      if (auto replacement = context.callerResults.find(node->lock()); replacement != context.callerResults.end())
        *node = replacement->second;
  ExpandGuard guard;
  std::vector<ProtoWarning> unused;
  for (auto *roots : {&scene.rootNodes, &scene.protoPeerNodes})
    for (auto &node : *roots)
      node = proto_detail::materializeCallerNode(node, scene, x3d::codec::noopProtoResolver, {},
                                                 guard, unused, context);
  scene.resolveRoutes();
}

} // namespace x3d::runtime
