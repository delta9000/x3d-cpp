// Script Browser services beyond the per-script basics (ISO/IEC 19777-1
// clause 6: the Browser object and its currentScene X3DScene object). Each is
// one entry of a table both engines expose through a single native function,
// and kBrowserPrelude builds the public Browser members on top of it, so
// Duktape and QuickJS share one implementation.
#ifndef X3D_RUNTIME_SCRIPT_BROWSER_SERVICES_HPP
#define X3D_RUNTIME_SCRIPT_BROWSER_SERVICES_HPP

#include "SaiContext.hpp"
#include "x3d/core/X3DReflection.hpp"

#include <any>
#include <optional>
#include <string_view>
#include <vector>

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

/// ECMAScript (ES5.1) evaluated once per script after the Browser object
/// exists. Adds the name/version/currentSpeed properties, getWorldURL,
/// getCurrentSpeed, getCurrentFrameRate, createX3DFromURL, createVrmlFromURL,
/// loadURL, replaceWorld and currentScene.
extern const char *const kBrowserPrelude;

} // namespace x3d::runtime::browser

#endif // X3D_RUNTIME_SCRIPT_BROWSER_SERVICES_HPP
