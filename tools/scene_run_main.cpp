// x3d_scene_run: the scene-suite runner; `x3d run` is the same command.
#include "scene_run.hpp"

int main(int argc, char **argv) {
  return x3d::scene_run::run(std::vector<std::string>(argv + 1, argv + argc));
}
