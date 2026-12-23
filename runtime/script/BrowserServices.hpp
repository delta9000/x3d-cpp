// Script Browser services beyond the per-script basics (ISO/IEC 19777-1
// clause 6: the Browser object and its currentScene X3DScene object). Each is
// one entry of a table both engines expose through a single native function,
// and kBrowserPrelude builds the public Browser members on top of it, so
// Duktape and QuickJS share one implementation.
#ifndef X3D_RUNTIME_SCRIPT_BROWSER_SERVICES_HPP
#define X3D_RUNTIME_SCRIPT_BROWSER_SERVICES_HPP

#include "CoreTypes.hpp"

#include <any>
#include <optional>
#include <string_view>
#include <vector>

namespace x3d::runtime { class SaiContext; }

namespace x3d::runtime::browser {

/// One service. `args` are the field types the engine converts the script
/// arguments to; `result`, when set, is the type of the value it returns.
struct Op {
  const char *name;
  std::vector<X3DFieldType> args;
  std::optional<X3DFieldType> result;
  std::any (*call)(SaiContext &sai, std::vector<std::any> &args);
};

/// The service named `name`, or null.
const Op *findOp(std::string_view name);

/// Every service, for an engine that converts the arguments itself (the
/// X3DRC ECMAScript host gets this table in script.load).
const std::vector<Op> &allOps();

/// Name of the native function each engine installs on Browser before it
/// evaluates kBrowserPrelude; the prelude captures and removes it.
inline constexpr const char *kNativeName = "__x3dBrowserCall";

/// Browser member kBrowserPrelude leaves the SFNode functions in (19777-1
/// 7.6.5.4: getNodeName and the rest). Each engine moves the object out of
/// script reach and reads from it the names a node has no field for.
inline constexpr const char *kNodeMethodsName = "__x3dNodeMethods";

/// Global function kBrowserPrelude defines: ScriptSystem invokes it with a
/// BrowserHooks::loadScene id once that url list has loaded or failed.
inline constexpr const char *kSceneLoadedName = "createX3DFromURL callback";

/// ISO/IEC 19777-1 6.4: an SAI error a native layer raises, by the token its
/// message carries. `object` is the exception constructor kBrowserPrelude
/// defines and `code` the X3DException constant it carries.
struct SaiError {
  const char *token;
  const char *object;
  const char *code;
};

/// The SAI error a message names, or null (the engine then throws a plain
/// TypeError). kBrowserPrelude keeps the same table for errors raised inside
/// Browser services.
inline const SaiError *saiErrorFor(std::string_view message) {
  static constexpr SaiError kErrors[] = {
      {"DISPOSED", "InvalidNodeException", "SAI_DISPOSED"},
      {"INVALID_NAME", "InvalidNodeException", "SAI_INVALID_NAME"},
      {"INVALID_NODE", "InvalidNodeException", "SAI_INVALID_NODE"},
      {"INVALID_FIELD", "InvalidFieldException", "SAI_INVALID_FIELD"},
      {"INVALID_ACCESS_TYPE", "InvalidFieldException", "SAI_INVALID_ACCESS_TYPE"},
      {"INVALID_URL", "InvalidURLException", "SAI_INVALID_URL"},
      {"INVALID_X3D", "InvalidX3DException", "SAI_INVALID_X3D"},
      {"INVALID_OPERATION_TIMING", "InvalidOperationTimingException",
       "SAI_INVALID_OPERATION_TIMING"},
      {"IMPORTED_NODE", "InvalidImportedNodeException", "SAI_IMPORTED_NODE"},
      {"NODE_IN_USE", "NodeInUseException", "SAI_NODE_IN_USE"},
      {"URL_UNAVAILABLE", "URLUnavailableException", "SAI_URL_UNAVAILABLE"},
      {"NOT_SUPPORTED", "InvalidInsufficientCapabilityException", "SAI_INSUFFICIENT_CAPABILITY"},
  };
  for (const SaiError &e : kErrors)
    if (message.find(e.token) != std::string_view::npos) return &e;
  return nullptr;
}

/// ECMAScript (ES5.1) evaluated once per script after the Browser object
/// exists. Defines X3DException and the 6.4 exception objects. Adds the
/// name/version/currentSpeed properties, getWorldURL,
/// getCurrentSpeed, getCurrentFrameRate, createX3DFromURL, createVrmlFromURL,
/// loadURL, replaceWorld, currentScene and X3DConstants.
extern const char *const kBrowserPrelude;

} // namespace x3d::runtime::browser

#endif // X3D_RUNTIME_SCRIPT_BROWSER_SERVICES_HPP
