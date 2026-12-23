#include "scene_run_detail.hpp"

#include "QuickJsBackend.hpp"
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "io/file/FileResolver.hpp"
#ifdef X3D_SCENE_RUN_HAVE_SCRIPT_HOST
#include "x3drc/script_host.hpp"

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#endif

#include <memory>

namespace x3d::scene_run::detail {

void configureScripts(runtime::SessionOptions &options) {
#ifdef X3D_SCENE_RUN_HAVE_SCRIPT_HOST
  // X3D_SCENE_RUN_SCRIPT_HOST="node .../node_host.js" runs the Scripts in
  // that ECMAScript host over the X3DRC wire instead of QuickJS (the V8
  // parity runs of the scene suite and the spec models).
  if (const char *host = std::getenv("X3D_SCENE_RUN_SCRIPT_HOST"); host && *host) {
    x3d::x3drc::ScriptHostOptions o;
    o.language = "ecmascript";
    std::istringstream words(host);
    for (std::string w; words >> w;) o.command.push_back(w);
    o.log = [](const std::string &line) { std::cerr << "note: script host: " << line << "\n"; };
    options.scripts.engines.push_back(std::make_shared<x3d::x3drc::ProxyScriptEngine>(std::move(o)));
  } else
#endif
  options.scripts.engines.push_back(
      std::make_shared<x3d::runtime::QuickJsBackend>());
  options.scripts.browserName = "x3d-scene-run";
  options.scripts.browserVersion = "4.0";
  options.scripts.resolver = x3d::runtime::io::file::makeFileResolver(options.baseUrl);
  options.scripts.sceneFactory = x3d::codec::makeStringSceneFactory();
}

} // namespace x3d::scene_run::detail
