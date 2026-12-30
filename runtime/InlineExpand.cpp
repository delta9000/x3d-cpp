// InlineExpand.cpp — out-of-line definitions for InlineExpand.hpp.
// Parse-time Inline expansion.

#include "InlineExpand.hpp"
#include "FieldRead.hpp"
#include "FieldTypeMatch.hpp"
#include "RecursionLimits.hpp"
#include "ResourceBudget.hpp"
#include "SceneNames.hpp"
#include "X3DDocument.hpp"
#include "X3DProto.hpp"
#include "X3DProtoClone.hpp"
#include "X3DProtoExpand.hpp"
#include "X3DScene.hpp"
#include "validate/ProfileFit.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/InlineGeometry.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include <optional>
#include <string_view>
#include <typeinfo>
#include <unordered_set>
#include <utility>

namespace x3d::runtime::inline_detail {
using x3d::nodes::X3DNodeFactory;

bool isInlineGeometry(const X3DNode *n) {
  return dynamic_cast<const x3d::nodes::InlineGeometry *>(n) != nullptr;
}

// Both node types resolve their URL list through the Inline loader.
bool isInlineLike(const X3DNode *n) {
  return dynamic_cast<const x3d::nodes::Inline *>(n) != nullptr || isInlineGeometry(n);
}

std::string unresolvedDetail(const std::vector<std::string> &urls) {
  if (urls.empty()) return "it has no url";
  std::string detail = "could not load '" + urls.front() + "'";
  if (urls.size() > 1)
    detail += " or its " + std::to_string(urls.size() - 1) + " alternate url" +
              (urls.size() > 2 ? "s" : "");
  return detail;
}

void describeLoadFailure(const std::vector<std::string> &urls,
                         const std::optional<UnreadableDocument> &unreadable, std::string &detail,
                         extract::ResourceDiagnostic &resource) {
  using Reason = extract::ResourceDiagnostic::Reason;
  detail = unresolvedDetail(urls);
  resource.reason = unreadable ? Reason::Malformed : Reason::Unresolved;
  resource.url = unreadable ? unreadable->url : urls.size() == 1 ? urls.front() : std::string();
  if (!unreadable) return;
  detail += (urls.size() > 1 ? "; '" + unreadable->url + "' is malformed (" : ", which is malformed (") +
            unreadable->reason + ")";
}

// Write `value` into field `name` of `n` when the node has it.
template <class T> void setIfPresent(X3DNode &n, const char *name, T value) {
  const FieldInfo *f = findField(n, name);
  if (f && f->set) f->set(n, std::any(value));
}

// Expansion flattens nested Inline indices for routing. A deferred Inline
// still uses the declarations of the document that owns the node.
const Scene &containingScene(const Scene &scene, const std::shared_ptr<X3DNode> &node) {
  for (const auto &[_, child] : scene.expandedInlineScenes)
    if (child && child->nodeBaseUrls.contains(node))
      return containingScene(std::as_const(*child), node);
  return scene;
}

Scene &containingScene(Scene &scene, const std::shared_ptr<X3DNode> &node) {
  return const_cast<Scene &>(containingScene(std::as_const(scene), node));
}

void inheritInlineSource(Scene &scene, const std::shared_ptr<X3DNode> &node,
                         const std::shared_ptr<X3DNode> &source) {
  auto &owner = containingScene(scene, source);
  // Generated models come and go independently of their source document.
  const auto expired = [](const auto &entry) { return entry.first.expired(); };
  std::erase_if(scene.nodeBaseUrls, expired);
  std::erase_if(scene.deferredInlineResolvers, expired);
  if (&owner != &scene) std::erase_if(owner.nodeBaseUrls, expired);
  if (const auto origin = scene.nodeBaseUrls.find(source); origin != scene.nodeBaseUrls.end()) {
    scene.nodeBaseUrls.emplace(node, origin->second);
    if (&owner != &scene) owner.nodeBaseUrls.emplace(node, origin->second);
  }
  const auto loader = scene.deferredInlineResolvers.find(source);
  if (loader != scene.deferredInlineResolvers.end())
    scene.deferredInlineResolvers.emplace(node, loader->second);
}

std::vector<std::string> readUrl(const X3DNode &inl) {
  const FieldInfo *u = findField(inl, "url");
  if (!u || !u->get) return {};
  std::any v = u->get(inl);
  const auto *urls = fieldValueAs<std::vector<std::string>>(v);
  return urls ? *urls : std::vector<std::string>{};
}

bool readLoad(const X3DNode &inl) {
  const FieldInfo *l = findField(inl, "load");
  if (!l || !l->get) return true;
  std::any v = l->get(inl);
  const bool *load = fieldValueAs<bool>(v);
  return load ? *load : true;
}

bool isGeometryNode(const X3DNode *n) {
  return n && x3d::nodes::X3DInterfaceRegistry::nodeImplements(
                  n, x3d::nodes::InterfaceId::X3DGeometryNode);
}

std::shared_ptr<X3DNode> selectGeometry(Scene &child, const std::string &fragment) {
  if (!fragment.empty()) {
    auto named = child.resolve(fragment);
    return isGeometryNode(named.get()) ? named : nullptr;
  }
  std::unordered_set<const X3DNode *> seen;
  std::shared_ptr<X3DNode> found;
  std::function<void(const std::shared_ptr<X3DNode> &, std::size_t)> walk =
      [&](const std::shared_ptr<X3DNode> &n, std::size_t depth) {
        if (found || !n || depth >= kMaxNestingDepth || !seen.insert(n.get()).second) return;
        if (isGeometryNode(n.get())) { found = n; return; }
        forEachSceneChild(child.expandedInlineScenes, *n, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
          walk(c, depth + 1);
        });
      };
  for (const auto &root : child.rootNodes) walk(root, 0);
  return found;
}

void applyInlineGeometryFields(const X3DNode &inlineGeometry, X3DNode &geometry) {
  const auto *ig = dynamic_cast<const x3d::nodes::InlineGeometry *>(&inlineGeometry);
  if (!ig) return;
  setIfPresent(geometry, "solid", static_cast<bool>(ig->getSolid()));
  const FieldInfo *normal = findField(geometry, "normal");
  if (normal && normal->get) {
    std::any v = normal->get(geometry);
    if (const auto *node = fieldValueAs<std::shared_ptr<X3DNode>>(v); node && *node) return;
  }
  const bool smooth = ig->getSmooth();
  setIfPresent(geometry, "creaseAngle", smooth ? 3.14159265358979323846f : 0.0f);
  setIfPresent(geometry, "normalPerVertex", smooth);
}

std::shared_ptr<X3DNode> makeGroup(const std::vector<std::shared_ptr<X3DNode>> &content) {
  auto g = X3DNodeFactory::create("Group");
  parse_meter::chargeNode();
  const FieldInfo *ch = findField(*g, "children");
  if (ch && ch->set)
    ch->set(*g, std::any(content));
  return g;
}

void hoistChildRoutes(Scene &child,
                      std::vector<ResolvedProtoRoute> &dst) {
  child.resolveRoutes(); // fill Route::from/to weak_ptrs from child.defs
  for (const Route &r : child.routes) {
    auto from = r.from.lock();
    auto to = r.to.lock();
    if (from && to)
      dst.push_back({from, r.fromField, to, r.toField});
  }
  for (const auto &pr : child.resolvedProtoRoutes) dst.push_back(pr);
  for (const auto &ir : child.resolvedInlineRoutes) dst.push_back(ir);
}

bool replaceInParent(X3DNode &parent, const X3DNode *target,
                     const std::shared_ptr<X3DNode> &replacement) {
  for (const auto &f : parent.fields()) {
    if (!f.get || !f.set) continue;
    if (f.type == X3DFieldType::SFNode) {
      FieldRef<std::shared_ptr<X3DNode>> c(parent, f);
      if (c && c->get() == target) {
        f.set(parent, std::any(replacement));
        return true;
      }
    } else if (f.type == X3DFieldType::MFNode) {
      FieldRef<std::vector<std::shared_ptr<X3DNode>>> cur(parent, f);
      if (!cur) continue;
      for (std::size_t i = 0; i < cur->size(); ++i)
        if ((*cur)[i].get() == target) {
          auto kids = *cur;
          kids[i] = replacement;
          f.set(parent, std::any(std::move(kids)));
          return true;
        }
    }
  }
  return false;
}

void wireProtoImports(Scene &scene) {
  if (scene.deferredProtoRoutes.empty()) return;
  struct Endpoint {
    std::vector<ProtoRedirect> targets;
    std::optional<X3DFieldType> type;
  };
  auto resolve = [&](const DeferredProtoEndpoint &input, bool source) -> Endpoint {
    Endpoint output{{}, input.nominalType};
    if (input.exportedName.empty()) {
      for (const auto &[weak, field] : input.targets)
        if (auto node = weak.lock()) output.targets.push_back({node, field});
      return output;
    }
    auto inl = input.inlineNode.lock();
    if (!inl) return {};
    const auto found = scene.expandedInlineScenes.find(inl.get());
    if (found == scene.expandedInlineScenes.end() || !found->second) return {};
    auto &child = *found->second;
    auto node = scene_names::exportedNode(child, input.exportedName);
    if (!node) return {};
    auto instance = child.expandedSources.find(node.get());
    if (instance != child.expandedSources.end() &&
        (instance->second.declaration || instance->second.externDeclaration) &&
        input.field != "metadata" && input.field != "set_metadata" &&
        input.field != "metadata_changed") {
      const auto &inst = instance->second;
      const auto &fields = inst.externDeclaration ? inst.externDeclaration->interface
                                                  : inst.declaration->interface;
      const auto *field = findProtoRouteField(fields, input.field, source);
      if (!field || (source ? field->access != AccessType::OutputOnly &&
                                  field->access != AccessType::InputOutput
                            : field->access != AccessType::InputOnly &&
                                  field->access != AccessType::InputOutput)) return {};
      output.type = field->type;
      auto redirects = child.protoRedirects.find(node.get());
      if (redirects != child.protoRedirects.end()) {
        auto targets = redirects->second.find(field->name);
        if (targets != redirects->second.end()) output.targets = targets->second;
      }
      if (output.targets.empty()) output.targets.push_back({node, field->name});
    } else {
      output.targets.push_back({node, input.field});
    }
    return output;
  };
  auto physical = [&](const ProtoRedirect &target, bool source,
                      std::optional<X3DFieldType> nominal) -> std::optional<FieldInfo> {
    if (!target.targetNode) return {};
    auto field = proto_detail::findIsBodyField(*target.targetNode, target.targetField,
        source ? AccessType::OutputOnly : AccessType::InputOnly, *scene.authorFields);
    if (!field || (nominal && !sameWireType(field->type, *nominal))) return {};
    if (source ? field->access != AccessType::OutputOnly && field->access != AccessType::InputOutput
               : field->access != AccessType::InputOnly && field->access != AccessType::InputOutput)
      return {};
    return field;
  };
  struct RouteKey {
    const X3DNode *from, *to;
    std::string fromField, toField;
    bool operator==(const RouteKey &) const = default;
  };
  struct RouteHash {
    std::size_t operator()(const RouteKey &key) const {
      auto h = std::hash<const X3DNode *>{}(key.from);
      auto mix = [&](std::size_t value) { h ^= value + 0x9e3779b9 + (h << 6) + (h >> 2); };
      mix(std::hash<const X3DNode *>{}(key.to));
      mix(std::hash<std::string>{}(key.fromField));
      mix(std::hash<std::string>{}(key.toField));
      return h;
    }
  };
  std::unordered_set<RouteKey, RouteHash> published;
  for (const auto &route : scene.resolvedInlineRoutes)
    published.insert({route.from.get(), route.to.get(), route.fromField, route.toField});
  for (const auto &route : scene.deferredProtoRoutes) {
    if (route.owner.expired()) continue;
    const auto sources = resolve(route.source, true);
    const auto sinks = resolve(route.sink, false);
    if (sources.type && sinks.type && !sameWireType(*sources.type, *sinks.type)) continue;
    for (const auto &source : sources.targets) {
      const auto from = physical(source, true, sources.type);
      if (!from) continue;
      for (const auto &sink : sinks.targets) {
        const auto to = physical(sink, false, sinks.type);
        if (!to || !sameWireType(from->type, to->type)) continue;
        if (published.insert({source.targetNode.get(), sink.targetNode.get(),
                              from->x3dName, to->x3dName}).second)
          scene.resolvedInlineRoutes.push_back(
              {source.targetNode, from->x3dName, sink.targetNode, to->x3dName});
      }
    }
  }
}

} // namespace x3d::runtime::inline_detail
namespace x3d::runtime {

namespace {

thread_local InlineLoadBatch *activeBatch = nullptr;
thread_local LoadFailureScope *activeFailures = nullptr;

// Node types whose read result lives partly outside node fields, or whose
// content depends on where the document is loaded.
bool clonesFaithfully(const X3DNode &node) {
  const std::string type = node.nodeTypeName();
  return type != "Inline" && type != "InlineGeometry" && type != "Script" && type != "ShaderPart" && type != "ShaderProgram" &&
         type != "GeoLOD" && !type.starts_with("HAnim") &&
         typeid(node) != typeid(ProtoInstanceTemplate);
}

// Visit what deepClone visits; false when a node needs a fresh load.
bool checkCloneable(const Scene &scene, const SFNode &node,
                    std::unordered_set<const X3DNode *> &seen, std::size_t depth) {
  if (!node || !seen.insert(node.get()).second) return true;
  if (depth >= kMaxNestingDepth || !clonesFaithfully(*node)) return false;
  const auto &source = *node;
  if (typeid(source) == typeid(UnknownNode)) {
    for (const auto &child : static_cast<const UnknownNode &>(source).children)
      if (!checkCloneable(scene, child.node, seen, depth + 1)) return false;
    return true;
  }
  for (const FieldInfo &f : node->fields()) {
    // A reader that set an event field ran its handler; a copy cannot.
    if (!f.get || !f.set) {
      if (scene.authoredScalarFields.contains(node, f.x3dName)) return false;
      continue;
    }
    if (f.type == X3DFieldType::SFNode) {
      FieldRef<SFNode> child(*node, f);
      if (child && !checkCloneable(scene, *child, seen, depth + 1)) return false;
    } else if (f.type == X3DFieldType::MFNode) {
      FieldRef<MFNode> kids(*node, f);
      if (kids)
        for (const auto &kid : *kids)
          if (!checkCloneable(scene, kid, seen, depth + 1)) return false;
    }
  }
  return true;
}

} // namespace

InlineLoadBatch *InlineLoadBatch::active() { return activeBatch; }

LoadFailureScope::LoadFailureScope() : outer_(std::exchange(activeFailures, this)) {}
LoadFailureScope::~LoadFailureScope() { activeFailures = outer_; }

void LoadFailureScope::note(const std::string &url, const std::string &reason) {
  if (activeFailures && !activeFailures->first_) activeFailures->first_ = {url, reason};
}

InlineLoadBatchScope::InlineLoadBatchScope() {
  if (activeBatch) return;
  owned_ = std::make_unique<InlineLoadBatch>();
  activeBatch = owned_.get();
}

InlineLoadBatchScope::~InlineLoadBatchScope() {
  if (owned_) activeBatch = nullptr;
}

bool canCloneInlineScene(const Scene &source) {
  if (source.authorFields->entryCount() != 0 || !source.protoDeclarations.empty() ||
      !source.externProtoDeclarations.empty() || !source.protoInstances.empty() ||
      !source.resolvedProtoRoutes.empty() || !source.deferredProtoRoutes.empty() ||
      !source.protoPeerNodes.empty() || !source.protoPeerPlacements.empty() ||
      !source.expandedInlines.empty() || !source.pendingInlines.empty() ||
      !source.pendingInlineFallbacks.empty() || !source.pendingExternProtos.empty() ||
      !source.pendingExternInstances.empty() || source.pendingProtoResolver ||
      !source.resolvedInlineRoutes.empty() || !source.expandedInlineScenes.empty() ||
      !source.protoRedirects.empty() || !source.expandedSources.empty() ||
      !source.opaqueChildren.empty() || !source.deferredInlineResolvers.empty() ||
      !source.refusedInlines.empty() ||
      !source.unitFieldSources.empty() || !source.protoInitialValueProfiles.empty() ||
      *source.hasNormalizedUnitValues)
    return false;
  std::unordered_set<const X3DNode *> seen;
  for (const auto &root : source.rootNodes)
    if (!checkCloneable(source, root, seen, 0)) return false;
  for (const auto &[name, node] : source.defs)
    if (node && !seen.contains(node.get())) return false;
  for (const auto &route : source.routes)
    if (route.binding != Route::Binding::DefNames) return false;
  for (const auto &[weak, url] : source.nodeBaseUrls) {
    const auto node = weak.lock();
    if (node && !seen.contains(node.get())) return false;
  }
  for (const auto &[node, fields] : source.childFieldOrder)
    if (!seen.contains(node)) return false;
  return true;
}

std::shared_ptr<Scene> cloneInlineScene(const Scene &source, std::size_t *nodes) {
  auto copy = std::make_shared<Scene>();
  clone_detail::CloneMap clones;
  // The file reader records a base URL for each distinct node.
  clones.reserve(source.nodeBaseUrls.size());
  const CloneContext context;
  clone_detail::NodeRemap remap(clones, context);
  const auto cloneOf = [&](const X3DNode *node) -> std::shared_ptr<X3DNode> {
    const auto it = clones.find(node);
    return it == clones.end() ? nullptr : it->second;
  };
  copy->rootNodes.reserve(source.rootNodes.size());
  for (const auto &root : source.rootNodes) copy->rootNodes.push_back(remap(root));
  copy->defs.reserve(source.defs.size());
  for (const auto &[name, node] : source.defs) copy->defs.emplace(name, cloneOf(node.get()));
  copy->routes = source.routes;
  for (auto &route : copy->routes) {
    if (const auto from = route.from.lock()) route.from = cloneOf(from.get());
    if (const auto to = route.to.lock()) route.to = cloneOf(to.get());
  }
  copy->pendingInlineWarnings = source.pendingInlineWarnings;
  copy->externalProtoDefinitionDepthIssues = source.externalProtoDefinitionDepthIssues;
  copy->childFieldOrder.reserve(source.childFieldOrder.size());
  for (const auto &[node, fields] : source.childFieldOrder)
    copy->childFieldOrder.emplace(cloneOf(node).get(), fields);
  copy->imports = source.imports;
  copy->exports = source.exports;
  copy->sourceProfile = source.sourceProfile;
  copy->sourceVersion = source.sourceVersion;
  copy->sourceComponents = source.sourceComponents;
  copy->sourceUnits = source.sourceUnits;
  source.authoredScalarFields.copyClonesTo(clones, copy->authoredScalarFields);
  source.normalizedUnitFields.copyClonesTo(clones, copy->normalizedUnitFields);
  for (const auto &[weak, url] : source.nodeBaseUrls)
    if (const auto node = weak.lock()) copy->nodeBaseUrls.emplace(cloneOf(node.get()), url);
  if (nodes) *nodes = remap.chargedNodes();
  return copy;
}
void expandInlines(Scene &scene, const InlineResolver &resolver,
                   const std::string &baseUrl,
                   std::vector<InlineWarning> &warnings,
                   const std::function<void(X3DNode *,
                              const std::shared_ptr<X3DNode> &)> &onExpanded,
                   const std::function<bool(const X3DNode *)> &select,
                   const extract::ResourceDiagnostic *requestOrigin) {
  using namespace inline_detail;
  // Inlines in this pass that name one document may share its parse.
  InlineLoadBatchScope batch;

  struct InlineSite { SFNode node; std::vector<Scene *> scopes; };
  std::vector<InlineSite> inlines;
  std::vector<Scene *> scopes{&scene};
  struct GeometrySite { X3DNode *parent; std::shared_ptr<X3DNode> inl; };
  std::vector<GeometrySite> geometrySites;
  std::unordered_set<const X3DNode *> walked;
  const auto walk = [&](auto &self, const SFNode &node, std::size_t depth) -> void {
    if (!node || depth >= kMaxNestingDepth || !walked.insert(node.get()).second) return;
    if (dynamic_cast<const x3d::nodes::Inline *>(node.get())) {
      const auto mounted = scene.expandedInlineScenes.find(node);
      if (mounted == scene.expandedInlineScenes.end()) {
        if (!select || select(node.get())) inlines.push_back({node, scopes});
      } else if (Scene *child = mounted->second.get()) {
        scopes.push_back(child);
        for (const auto *roots : {&child->rootNodes, &child->protoPeerNodes})
          for (const auto &root : *roots) self(self, root, depth + 1);
        scopes.pop_back();
      }
    }
    forEachChildNode(*node, [&](const FieldInfo &, const SFNode &child) {
      if (isInlineGeometry(child.get())) geometrySites.push_back({node.get(), child});
      else self(self, child, depth + 1);
    });
  };
  for (const auto *roots : {&scene.rootNodes, &scene.protoPeerNodes})
    for (const auto &root : *roots) walk(walk, root, 0);

  auto expandOne = [&](const InlineSite &site) {
    const auto &inl = site.node;
    if (!readLoad(*inl)) { // load=FALSE: leave node un-expanded (Tier 3)
      scene.pendingInlines.erase(inl.get());
      scene.pendingInlineFallbacks.erase(inl.get());
      return;
    }
    std::vector<std::string> urls = readUrl(*inl);
    const auto retained = scene.deferredInlineResolvers.find(inl);
    const auto &load = retained == scene.deferredInlineResolvers.end()
        ? resolver : retained->second;
    std::shared_ptr<Scene> child;
    const std::string &sourceBase = scene.baseUrlOf(inl, baseUrl);
    // ADR-0079: the typed form of this Inline's own load failures.
    const auto typed = [&](extract::ResourceDiagnostic::Reason reason,
                           std::string url) {
      extract::ResourceDiagnostic d;
      d.reason = reason;
      d.sourceUrl = sourceBase;
      d.url = std::move(url);
      d.nodeType = requestOrigin ? requestOrigin->nodeType : "Inline";
      d.nodeDEF = inl->getDEF();
      d.field = requestOrigin ? requestOrigin->field : "url";
      return d;
    };
    const auto report = [&](InlineWarning warning) {
      setWarningLine(warning, inl->sourceLine());
      warnings.push_back(std::move(warning));
    };
    parse_meter::chargeInlineLoad();
    const auto &parent = select ? containingScene(scene, inl) : scene;
    const bool checkCapabilities = parent.sourceVersion && parent.sourceVersion->major >= 4 &&
                                   parent.sourceProfile.has_value();
    std::optional<InlineWarning> cycle;
    bool rejected = false;
    std::size_t candidate = 0;
    std::optional<UnreadableDocument> unreadable; // met before a pending candidate
    if (auto saved = scene.pendingInlineFallbacks.extract(inl.get());
        !saved.empty() && saved.mapped().urls == urls) {
      candidate = saved.mapped().candidate;
      rejected = saved.mapped().rejectedCapabilities;
      unreadable = std::move(saved.mapped().unreadable);
    }
    LoadFailureScope failures;
    try {
      if (!checkCapabilities) {
        child = load(urls, sourceBase);
      } else {
        for (; candidate < urls.size(); ++candidate) {
          const auto &url = urls[candidate];
          try {
            child = load({url}, sourceBase);
          } catch (const InlineCycleError &error) {
            cycle = InlineWarning{InlineWarning::Kind::Cycle, inl->getDEF(), error.what(),
                                  typed(extract::ResourceDiagnostic::Reason::Cycle, error.url())};
            continue;
          }
          if (!child) continue;
          const auto shortfalls = modelComponentShortfalls(parent, *child);
          if (shortfalls.empty()) break;
          for (const auto &[component, level] : shortfalls) {
            const auto resource = typed(extract::ResourceDiagnostic::Reason::CapabilityMismatch,
                                        url);
            std::string detail = resource.nodeType + " declarations require component " + component + ":" +
                                 std::to_string(level) + " above the containing profile " +
                                 toString(*parent.sourceProfile) + " and its component declarations";
            report({InlineWarning::Kind::CapabilityMismatch, inl->getDEF(),
                                std::move(detail), resource});
          }
          rejected = true;
          child.reset();
        }
      }
    } catch (const InlinePendingError &) {
      // This cursor skips previous entries, including a detected cycle.
      if (cycle) report(std::move(*cycle));
      if (candidate > 0)
        scene.pendingInlineFallbacks.emplace(inl.get(),
            Scene::InlineFallbackCursor{std::move(urls), candidate, rejected,
                unreadable ? std::move(unreadable) : failures.first()});
      scene.pendingInlines.insert(inl.get());
      return;
    } catch (const InlineCycleError &error) {
      scene.pendingInlines.erase(inl.get());
      scene.refusedInlines.insert_or_assign(inl, urls);
      report({InlineWarning::Kind::Cycle, inl->getDEF(), error.what(),
                          typed(extract::ResourceDiagnostic::Reason::Cycle, error.url())});
      return;
    } catch (const ParseResourceLimitError &error) {
      // Inside a parse the limit belongs to the whole document; a load at run
      // time fails only this Inline.
      if (parse_meter::active()) throw;
      scene.pendingInlines.erase(inl.get());
      report({InlineWarning::Kind::LoadError, inl->getDEF(), error.what(),
                          typed(extract::ResourceDiagnostic::Reason::Malformed, "")});
      return;
    }
    scene.pendingInlines.erase(inl.get());
    if (!child) {
      if (cycle) {
        report(std::move(*cycle));
        scene.refusedInlines.insert_or_assign(inl, urls);
      }
      if (cycle || rejected) return;
      if (!unreadable) unreadable = failures.first();
      InlineWarning warning{unreadable ? InlineWarning::Kind::LoadError
                                       : InlineWarning::Kind::UnresolvedUrl,
                            inl->getDEF(), {},
                            typed(extract::ResourceDiagnostic::Reason::Unresolved, "")};
      describeLoadFailure(urls, unreadable, warning.detail, warning.resource);
      report(std::move(warning));
      return; // node stays un-expanded; round-trips normally (no map entry)
    }
    // Child-document warnings arrive typed Source with the fetched URL; name
    // the Inline that fetched them where the loader could not.
    for (InlineWarning &w : child->pendingInlineWarnings) {
      if (w.resource.reason != extract::ResourceDiagnostic::Reason::Source ||
          !w.resource.nodeType.empty()) continue;
      w.resource.nodeType = requestOrigin ? requestOrigin->nodeType : "Inline";
      w.resource.nodeDEF = inl->getDEF();
      w.resource.field = requestOrigin ? requestOrigin->field : "url";
    }
    warnings.insert(warnings.end(), child->pendingInlineWarnings.begin(),
                    child->pendingInlineWarnings.end());
    child->pendingInlineWarnings.clear();
    scene.authorFields->importFrom(*child->authorFields);
    hoistChildRoutes(*child, scene.resolvedInlineRoutes);
    scene.deferredProtoRoutes.insert(scene.deferredProtoRoutes.end(),
        child->deferredProtoRoutes.begin(), child->deferredProtoRoutes.end());
    scene.nodeBaseUrls.insert(child->nodeBaseUrls.begin(), child->nodeBaseUrls.end());
    scene.deferredInlineResolvers.insert(child->deferredInlineResolvers.begin(),
                                        child->deferredInlineResolvers.end());
    scene.refusedInlines.merge(child->refusedInlines);
    scene.pendingInlines.insert(child->pendingInlines.begin(), child->pendingInlines.end());
    scene.pendingInlineFallbacks.insert(child->pendingInlineFallbacks.begin(),
                                        child->pendingInlineFallbacks.end());
    for (const auto &[nestedGroup, nestedInline] : child->expandedInlines)
      scene.expandedInlines[nestedGroup] = nestedInline;
    for (const auto &peer : child->protoPeerNodes)
      scene.protoPeerNodes.push_back(peer);
    scene.protoPeerPlacements.insert(scene.protoPeerPlacements.end(),
        child->protoPeerPlacements.begin(), child->protoPeerPlacements.end());
    // Keep both document-local lookups and the outer traversal index current.
    for (Scene *scope : site.scopes) {
      scope->expandedInlineScenes[inl] = child;
      scope->expandedInlineScenes.insert(child->expandedInlineScenes.begin(),
                                         child->expandedInlineScenes.end());
    }
    if (onExpanded) onExpanded(nullptr, inl);
  };

  // X3D 4.1 InlineGeometry: the selected geometry node of the loaded scene
  // takes the InlineGeometry's slot; the original is kept for the writers.
  auto expandGeometry = [&](const std::shared_ptr<X3DNode> &ig, X3DNode *parent) {
    if (select && !select(ig.get())) return;
    if (!readLoad(*ig)) {
      scene.pendingInlines.erase(ig.get());
      return;
    }
    const std::vector<std::string> urls = readUrl(*ig);
    const auto retained = scene.deferredInlineResolvers.find(ig);
    const auto &load = retained == scene.deferredInlineResolvers.end()
        ? resolver : retained->second;
    const std::string &sourceBase = scene.baseUrlOf(ig, baseUrl);
    const auto warn = [&](InlineWarning::Kind kind, extract::ResourceDiagnostic::Reason reason,
                          std::string url, std::string detail) {
      extract::ResourceDiagnostic d;
      d.reason = reason;
      d.sourceUrl = sourceBase;
      d.url = std::move(url);
      d.nodeType = "InlineGeometry";
      d.nodeDEF = ig->getDEF();
      d.field = "url";
      InlineWarning warning{kind, ig->getDEF(), std::move(detail), std::move(d)};
      setWarningLine(warning, ig->sourceLine());
      warnings.push_back(std::move(warning));
    };
    std::shared_ptr<Scene> child;
    std::shared_ptr<X3DNode> geometry;
    bool cycle = false;
    LoadFailureScope failures;
    for (const std::string &raw : urls) {
      const std::size_t hash = raw.find('#');
      const std::string candidate = raw.substr(0, hash);
      const std::string fragment = hash == std::string::npos ? "" : raw.substr(hash + 1);
      if (candidate.empty()) continue;
      std::shared_ptr<Scene> loaded;
      parse_meter::chargeInlineLoad();
      try {
        loaded = load({candidate}, sourceBase);
      } catch (const InlinePendingError &) {
        // The first candidate that is Ready or Pending wins: wait for it.
        scene.pendingInlines.insert(ig.get());
        return;
      } catch (const InlineCycleError &error) {
        warn(InlineWarning::Kind::Cycle, extract::ResourceDiagnostic::Reason::Cycle,
             error.url(), error.what());
        cycle = true;
        continue;
      } catch (const ParseResourceLimitError &error) {
        if (parse_meter::active()) throw; // see Inline above
        warn(InlineWarning::Kind::LoadError, extract::ResourceDiagnostic::Reason::Malformed,
             raw, error.what());
        continue;
      }
      if (!loaded) continue;
      auto selected = selectGeometry(*loaded, fragment);
      if (!selected || scene.expandedInlines.count(selected.get())) {
        warn(InlineWarning::Kind::LoadError, extract::ResourceDiagnostic::Reason::Malformed,
             raw, raw + ": no " + (fragment.empty() ? "geometry node" : "geometry node '" +
                                   fragment + "'") + " in the document");
        continue;
      }
      child = std::move(loaded);
      geometry = std::move(selected);
      break;
    }
    scene.pendingInlines.erase(ig.get());
    if (!child) {
      extract::ResourceDiagnostic failed;
      std::string detail;
      describeLoadFailure(urls, failures.first(), detail, failed);
      warn(failures.first() ? InlineWarning::Kind::LoadError : InlineWarning::Kind::UnresolvedUrl,
           failed.reason, failed.url, std::move(detail));
      if (cycle) scene.refusedInlines.insert_or_assign(ig, urls);
      return;
    }
    warnings.insert(warnings.end(), child->pendingInlineWarnings.begin(),
                    child->pendingInlineWarnings.end());
    child->pendingInlineWarnings.clear();
    applyInlineGeometryFields(*ig, *geometry);
    scene.authorFields->importFrom(*child->authorFields);
    // Only routes within the geometry's own subtree come along; the rest of
    // the document is not placed in the scene.
    std::unordered_set<const X3DNode *> subtree;
    std::function<void(const std::shared_ptr<X3DNode> &, std::size_t)> collect =
        [&](const std::shared_ptr<X3DNode> &n, std::size_t depth) {
          if (!n || depth >= kMaxNestingDepth || !subtree.insert(n.get()).second) return;
          forEachSceneChild(child->expandedInlineScenes, *n, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
            collect(c, depth + 1);
          });
        };
    collect(geometry, 0);
    std::vector<ResolvedProtoRoute> routes;
    hoistChildRoutes(*child, routes);
    for (const auto &r : routes)
      if (subtree.count(r.from.get()) && subtree.count(r.to.get()))
        scene.resolvedInlineRoutes.push_back(r);
    // The child's own load state for nodes inside the subtree comes along, as
    // Inline expansion hoists it for the whole document: deferred PROTO
    // routes, nested Inlines (expanded, pending, or with a retained resolver).
    for (const auto &r : child->deferredProtoRoutes)
      if (auto owner = r.owner.lock(); owner && subtree.count(owner.get()))
        scene.deferredProtoRoutes.push_back(r);
    for (const auto &[nestedGroup, nestedInline] : child->expandedInlines)
      if (subtree.count(nestedGroup)) scene.expandedInlines[nestedGroup] = nestedInline;
    for (const auto &[nestedInline, nestedScene] : child->expandedInlineScenes) {
      if (subtree.contains(nestedInline.get())) scene.expandedInlineScenes[nestedInline] = nestedScene;
      for (const auto &[nestedGroup, original] : child->expandedInlines)
        if (original == nestedInline && subtree.count(nestedGroup))
          scene.expandedInlineScenes[nestedInline] = nestedScene;
    }
    for (const X3DNode *pending : child->pendingInlines) {
      if (!subtree.count(pending)) continue;
      scene.pendingInlines.insert(pending);
      if (const auto cursor = child->pendingInlineFallbacks.find(pending);
          cursor != child->pendingInlineFallbacks.end())
        scene.pendingInlineFallbacks.insert(*cursor);
    }
    for (const auto &[weak, nestedResolver] : child->deferredInlineResolvers)
      if (auto n = weak.lock(); n && subtree.count(n.get()))
        scene.deferredInlineResolvers.emplace(weak, nestedResolver);
    scene.refusedInlines.merge(child->refusedInlines);
    scene.nodeBaseUrls.insert(child->nodeBaseUrls.begin(), child->nodeBaseUrls.end());
    scene.expandedInlines[geometry.get()] = ig;
    scene.expandedInlineScenes[ig] = child;
    replaceInParent(*parent, ig.get(), geometry);
    if (onExpanded) onExpanded(parent, geometry);
  };

  for (const auto &site : inlines) expandOne(site);
  for (auto &site : geometrySites) expandGeometry(site.inl, site.parent);
}

void wireInlineImports(Scene &scene) {
  std::unordered_set<std::string_view> aliases;
  for (const Import &imp : scene.imports) {
    if (imp.aliasConflict || imp.inlineDEF.empty() || imp.importedDEF.empty() ||
        !aliases.insert(imp.alias()).second || scene.defs.contains(imp.alias()))
      continue;
    auto inlineIt = scene.defs.find(imp.inlineDEF);
    if (inlineIt == scene.defs.end() || !inlineIt->second)
      continue;
    auto childIt = scene.expandedInlineScenes.find(inlineIt->second.get());
    if (childIt == scene.expandedInlineScenes.end() || !childIt->second)
      continue;
    Scene &child = *childIt->second;
    auto node = scene_names::exportedNode(child, imp.importedDEF);
    if (!node)
      continue;
    scene.defs.try_emplace(imp.alias(), std::move(node));
  }
  inline_detail::wireProtoImports(scene);
}

} // namespace x3d::runtime
