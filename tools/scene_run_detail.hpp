#ifndef X3D_SCENE_RUN_DETAIL_HPP
#define X3D_SCENE_RUN_DETAIL_HPP

#include "RenderItem.hpp"

#include <iosfwd>
#include <set>
#include <string>

namespace x3d::runtime {
class RuntimeSession;
struct SessionOptions;
}

namespace x3d::sim {
class FieldTracer;
}

namespace x3d::scene_run::detail {

/// Runs one scene; the trace goes to `result`. A nonzero status explains itself
/// on `errors`. `notes`, when given, gets the scene's warnings and Script logs.
int runRequest(const std::string &scene, const std::string &scenario,
               std::string &result, std::ostream &errors,
               std::ostream *notes = nullptr);
int runBatch();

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
