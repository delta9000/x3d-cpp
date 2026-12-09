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

// An Inline or an X3D 4.1 InlineGeometry: a node whose `url` content stands in
// its place while loaded.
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

// §9.4.2: an Inline is an X3DBoundedObject; the Group that stands in for it
// takes its visible, bboxDisplay and author bounding box (bboxCenter,
// bboxSize) so the content shows and bounds as the Inline says.
void copyBoundedFields(const X3DNode &inl, X3DNode &group);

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

/// Expand every load=TRUE Inline and X3D 4.1 InlineGeometry in `scene`, or
/// only those `select` accepts when it is set. An Inline that stands in several
/// places (USE) loads once, and the same content Group replaces it in each;
/// `onExpanded` is called once per place.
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
