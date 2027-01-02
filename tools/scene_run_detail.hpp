#ifndef X3D_SCENE_RUN_DETAIL_HPP
#define X3D_SCENE_RUN_DETAIL_HPP

#include "RenderItem.hpp"

#include <functional>
#include <iosfwd>
#include <optional>
#include <set>
#include <string>

namespace x3d::runtime {
class RuntimeSession;
struct SessionOptions;
}

namespace x3d::nodes {
class X3DNode;
}

namespace x3d::sim {
class FieldTracer;
}

namespace x3d::scene_run::detail {

/// The version of the scenario, the trace and the --batch exchange, which every
/// reply declares. docs/wiki/reference/scene-suite.md (Runner format version) says
/// what raises it; scripts/runner_format.py holds the same number.
inline constexpr int kFormat = 1;

/// Runs one scene; the trace goes to `result`. A nonzero status explains itself
/// on `errors`. `notes`, when given, gets the scene's warnings and Script logs.
int runRequest(const std::string &scene, const std::string &scenario,
               std::string &result, std::ostream &errors,
               std::ostream *notes = nullptr);
int runBatch();

/// What `x3d render` asks of a run: the session after the last tick.
struct RenderRun {
  std::string scene;
  std::string scenario;         ///< path; empty runs the scene without input
  std::optional<double> until;  ///< time of the last tick; else the scenario's, or 0
  std::optional<double> fps;    ///< ticks per second; else the scenario's
  int width = 0, height = 0;    ///< of the picture that `click X Y` positions are in
  std::function<void(runtime::SessionOptions &, const std::string &sceneDir)> configure;
  /// Gets the time of the last tick and a name for each node of the scene.
  std::function<int(runtime::RuntimeSession &, double,
                    const std::function<std::string(const nodes::X3DNode *)> &)> finished;
};
/// Runs without a trace and answers what `finished` returns, or a nonzero
/// status that explained itself on `errors`.
int runForRender(const RenderRun &run, std::ostream &errors);

std::string jstr(const std::string &s);
std::string num(double v);
std::string meshJson(runtime::RuntimeSession &session,
                     const std::set<runtime::extract::RenderItemId> &live,
                     const sim::FieldTracer &tracer,
                     const std::set<std::string> &defs);
std::string feedJson(runtime::RuntimeSession &session,
                     const std::set<runtime::extract::RenderItemId> &live,
                     const sim::FieldTracer &tracer,
                     const std::set<std::string> &defs);

#ifdef X3D_SIM_HAVE_SCRIPT
void configureScripts(runtime::SessionOptions &options);
#endif

} // namespace x3d::scene_run::detail

#endif
