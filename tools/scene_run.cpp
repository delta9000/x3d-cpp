// Run one scene under a timed input scenario and print what a host observes:
// every cascade delivery, the watched fields that changed each tick, the
// render delta each tick, and render-feed snapshots at requested times.
// scripts/scene_suite.py writes the scenario and checks the result.
//
// `x3d run` and x3d_scene_run. kUsage below gives the command line and the
// scenario grammar.
#include "scene_run.hpp"

#include "cli_args.hpp"
#include "scene_run_detail.hpp"

#include <iostream>

namespace {

const char *const kUsage =
    "usage: x3d run <scene> <scenario>\n"
    "       x3d run --batch\n"
    "\n"
    "  Run a scene under a timed input scenario and print what a host observes,\n"
    "  as JSON: every event the cascade delivers, the watched fields that changed\n"
    "  each tick, and the render delta. --batch reads '<scene> <scenario>' pairs\n"
    "  from stdin and writes one JSON line each. Scene warnings and each Script's\n"
    "  log go to stderr, except with --batch.\n"
    "\n"
    "  Scenario lines (blank lines and #-comments are skipped):\n"
    "    fps F                      ticks per second (default 30)\n"
    "    ticks N                    number of ticks (default 61)\n"
    "    t0 T                       time of tick 0 in seconds (default 0)\n"
    "    frozen                     every tick runs at t0 (the clock never advances)\n"
    "    navigation                 install navigation (NavigationInfo.type drives it)\n"
    "    audio [voices]             render PCM and sample stereo RMS in feeds\n"
    "    dis                        connect the DIS nodes to an in-process network;\n"
    "                               each tick lists the PDUs the scene sent\n"
    "    media                      decode DDS textures and open movies, files that\n"
    "                               hold `movie SECONDS WIDTH HEIGHT CHANNELS SOUND`;\n"
    "                               each tick lists the urls fetched\n"
    "    watch Node.field           trace only these fields (default: every field)\n"
    "                               A node without a DEF is '<Type>#<index>', a part of a\n"
    "                               PROTO instance '<instance>/<name>', Inline content\n"
    "                               '<Inline>::<name>'\n"
    "    at T viewer x y z ax ay az angle    move and turn the viewer's head, relative to\n"
    "                                        the bound Viewpoint: 0 0 0 0 0 1 0 is the\n"
    "                                        Viewpoint itself, 0 0 -5 0 0 1 0 is 5 m\n"
    "                                        ahead of it. feed prints the world camera\n"
    "    at T pointer ox oy oz dx dy dz      pointer on this world ray\n"
    "    at T pointer-away                   pointer leaves the view\n"
    "    at T button 0|1\n"
    "    at T click NODE                     press and release a TouchSensor, a drag\n"
    "                                        sensor, an Anchor or a shape by name,\n"
    "                                        where the current view shows it\n"
    "    at T click X Y                      the same at a picture position, 0 0 the\n"
    "                                        top left corner and 1 1 the bottom right\n"
    "    at T key-char C down|up\n"
    "    at T key-action N down|up           ISO/IEC 19775-1 Table 21.2 value\n"
    "    at T key-modifier N down|up         1 shift, 2 control, 3 alt\n"
    "    at T key-enter\n"
    "    at T key-delete\n"
    "    at T send Node.field VALUE          post an event (XML attribute syntax)\n"
    "    at T nav-key N down|up              1 forward, 2 back, 3 left, 4 right\n"
    "    at T nav-move F R U                 held travel, each in [-1, 1]\n"
    "    at T pdu ADDRESS PORT TYPE field=n,n,...   a PDU from the network, such as\n"
    "                                        EntityState entity=1,2,3 location=4,5,6\n"
    "    at T feed                           snapshot the render feed\n"
    "    at T samples                        the 64 stereo frames each sound\n"
    "                                        destination renders and each Analyser's\n"
    "                                        latest data (needs audio)\n"
    "    at T mesh                           dump every item's mesh streams and\n"
    "                                        texture descriptors, and a skin's\n"
    "                                        streams in the current pose\n"
    "  T counts from tick 0. An action runs before the first tick at or after T.\n"
    "  A click presses in that tick and releases in the next, which sends touchTime.\n"
    "  With a NavigationInfo, `send VIEW.set_bind TRUE` moves the camera to that\n"
    "  Viewpoint over transitionTime (1 s by default); X Y are in the view of the moment.\n"
    "\n"
    "  Exit codes: 0 ok, 1 usage or scenario error, 2 parse, IO or run\n"
    "  failure. --batch exits 0 and gives each scene's code as \"status\".\n";

} // namespace

int x3d::scene_run::run(const std::vector<std::string> &args) {
  if (args.empty()) {
    std::cerr << kUsage;
    return 1;
  }
  cli::Args a(args);
  if (a.wantsHelp()) {
    std::cout << kUsage;
    return 0;
  }
  std::string scene, scenario;
  bool batch = false;
  while (a.next()) {
    if (a.flag("--batch")) batch = true;
    else a.input(scene.empty() ? scene : scenario);
  }
  if (batch) {
    if (!scene.empty()) throw cli::UsageError("--batch reads its scenes from stdin");
    return detail::runBatch();
  }
  if (scenario.empty())
    throw cli::UsageError(scene.empty() ? "missing scene file" : "missing scenario file");
  std::string result;
  const int status = detail::runRequest(scene, scenario, result, std::cerr, &std::cerr);
  if (status) return status;
  if (!(std::cout << result << std::flush)) {
    std::cerr << "error: cannot write to stdout\n";
    return 2;
  }
  return 0;
}
