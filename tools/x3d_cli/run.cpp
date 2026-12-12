#include "detail.hpp"

#include "scene_run.hpp"

namespace x3d::cli {

int cmdRun(const std::vector<std::string> &args) { return x3d::scene_run::run(args); }

} // namespace x3d::cli
