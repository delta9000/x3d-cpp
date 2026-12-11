// `x3d run` and x3d_scene_run: one scene under a timed input scenario.
#ifndef X3D_SCENE_RUN_HPP
#define X3D_SCENE_RUN_HPP

#include <string>
#include <vector>

namespace x3d::scene_run {

/// Runs `<scene> <scenario>` or `--batch`; returns the process exit code.
int run(const std::vector<std::string> &args);

} // namespace x3d::scene_run

#endif
