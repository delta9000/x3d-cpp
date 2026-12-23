// Host side of the Script Browser services (ISO/IEC 19777-1 clause 6) that
// reach past one Script: the running scene, the viewer's motion, url fetches
// and requests that replace or leave the world. ScriptSystem fills one set per
// SaiContext; a SaiContext without them reports those services as unavailable.
#ifndef X3D_RUNTIME_SCRIPT_BROWSER_HOOKS_HPP
#define X3D_RUNTIME_SCRIPT_BROWSER_HOOKS_HPP

#include "ProtoDeclarations.hpp"
#include "SceneTextFactory.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime {

class DynamicFieldStore;
class Scene;
class X3DDocument;

/// A Script's Browser.loadURL or Browser.replaceWorld, handed to the host
/// after the tick that made it. The runtime never swaps a world mid-cascade:
/// the host decides what to load and builds the next session.
struct BrowserRequest {
  enum class Kind { LoadUrl, ReplaceWorld };
  Kind kind = Kind::LoadUrl;
  /// The Script that asked. Valid while the session that ticked it lives.
  const x3d::nodes::X3DNode *script = nullptr;
  /// LoadUrl: the url list in preference order and its parameter list
  /// (target=..., §9.4.1 as for Anchor).
  std::vector<std::string> url;
  std::vector<std::string> parameter;
  /// The Script's document directory; relative urls resolve against it.
  std::string baseUrl;
  /// ReplaceWorld: the new world's root nodes. They are still part of the
  /// running world (or created by the Script); build the next world from a
  /// copy (codec::documentFromNodes) so the two share no node.
  std::vector<std::shared_ptr<x3d::nodes::X3DNode>> nodes;
  /// ReplaceWorld: the store holding the nodes' author-declared fields.
  std::shared_ptr<DynamicFieldStore> authorFields;
};

struct BrowserHooks {
  /// The running scene (currentScene). Null: no scene services.
  std::function<Scene *()> scene;
  /// The running world's document: specification version, profile,
  /// components and metadata. Null: those read as empty and metadata edits throw.
  std::function<X3DDocument *()> document;
  /// The world's url (Browser.getWorldURL, X3DScene.worldURL).
  std::function<std::string()> worldUrl;
  /// Viewer speed in metres per second over the last frame.
  std::function<double()> currentSpeed;
  /// Browser.createX3DFromURL: fetch, parse and send the roots to node.field.
  std::function<void(std::vector<std::string> url,
                     std::shared_ptr<x3d::nodes::X3DNode> node, std::string field)>
      createFromUrl;
  /// createX3DFromURL without a callback: the first entry that parses. Throws
  /// URL_UNAVAILABLE when none does or the resolver has not got it yet.
  std::function<std::vector<std::shared_ptr<x3d::nodes::X3DNode>>(const std::vector<std::string> &url)>
      fetchScene;
  /// createX3DFromURL with a callback: fetch and parse on later ticks, then
  /// invoke browser::kSceneLoadedName with the id this returns.
  std::function<std::int32_t(std::vector<std::string> url)> loadScene;
  /// Make the content of a scene the Script created work in the running one
  /// (adoptFragment). Null: only its nodes are used.
  std::function<void(Scene &created)> adopt;
  /// What a text the Script creates may load, and the directory of its urls.
  std::function<SceneTextFactory::References()> references;
  /// Load the declaration's definition and make an instance of it.
  std::function<proto_declarations::Instance(const proto_declarations::Declaration &declaration)> instantiate;
  /// Browser.loadURL / replaceWorld, queued for the host.
  std::function<void(BrowserRequest)> request;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SCRIPT_BROWSER_HOOKS_HPP
