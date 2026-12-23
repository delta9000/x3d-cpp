// x3d_scene_run: the scene-suite runner; `x3d run` is the same command.
#include "cli_args.hpp"
#include "scene_run.hpp"

int main(int argc, char **argv) {
  const std::vector<std::string> args(argv + 1, argv + argc);
  return x3d::cli::runCommand("x3d_scene_run", [&] { return x3d::scene_run::run(args); });
}
