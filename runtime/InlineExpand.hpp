// Parse-time Inline expansion preserves the original node for serialization,
// retains child scenes for IMPORT resolution, and pre-resolves child ROUTEs.
// Child DEFs are isolated from the parent under ISO/IEC 19775-1 §9.4.2;
// cross-Inline references use IMPORT.
#ifndef X3D_RUNTIME_INLINE_EXPAND_HPP
#define X3D_RUNTIME_INLINE_EXPAND_HPP

#include "FieldRead.hpp"
#include "FieldTypeMatch.hpp"
#include "InlineResolver.hpp"
#include "RecursionLimits.hpp"
#include "ResourceBudget.hpp"
#include "X3DScene.hpp"
#include "X3DProtoExpand.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/InlineGeometry.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"
#include "x3d/core/X3DReflection.hpp"

#include <any>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {

using namespace x3d::core;
using x3d::nodes::X3DNodeFactory;

namespace inline_detail {

// Read an Inline's `url` (MFString) via reflection; empty if absent.
inline std::vector<std::string> readUrl(const X3DNode &inl) {
  const FieldInfo *u = findField(inl, "url");
  if (!u || !u->get) return {};
  std::any v = u->get(inl);
  const auto *urls = fieldValueAs<std::vector<std::string>>(v);
  return urls ? *urls : std::vector<std::string>{};
}

// Read an Inline's `load` (SFBool); default TRUE if absent.
inline bool readLoad(const X3DNode &inl) {
  const FieldInfo *l = findField(inl, "load");
  if (!l || !l->get) return true;
  std::any v = l->get(inl);
  const bool *load = fieldValueAs<bool>(v);
  return load ? *load : true;
}

inline bool isInlineGeometry(const X3DNode *n) {
  return dynamic_cast<const x3d::nodes::InlineGeometry *>(n) != nullptr;
}

// An Inline or an X3D 4.1 InlineGeometry: a node whose `url` content stands in
// its place while loaded.
inline bool isInlineLike(const X3DNode *n) {
  return dynamic_cast<const x3d::nodes::Inline *>(n) != nullptr || isInlineGeometry(n);
}

inline bool isGeometryNode(const X3DNode *n) {
  return n && x3d::nodes::X3DInterfaceRegistry::nodeImplements(
                  n, x3d::nodes::InterfaceId::X3DGeometryNode);
}

// The geometry an InlineGeometry takes from its loaded scene: the node named
// by the url's fragment, else the first X3DGeometryNode met depth-first from
// the scene roots.
inline std::shared_ptr<X3DNode> selectGeometry(Scene &child, const std::string &fragment) {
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
        forEachChildNode(*n, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
          walk(c, depth + 1);
        });
      };
  for (const auto &root : child.rootNodes) walk(root, 0);
  return found;
}

// Write `value` into field `name` of `n` when the node has it.
template <class T> void setIfPresent(X3DNode &n, const char *name, T value) {
  const FieldInfo *f = findField(n, name);
  if (f && f->set) f->set(n, std::any(value));
}

// InlineGeometry.solid and .smooth on the loaded geometry. smooth applies to a
// geometry without its own Normal node: creaseAngle pi (smooth) or 0 (faceted)
// and normalPerVertex to match, where the geometry has those fields.
inline void applyInlineGeometryFields(const X3DNode &inlineGeometry, X3DNode &geometry) {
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

// Build a synthetic Group whose "children" are `content`.
inline std::shared_ptr<X3DNode>
makeGroup(const std::vector<std::shared_ptr<X3DNode>> &content) {
  auto g = X3DNodeFactory::create("Group");
  parse_meter::chargeNode();
  const FieldInfo *ch = findField(*g, "children");
  if (ch && ch->set)
    ch->set(*g, std::any(content));
  return g;
}

// §9.4.2: an Inline is an X3DBoundedObject; the Group that stands in for it
// takes its visible, bboxDisplay and author bounding box (bboxCenter,
// bboxSize) so the content shows and bounds as the Inline says.
inline void copyBoundedFields(const X3DNode &inl, X3DNode &group) {
  for (const char *name : {"visible", "bboxDisplay", "bboxCenter", "bboxSize"}) {
    const FieldInfo *from = findField(inl, name), *to = findField(group, name);
    if (from && from->get && to && to->set) to->set(group, from->get(inl));
  }
}

// Pre-resolve the child scene's own ROUTEs (against the child's defs) and append
// to dst, plus hoist any routes the child already pre-resolved (nested inlines /
// protos). All become endpoint-concrete, parent-DEF-independent.
inline void hoistChildRoutes(Scene &child,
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

// Replace `target` with `replacement` inside an MFNode/SFNode field of `parent`.
// Returns true if a slot was found and rewritten.
inline bool replaceInParent(X3DNode &parent, const X3DNode *target,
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

// IMPORT only exposes explicit EXPORT names, never arbitrary child DEFs.
inline std::shared_ptr<X3DNode> exportedNode(Scene &child, const std::string &name) {
  for (const auto &exp : child.exports)
    if ((exp.as.empty() ? exp.localDEF : exp.as) == name && !exp.localDEF.empty())
      return child.resolve(exp.localDEF);
  return {};
}

// Rebind after each Inline load. Concrete routes removed by unload are recreated;
// already-live routes are left alone, so repeated calls do not duplicate edges.
inline void wireProtoImports(Scene &scene) {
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
    auto node = exportedNode(child, input.exportedName);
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

} // namespace inline_detail

/// Expand every load=TRUE Inline and X3D 4.1 InlineGeometry in `scene`, or
/// only those `select` accepts when it is set.
/// Lenient: failures become warnings. A loader that throws InlinePendingError
/// leaves its node unexpanded and listed in Scene::pendingInlines, with no
/// warning; a later call loads it.
inline void expandInlines(Scene &scene, const InlineResolver &resolver,
                          const std::string &baseUrl,
                          std::vector<InlineWarning> &warnings,
                          const std::function<void(X3DNode *,
                              const std::shared_ptr<X3DNode> &)> &onExpanded = {},
                          const std::function<bool(const X3DNode *)> &select = {}) {
  using namespace inline_detail;

  // Collect (parent, inlineNode) pairs first, so we don't mutate fields mid-walk.
  // Walk root-level + every node-typed field, recording the containing node.
  struct Site { X3DNode *parent; std::shared_ptr<X3DNode> inl; };
  std::vector<Site> sites;
  std::vector<std::shared_ptr<X3DNode>> rootInlines; // Inlines that ARE scene roots
  std::vector<Site> geometrySites; // InlineGeometry nodes and their Shapes

  std::unordered_set<const X3DNode *> walked;
  std::function<void(const std::shared_ptr<X3DNode> &, std::size_t)> walk =
      [&](const std::shared_ptr<X3DNode> &n, std::size_t depth) {
        if (!n) return;
        // The same depth cap as the other graph walkers. The readers
        // cap parse depth, but proto expansion can nest deeper than any one
        // document did, and this walk recurses on the native stack.
        if (depth >= kMaxNestingDepth) return;
        if (!walked.insert(n.get()).second) return; // cycle/USE-sharing guard
        // No catch-all here: it would also swallow errors from the
        // recursive walk and silently drop the subtree (FieldRead.hpp).
        forEachChildNode(*n, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
          if (dynamic_cast<const x3d::nodes::Inline *>(c.get()) != nullptr) sites.push_back({n.get(), c});
          else if (isInlineGeometry(c.get())) geometrySites.push_back({n.get(), c});
          else walk(c, depth + 1);
        });
      };
  for (const auto *roots : {&scene.rootNodes, &scene.protoPeerNodes})
    for (const auto &r : *roots) {
      if (r && dynamic_cast<const x3d::nodes::Inline *>(r.get()) != nullptr) {
        if (walked.insert(r.get()).second) rootInlines.push_back(r);
      } else walk(r, 0);
    }

  auto expandOne = [&](const std::shared_ptr<X3DNode> &inl,
                       X3DNode *parent /* null => scene root */) {
    if (select && !select(inl.get())) return;
    if (!readLoad(*inl)) { // load=FALSE: leave node un-expanded (Tier 3)
      scene.pendingInlines.erase(inl.get());
      return;
    }
    std::vector<std::string> urls = readUrl(*inl);
    const auto origin = scene.nodeBaseUrls.find(inl);
    const auto retained = scene.deferredInlineResolvers.find(inl);
    const auto &load = retained == scene.deferredInlineResolvers.end()
        ? resolver : retained->second;
    std::shared_ptr<Scene> child;
    const std::string &sourceBase =
        origin == scene.nodeBaseUrls.end() ? baseUrl : origin->second;
    // ADR-0079: the typed form of this Inline's own load failures.
    const auto typed = [&](extract::ResourceDiagnostic::Reason reason,
                           std::string url) {
      extract::ResourceDiagnostic d;
      d.reason = reason;
      d.sourceUrl = sourceBase;
      d.url = std::move(url);
      d.nodeType = "Inline";
      d.nodeDEF = inl->getDEF();
      d.field = "url";
      return d;
    };
    parse_meter::chargeInlineLoad();
    try {
      child = load(urls, sourceBase);
    } catch (const InlinePendingError &) {
      scene.pendingInlines.insert(inl.get());
      return;
    } catch (const InlineCycleError &error) {
      scene.pendingInlines.erase(inl.get());
      warnings.push_back({InlineWarning::Kind::Cycle, inl->getDEF(), error.what(),
                          typed(extract::ResourceDiagnostic::Reason::Cycle, error.url())});
      return;
    }
    scene.pendingInlines.erase(inl.get());
    if (!child) {
      warnings.push_back({InlineWarning::Kind::UnresolvedUrl, inl->getDEF(),
                          urls.empty() ? "no url" : urls.front(),
                          typed(extract::ResourceDiagnostic::Reason::Unresolved, "")});
      return; // node stays un-expanded; round-trips normally (no map entry)
    }
    // Child-document warnings arrive typed Source with the fetched URL; name
    // the Inline that fetched them where the loader could not.
    for (InlineWarning &w : child->pendingInlineWarnings) {
      if (w.resource.reason != extract::ResourceDiagnostic::Reason::Source ||
          !w.resource.nodeType.empty()) continue;
      w.resource.nodeType = "Inline";
      w.resource.nodeDEF = inl->getDEF();
      w.resource.field = "url";
    }
    warnings.insert(warnings.end(), child->pendingInlineWarnings.begin(),
                    child->pendingInlineWarnings.end());
    child->pendingInlineWarnings.clear();
    // Build the Group from the child's root nodes; isolate child DEFs (we never
    // copy child.defs into scene.defs).
    scene.authorFields->importFrom(*child->authorFields);
    auto group = makeGroup(child->rootNodes);
    copyBoundedFields(*inl, *group);
    hoistChildRoutes(*child, scene.resolvedInlineRoutes);
    scene.deferredProtoRoutes.insert(scene.deferredProtoRoutes.end(),
        child->deferredProtoRoutes.begin(), child->deferredProtoRoutes.end());
    scene.nodeBaseUrls.insert(child->nodeBaseUrls.begin(), child->nodeBaseUrls.end());
    scene.deferredInlineResolvers.insert(child->deferredInlineResolvers.begin(),
                                        child->deferredInlineResolvers.end());
    scene.pendingInlines.insert(child->pendingInlines.begin(), child->pendingInlines.end());
    for (const auto &[nestedGroup, nestedInline] : child->expandedInlines)
      scene.expandedInlines[nestedGroup] = nestedInline;
    for (const auto &[nestedInline, nestedScene] : child->expandedInlineScenes)
      scene.expandedInlineScenes[nestedInline] = nestedScene;
    for (const auto &peer : child->protoPeerNodes)
      scene.protoPeerNodes.push_back(peer);
    scene.expandedInlines[group.get()] = inl; // preserve for writer round-trip
    // Retain the child scene so a parent <IMPORT...> can resolve an imported
    // DEF/EXPORT against it (§9.2). Keyed by the original Inline node.
    scene.expandedInlineScenes[inl.get()] = child;
    if (parent) {
      replaceInParent(*parent, inl.get(), group);
    } else {
      for (auto *roots : {&scene.rootNodes, &scene.protoPeerNodes})
        for (auto &r : *roots)
          if (r.get() == inl.get()) r = group;
    }
    if (onExpanded) onExpanded(parent, group);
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
    const auto origin = scene.nodeBaseUrls.find(ig);
    const auto retained = scene.deferredInlineResolvers.find(ig);
    const auto &load = retained == scene.deferredInlineResolvers.end()
        ? resolver : retained->second;
    const std::string &sourceBase =
        origin == scene.nodeBaseUrls.end() ? baseUrl : origin->second;
    const auto warn = [&](InlineWarning::Kind kind, extract::ResourceDiagnostic::Reason reason,
                          std::string url, std::string detail) {
      extract::ResourceDiagnostic d;
      d.reason = reason;
      d.sourceUrl = sourceBase;
      d.url = std::move(url);
      d.nodeType = "InlineGeometry";
      d.nodeDEF = ig->getDEF();
      d.field = "url";
      warnings.push_back({kind, ig->getDEF(), std::move(detail), std::move(d)});
    };
    std::shared_ptr<Scene> child;
    std::shared_ptr<X3DNode> geometry;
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
      warn(InlineWarning::Kind::UnresolvedUrl, extract::ResourceDiagnostic::Reason::Unresolved,
           "", urls.empty() ? "no url" : urls.front());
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
          forEachChildNode(*n, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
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
    for (const auto &[nestedInline, nestedScene] : child->expandedInlineScenes)
      for (const auto &[nestedGroup, original] : child->expandedInlines)
        if (original.get() == nestedInline && subtree.count(nestedGroup))
          scene.expandedInlineScenes[nestedInline] = nestedScene;
    for (const X3DNode *pending : child->pendingInlines)
      if (subtree.count(pending)) scene.pendingInlines.insert(pending);
    for (const auto &[weak, nestedResolver] : child->deferredInlineResolvers)
      if (auto n = weak.lock(); n && subtree.count(n.get()))
        scene.deferredInlineResolvers.emplace(weak, nestedResolver);
    scene.nodeBaseUrls.insert(child->nodeBaseUrls.begin(), child->nodeBaseUrls.end());
    scene.expandedInlines[geometry.get()] = ig;
    scene.expandedInlineScenes[ig.get()] = child;
    replaceInParent(*parent, ig.get(), geometry);
    if (onExpanded) onExpanded(parent, geometry);
  };

  for (auto &site : sites) expandOne(site.inl, site.parent);
  for (auto &r : rootInlines) expandOne(r, nullptr);
  for (auto &site : geometrySites) expandGeometry(site.inl, site.parent);
}

/// Wire <IMPORT inlineDEF=... importedDEF=... AS=...> statements to the named
/// Inline's exported node (§9.2 / §4.4.6 — the sanctioned cross-Inline escape
/// hatch). For each import, resolve the imported name inside the Inline's
/// expanded child scene through an explicit EXPORT (using AS when present), and
/// register the local alias in `scene.defs` so a later resolveRoutes() binds a
/// ROUTE that names it. Lenient: an Inline that was not expanded (load=FALSE,
/// unresolved url) or an imported name with no matching child node leaves the
/// alias unregistered. Call after expandInlines and before
/// (re)running resolveRoutes.
inline void wireInlineImports(Scene &scene) {
  for (const Import &imp : scene.imports) {
    if (imp.inlineDEF.empty() || imp.importedDEF.empty())
      continue;
    auto inlineIt = scene.defs.find(imp.inlineDEF);
    if (inlineIt == scene.defs.end() || !inlineIt->second)
      continue;
    auto childIt = scene.expandedInlineScenes.find(inlineIt->second.get());
    if (childIt == scene.expandedInlineScenes.end() || !childIt->second)
      continue;
    Scene &child = *childIt->second;
    auto node = inline_detail::exportedNode(child, imp.importedDEF);
    if (!node)
      continue;
    const std::string alias = imp.as.empty() ? imp.importedDEF : imp.as;
    scene.defs[alias] = node;
  }
  inline_detail::wireProtoImports(scene);
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_INLINE_EXPAND_HPP
