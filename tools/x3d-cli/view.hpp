// `x3d view`: serve a scene and the browser viewer on localhost, and reload the
// page's world whenever a file beside the scene changes.
#ifndef X3D_VIEW_HPP
#define X3D_VIEW_HPP

#include <functional>
#include <string>
#include <vector>

namespace x3d::view {

/// The `x3d validate --json` report of a scene file.
using ReportFn = std::function<std::string(const std::string &path)>;

/// Runs `x3d view` with its arguments; returns the process exit code.
int run(const std::vector<std::string> &args, const ReportFn &report);

} // namespace x3d::view

#endif
