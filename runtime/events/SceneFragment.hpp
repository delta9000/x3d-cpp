// SceneFragment.hpp — nodes made at run time from a parsed text or a PROTO
// declaration, joined to the running scene (ADR-0126). Shared by the session's
// live edits and the Script Browser services.
#ifndef X3D_RUNTIME_SCENE_FRAGMENT_HPP
#define X3D_RUNTIME_SCENE_FRAGMENT_HPP

#include "CoreTypes.hpp"

#include <functional>
#include <stdexcept>
#include <string>

namespace x3d::runtime {
class Scene;
class X3DExecutionContext;

/// Why a live scene edit (RuntimeSession::insertNode and its siblings) was refused.
class SceneEditError : public std::invalid_argument {
public:
  enum class Kind {
    UnknownField,  ///< the node has no field of that name
    NotNodeField,  ///< the field holds no nodes
    NotWritable,   ///< the field cannot be written (outputOnly, StaticGroup)
    NoNode,        ///< no node at that index, or the named node is not where the edit says
    Ambiguous,     ///< the node stands in several places and the edit names none
    Occupied,      ///< an SFNode field already holds a node
    Contains,      ///< the child is the parent or one of its ancestors
    Refused,       ///< the scene's rules refuse the node there
    NotRouteable,  ///< a ROUTE source is not an output or its sink not an input
    TypeMismatch,  ///< ROUTE endpoint types differ
    NoRoute,       ///< no such ROUTE to remove
    TooManyRoots,  ///< created text has more root nodes than the caller takes
  };
  SceneEditError(Kind kind, const std::string &what)
      : std::invalid_argument(what), kind(kind) {}
  Kind kind;
  std::size_t edit = 0; ///< which edit of RuntimeSession::editScene was refused
};

/// The owner of a node, or null when it has none to report.
using NodeOwnerOf = std::function<SFNode(const X3DNode *)>;

/// Bind a ROUTE with the rules of a document ROUTE; throws SceneEditError.
/// `ownerOf` names the owner of each physical endpoint, so a ROUTE to a node
/// outside the scene goes when the node does.
void bindRoute(X3DExecutionContext &ctx, X3DNode &from, const std::string &fromField, X3DNode &to,
               const std::string &toField, const NodeOwnerOf &ownerOf);

/// The checks of bindRoute without the ROUTE.
void checkRoute(X3DExecutionContext &ctx, X3DNode &from, const std::string &fromField, X3DNode &to,
                const std::string &toField);

/// Make what `fragment` holds beside its nodes work in `scene`: author fields,
/// PROTO interfaces, url bases, and the ROUTEs of the text and of its PROTO
/// bodies. A ROUTE to an IMPORTed node binds when its Inline has loaded; an
/// instance whose EXTERNPROTO is pending resumes after it is placed. The nodes
/// stay outside the scene; a PROTO body's peers wait in
/// Scene::pendingProtoPeers. Empties those tables of `fragment`.
void adoptFragment(X3DExecutionContext &ctx, Scene &scene, Scene &fragment);

/// Follow the PROTO instances that joined or left the scene since the last call:
/// their peers start, or stop and wait in Scene::pendingProtoPeers for the
/// instance to come back. The peers of a destroyed instance are dropped.
void syncProtoPeers(X3DExecutionContext &ctx, Scene &scene);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SCENE_FRAGMENT_HPP
