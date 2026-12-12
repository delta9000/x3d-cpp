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
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {

using x3d::nodes::X3DNodeFactory;

namespace inline_detail {

// Find the source document even when nested Inline nodes are indexed in the root.
Scene &containingScene(Scene &scene, const std::shared_ptr<X3DNode> &node);
const Scene &containingScene(const Scene &scene, const std::shared_ptr<X3DNode> &node);

// Read an Inline's `url` (MFString) via reflection; empty if absent.
std::vector<std::string> readUrl(const X3DNode &inl);

// Read an Inline's `load` (SFBool); default TRUE if absent.
bool readLoad(const X3DNode &inl);

inline bool isInlineGeometry(const X3DNode *n) {
  return dynamic_cast<const x3d::nodes::InlineGeometry *>(n) != nullptr;
}

// Both node types resolve their URL list through the Inline loader.
inline bool isInlineLike(const X3DNode *n) {
  return dynamic_cast<const x3d::nodes::Inline *>(n) != nullptr || isInlineGeometry(n);
}

bool isGeometryNode(const X3DNode *n);

// The geometry an InlineGeometry takes from its loaded scene: the node named
// by the url's fragment, else the first X3DGeometryNode met depth-first from
// the scene roots.
std::shared_ptr<X3DNode> selectGeometry(Scene &child, const std::string &fragment);

// Write `value` into field `name` of `n` when the node has it.
template <class T> void setIfPresent(X3DNode &n, const char *name, T value) {
  const FieldInfo *f = findField(n, name);
  if (f && f->set) f->set(n, std::any(value));
}

// InlineGeometry.solid and .smooth on the loaded geometry. smooth applies to a
// geometry without its own Normal node: creaseAngle pi (smooth) or 0 (faceted)
// and normalPerVertex to match, where the geometry has those fields.
void applyInlineGeometryFields(const X3DNode &inlineGeometry, X3DNode &geometry);

// Build a synthetic Group whose "children" are `content`.
std::shared_ptr<X3DNode>
makeGroup(const std::vector<std::shared_ptr<X3DNode>> &content);

// Pre-resolve the child scene's own ROUTEs (against the child's defs) and append
// to dst, plus hoist any routes the child already pre-resolved (nested inlines /
// protos). All become endpoint-concrete, parent-DEF-independent.
void hoistChildRoutes(Scene &child,
                      std::vector<ResolvedProtoRoute> &dst);

// Replace `target` with `replacement` inside an MFNode/SFNode field of `parent`.
// Returns true if a slot was found and rewritten.
bool replaceInParent(X3DNode &parent, const X3DNode *target,
                     const std::shared_ptr<X3DNode> &replacement);

// Rebind after each Inline load. Concrete routes removed by unload are recreated;
// already-live routes are left alone, so repeated calls do not duplicate edges.
void wireProtoImports(Scene &scene);

/// Give a generated Inline the source document and loader of its authored URL.
void inheritInlineSource(Scene &scene, const std::shared_ptr<X3DNode> &node,
                         const std::shared_ptr<X3DNode> &source);

} // namespace inline_detail

/// The Inline loads of one expandInlines pass, including the passes nested in
/// the child documents it parses. A loader may parse a document once here and
/// give each Inline that names it an independent clone; it still answers every
/// request. The cache belongs to the outermost pass on this thread and ends
/// with it, so it never crosses passes, ticks or sessions.
class InlineLoadBatch {
public:
  struct Entry {
    std::shared_ptr<const Scene> scene; ///< null: load every use afresh
    bool metered = false;               ///< parsed inside an enclosing parse
    std::size_t bytes = 0;              ///< input bytes that parse charged
    std::size_t nodes = 0;              ///< nodes that parse charged
  };
  /// The open batch on this thread, or null outside expandInlines.
  static InlineLoadBatch *active();
  std::unordered_map<std::string, Entry> entries;
};

/// Opens a batch unless one is open; the scope that opened it closes it.
class InlineLoadBatchScope {
public:
  InlineLoadBatchScope();
  ~InlineLoadBatchScope();
  InlineLoadBatchScope(const InlineLoadBatchScope &) = delete;
  InlineLoadBatchScope &operator=(const InlineLoadBatchScope &) = delete;

private:
  std::unique_ptr<InlineLoadBatch> owned_;
};

/// An independent copy of a parsed Inline document: new nodes with the same
/// fields and DEF/USE sharing, and the same DEF table, ROUTEs, declarations,
/// warnings, URL provenance and authored-field marks. Clone nodes are charged
/// to the active parse meter. `nodes`, when set, receives how many nodes a
/// metered clone charges.
/// Requires canCloneInlineScene(source).
std::shared_ptr<Scene> cloneInlineScene(const Scene &source, std::size_t *nodes = nullptr);

/// False when the scene holds content a reader leaves outside node fields or
/// that depends on where it is loaded: PROTOs, nested Inlines, Scripts,
/// shaders, H-Anim, author fields, opaque children, events set at read time or
/// normalized units. Such a document is loaded afresh for every use.
bool canCloneInlineScene(const Scene &source);

/// Expand every load=TRUE Inline and X3D 4.1 InlineGeometry in `scene`, or
/// only those `select` accepts when it is set. An Inline that stands in several
/// places (USE) loads once. onExpanded receives (nullptr, Inline) on a mount
/// or (parent, geometry) for a replaced InlineGeometry slot.
/// Lenient: failures become warnings. A loader that throws InlinePendingError
/// leaves its node unexpanded and listed in Scene::pendingInlines, with no
/// warning; a later call loads it.
/// A synthetic Inline used for one GeoLOD tile supplies the original field and
/// node type in `requestOrigin` for diagnostics about that request.
void expandInlines(Scene &scene, const InlineResolver &resolver,
                   const std::string &baseUrl,
                   std::vector<InlineWarning> &warnings,
                   const std::function<void(X3DNode *,
                       const std::shared_ptr<X3DNode> &)> &onExpanded = {},
                   const std::function<bool(const X3DNode *)> &select = {},
                   const extract::ResourceDiagnostic *requestOrigin = nullptr);

/// Wire <IMPORT inlineDEF=... importedDEF=... AS=...> statements to the named
/// Inline's exported node (§9.2 / §4.4.6 — the sanctioned cross-Inline escape
/// hatch). For each import, resolve the imported name inside the Inline's
/// expanded child scene through an explicit EXPORT (using AS when present), and
/// register the local alias in `scene.defs` so a later resolveRoutes() binds a
/// ROUTE that names it. Lenient: an Inline that was not expanded (load=FALSE,
/// unresolved url) or an imported name with no matching child node leaves the
/// alias unregistered. Call after expandInlines and before
/// (re)running resolveRoutes.
void wireInlineImports(Scene &scene);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_INLINE_EXPAND_HPP
