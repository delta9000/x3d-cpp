// x3d render — a picture of a scene, at a time and from a viewpoint.
#include "../cli_args.hpp"
#include "../cli_report.hpp"
#include "detail.hpp"
#include "../scene_run_detail.hpp"

#include "Picture.hpp"
#include "RuntimeSession.hpp"
#include "SessionView.hpp"

#include <array>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace x3d::cli {
namespace {

constexpr int kMaxSide = 8192;

const char *const kUsage =
    "usage: x3d render <scene> -o <file.png> [options]\n"
    "\n"
    "  Draw one picture of a scene as a PNG, with its animation, Scripts and\n"
    "  physics run to the time asked for. Says how many shapes are in view, and\n"
    "  why when the picture is empty.\n"
    "\n"
    "  -o, --output FILE       the picture; - writes it to stdout\n"
    "      --viewpoint NAME    look from this Viewpoint: its DEF, its description or\n"
    "                          its number, counted from 1 (default: the bound one)\n"
    "      --from \"X Y Z\"      look from this point of the world, with --to\n"
    "      --to \"X Y Z\"        look at this point (default 0 0 0)\n"
    "      --frame NODE        back away until the node with this DEF fills the view\n"
    "      --fit               back away until the whole scene fills the view\n"
    "      --time S            seconds after the scene starts (default 0)\n"
    "      --scenario FILE     input to play until then, as `x3d run` takes it;\n"
    "                          without --time, to the end of the scenario\n"
    "      --fps N             ticks per second on the way (default 30)\n"
    "      --size WxH          pixels (default 640x480, at most 8192 a side)\n"
    "      --samples 1|4       samples per pixel (default 4)\n"
    "\n"
    "  A scene that binds no Viewpoint is seen from the default one, 0 0 10. Textures,\n"
    "  Inlines and Script files are read from the scene's directory.\n"
    "\n"
    "  Exit codes: 0 drawn, 1 usage or scenario error, 2 parse, IO or run failure,\n"
    "  3 the picture is empty (it is still written).\n";

core::SFVec3f parsePoint(const std::string &option, const std::string &text) {
  std::istringstream in(text);
  std::array<float, 3> v{};
  std::string word;
  for (float &x : v) {
    if (!(in >> word)) throw UsageError(option + " takes three numbers, not '" + text + "'");
    x = static_cast<float>(parseNumber(option, word));
  }
  if (in >> word) throw UsageError(option + " takes three numbers, not '" + text + "'");
  return {v[0], v[1], v[2]};
}

void parseSize(const std::string &text, int &width, int &height) {
  const auto x = text.find('x');
  if (x == std::string::npos) throw UsageError("--size takes WIDTHxHEIGHT, not '" + text + "'");
  width = parseInteger("--size", text.substr(0, x), 1, kMaxSide);
  height = parseInteger("--size", text.substr(x + 1), 1, kMaxSide);
}

std::string number(double v) {
  char text[32];
  std::snprintf(text, sizeof text, "%.4g", v);
  return text;
}

/// A share as a percentage that is 0 only for nothing.
std::string percent(double share) {
  char text[32];
  if (share > 0 && share < 0.001) return "under 0.1";
  std::snprintf(text, sizeof text, "%.1f", share * 100);
  return text;
}

} // namespace

int cmdRender(const std::vector<std::string> &args) {
  if (args.empty()) {
    std::cerr << kUsage;
    return 1;
  }
  Args a(args);
  if (a.wantsHelp()) {
    std::cout << kUsage;
    return 0;
  }
  scene_run::detail::RenderRun run;
  cpuraster::PictureOptions size;
  std::string output, viewpoint, frame;
  std::optional<core::SFVec3f> from, to;
  bool fit = false;
  while (a.next()) {
    std::string v;
    if (a.value("-o", v) || a.value("--output", v)) {
      if (!output.empty()) throw UsageError("more than one output path: " + v);
      output = v;
    } else if (a.value("--viewpoint", viewpoint) || a.value("--frame", frame) ||
               a.value("--scenario", run.scenario)) {
    } else if (a.flag("--fit")) {
      fit = true;
    } else if (a.value("--from", v)) {
      from = parsePoint("--from", v);
    } else if (a.value("--to", v)) {
      to = parsePoint("--to", v);
    } else if (a.value("--time", v)) {
      run.until = parseNumber("--time", v);
      if (*run.until < 0) throw UsageError("--time counts from the start of the scene, not '" + v + "'");
    } else if (a.value("--fps", v)) {
      run.fps = parseNumber("--fps", v);
      if (!(*run.fps >= 0.001 && *run.fps <= 1000)) throw UsageError("--fps takes 0.001 to 1000, not '" + v + "'");
    } else if (a.value("--size", v)) {
      parseSize(v, size.width, size.height);
    } else if (a.value("--samples", v)) {
      size.samples = parseInteger("--samples", v, 1, 4);
      if (size.samples != 1 && size.samples != 4) throw UsageError("--samples takes 1 or 4, not '" + v + "'");
    } else {
      a.input(run.scene);
    }
  }
  if (run.scene.empty()) throw UsageError("missing scene file");
  if (output.empty()) throw UsageError("missing -o FILE.png");
  if (to && !from) throw UsageError("--to needs --from");
  if (!viewpoint.empty() + !frame.empty() + from.has_value() + fit > 1)
    throw UsageError("give one of --viewpoint, --frame, --fit and --from");

  cpuraster::PictureMaker maker;
  run.width = size.width;
  run.height = size.height;
  run.configure = [&](runtime::SessionOptions &options, const std::string &sceneDir) {
    maker.configure(options, sceneDir);
  };
  run.finished = [&](runtime::RuntimeSession &session, double time, const auto &) {
    runtime::ViewRequest request;
    std::string where;
    runtime::SessionView view;
    try {
      if (!viewpoint.empty()) request.viewpoint = runtime::findViewpoint(session, viewpoint);
      if (from) request.eye = runtime::ViewRequest::Eye{*from, to.value_or(core::SFVec3f{0, 0, 0})};
      const auto framed = frame.empty() ? nullptr : session.scene().resolve(frame);
      if (!frame.empty() && !framed) throw std::invalid_argument("--frame names no DEF: " + frame);
      request.frame = framed.get();
      request.whole = fit;
      view = runtime::sessionView(session, request);
    } catch (const std::invalid_argument &e) {
      std::cerr << "error: " << printable(e.what()) << "\n";
      return 1;
    }
    if (view.viewpoint) {
      const auto &def = view.viewpoint->getDEF();
      where = "from Viewpoint " + (def.empty() ? "without a DEF" : printable(def));
      for (const auto &vp : session.context().viewpoints())
        if (vp.node == view.viewpoint && !vp.description.empty())
          where += " '" + printable(vp.description) + "'";
    } else if (from) {
      where = "from the point given";
    } else if (!frame.empty()) {
      where = "framing " + printable(frame);
    } else {
      where = fit ? "framing the whole scene" : "from where the viewer is, with no Viewpoint bound";
    }

    const auto picture = maker.draw(session, view, size);
    for (const auto &url : maker.takeMissingTextures())
      std::cerr << "warning: texture not loaded: " << printable(url.substr(0, 200)) << "\n";
    if (picture.truncated) std::cerr << "warning: the scene is too large to draw whole; the picture lacks a part\n";
    const std::string png = picture.png();
    if (png.empty()) {
      std::cerr << "error: cannot encode the picture\n";
      return 2;
    }
    if (output == "-") {
      std::cout << png << std::flush;
      if (!std::cout) {
        std::cerr << "error: cannot write to stdout\n";
        return 2;
      }
    } else {
      std::ofstream out(output, std::ios::binary);
      if (!(out << png << std::flush)) {
        std::cerr << "error: cannot write '" << output << "'\n";
        return 2;
      }
    }
    auto &report = output == "-" ? std::cerr : std::cout;
    report << (output == "-" ? std::string("picture") : output) << ": " << picture.width << "x"
           << picture.height << " at " << number(time) << " s, " << where << "; " << picture.inView
           << " of " << picture.shapes << (picture.shapes == 1 ? " shape" : " shapes") << " in view, covering "
           << percent(picture.coverage) << "% of the picture\n";
    for (const auto &reason : picture.reasons) std::cerr << "empty picture: " << reason << "\n";
    return picture.empty() ? 3 : 0;
  };
  return scene_run::detail::runForRender(run, std::cerr);
}

} // namespace x3d::cli
