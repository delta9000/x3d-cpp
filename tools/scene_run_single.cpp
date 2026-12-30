#include "scene_run_detail.hpp"
#include "scene_run_dis.hpp"
#include "scene_run_media.hpp"

#include "cli_report.hpp"

#include "x3d/import.hpp"
#include "x3d/session.hpp"
#include "x3d/nodes/Analyser.hpp"
#include "x3d/nodes/Script.hpp"

#include "BuiltinDspBackend.hpp"
#include "FieldValueIO.hpp"
#include "FromChars.hpp"
#include "NavigationSystem.hpp"
#include "SessionView.hpp"
#include "SoundSystem.hpp"
#include "WavDecoder.hpp"
#include "io/file/FileResolver.hpp"
#include "sim_tracer.hpp"
#ifdef X3D_HAVE_PHYSICS
#include "JoltBackend.hpp"
#endif
#ifdef X3D_HAVE_MPG123
#include "Mpg123AudioDecoder.hpp"
#endif

#include <algorithm>
#include <any>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;
using namespace x3d::core;
using x3d::nodes::X3DNode;
namespace extract = x3d::runtime::extract;

namespace x3d::scene_run::detail {
namespace {

struct Action {
  double t = 0;
  std::vector<std::string> words; // verb and arguments
  std::string rest;               // text after "send Node.field "
  int line = 0;
};

struct Scenario {
  double fps = 30;
  long ticks = 61;
  double t0 = 0;
  double last = 0; // time of the last tick, from tick 0
  bool frozen = false;
  bool navigation = false;
  bool audio = false;
  bool dis = false;
  bool media = false;
  std::optional<std::size_t> audioVoices;
  std::vector<std::string> watch;
  std::vector<Action> actions;
};

struct ScenarioError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

[[noreturn]] void scenarioError(int line, const std::string &what) {
  throw ScenarioError("error: scenario line " + std::to_string(line) + ": " + what);
}

/// The next word as a finite number, or NaN when it does not start with one.
/// Stream extraction would swallow the 'x' of "2x" on macOS.
double readNumber(std::istream &words, int line, const std::string &verb) {
  std::string word;
  words >> word;
  const char *begin = word.data(), *end = begin + word.size();
  if (word.starts_with('+') && !word.starts_with("+-")) ++begin;
  double value = 0;
  const auto [rest, error] = x3d::codec::fromChars(begin, end, value);
  if (error != std::errc{} || !std::isfinite(value)) return std::numeric_limits<double>::quiet_NaN();
  if (rest != end) scenarioError(line, "unexpected '" + std::string(rest, end) + "' after " + verb);
  return value;
}

Scenario readScenario(const std::string &path) {
  std::ifstream in(path);
  // libc++ opens a directory and reads it as an empty file.
  if (std::error_code ec; !in || std::filesystem::is_directory(path, ec))
    throw ScenarioError("error: cannot read scenario '" + path + "'");
  Scenario sc;
  std::string text;
  for (int line = 1; std::getline(in, text); ++line) {
    std::istringstream ls(text);
    std::string verb;
    if (!(ls >> verb) || verb[0] == '#') continue;
    try {
      if (verb == "fps") {
        sc.fps = readNumber(ls, line, verb);
        // 1/fps must be finite too: a subnormal fps makes every tick time inf.
        if (!(sc.fps > 0) || !std::isfinite(1.0 / sc.fps))
          scenarioError(line, "fps must be a finite number > 0");
      } else if (verb == "ticks") {
        ls >> sc.ticks;
        if (!ls || sc.ticks < 0) scenarioError(line, "ticks must be a whole number >= 0");
      } else if (verb == "t0") {
        sc.t0 = readNumber(ls, line, verb);
        if (!std::isfinite(sc.t0)) scenarioError(line, "t0 must be a finite number");
      } else if (verb == "frozen") {
        sc.frozen = true;
      } else if (verb == "navigation") {
        sc.navigation = true;
      } else if (verb == "dis") {
        sc.dis = true;
      } else if (verb == "media") {
        sc.media = true;
      } else if (verb == "audio") {
        sc.audio = true;
        std::string limit;
        if (ls >> limit) {
          std::size_t count = 0;
          const char *end = limit.data() + limit.size();
          const auto [rest, error] = std::from_chars(limit.data(), end, count);
          if (error != std::errc{} || rest != end)
            scenarioError(line, "audio takes a whole number of voices, not '" + limit + "'");
          sc.audioVoices = count;
        }
      } else if (verb == "watch") {
        std::string spec;
        ls >> spec;
        if (spec.find('.') == std::string::npos)
          scenarioError(line, "watch needs Node.field");
        sc.watch.push_back(spec);
      } else if (verb == "at") {
        Action a;
        a.line = line;
        a.t = readNumber(ls, line, verb);
        if (!std::isfinite(a.t)) scenarioError(line, "at needs a finite time");
        std::string word;
        while (ls >> word) {
          a.words.push_back(word);
          if (a.words.size() == 2 && a.words[0] == "send") {
            std::getline(ls, a.rest);
            const auto first = a.rest.find_first_not_of(" \t");
            a.rest = first == std::string::npos ? "" : a.rest.substr(first);
            break;
          }
        }
        if (a.words.empty()) scenarioError(line, "at needs an action");
        sc.actions.push_back(std::move(a));
      } else {
        scenarioError(line, "unknown directive '" + verb + "'");
      }
      if (std::string extra; verb != "at" && (ls.clear(), ls >> extra))
        scenarioError(line, "unexpected '" + extra + "' after " + verb);
    } catch (const ScenarioError &) {
      throw;
    } catch (const std::exception &e) {
      scenarioError(line, e.what());
    }
  }
  if (in.bad()) throw ScenarioError("error: cannot read scenario '" + path + "'");
  // Every tick time t0 + k/fps must be finite, so the trace stays valid JSON.
  const double last = sc.t0 + static_cast<double>(sc.ticks > 0 ? sc.ticks - 1 : 0) / sc.fps;
  if (!std::isfinite(last))
    throw ScenarioError("error: scenario: the last tick time is not finite");
  sc.last = static_cast<double>(sc.ticks > 0 ? sc.ticks - 1 : 0) / sc.fps;
  std::stable_sort(sc.actions.begin(), sc.actions.end(),
                   [](const Action &a, const Action &b) { return a.t < b.t; });
  return sc;
}

bool onOff(const Action &a, std::size_t index, const char *expected = "down|up") {
  if (a.words[index] == "down" || a.words[index] == "1") return true;
  if (a.words[index] == "up" || a.words[index] == "0") return false;
  scenarioError(a.line, a.words[0] + " needs " + expected + ", not '" + a.words[index] + "'");
}

void needWords(const Action &a, std::size_t count, const char *what) {
  if (a.words.size() != count + 1) scenarioError(a.line, a.words[0] + " " + what);
}

int integer(const Action &a, std::size_t index) {
  std::size_t used = 0;
  int v = 0;
  try {
    v = std::stoi(a.words[index], &used);
  } catch (const std::exception &) {
    used = 0;
  }
  if (used == 0 || used != a.words[index].size())
    scenarioError(a.line, "not an integer: '" + a.words[index] + "'");
  return v;
}

std::vector<float> numbers(const Action &a, std::size_t count) {
  needWords(a, count, ("needs " + std::to_string(count) + " numbers").c_str());
  std::vector<float> out;
  for (std::size_t i = 1; i <= count; ++i) {
    float v = 0;
    std::size_t used = 0;
    try {
      v = std::stof(a.words[i], &used);
    } catch (const std::exception &) {
      used = 0;
    }
    if (used == 0 || used != a.words[i].size()) {
      scenarioError(a.line, "not a number: '" + a.words[i] + "'");
    }
    if (!std::isfinite(v)) scenarioError(a.line, "not a finite number: '" + a.words[i] + "'");
    out.push_back(v);
  }
  return out;
}

/** The sound system of a run, which knows its Analysers and the node behind each destination. */
class NamedSoundSystem : public x3d::runtime::SoundSystem {
public:
  using SoundSystem::SoundSystem;
  void attach(X3DNode *node, x3d::runtime::X3DExecutionContext &ctx) override {
    const auto before = destinationCount();
    SoundSystem::attach(node, ctx);
    if (destinationCount() > before) nodes_.push_back(node);
    if (auto *analyser = dynamic_cast<x3d::nodes::Analyser *>(node)) analysers_.push_back(analyser);
  }
  void detach(X3DNode *node, x3d::runtime::X3DExecutionContext &ctx) override {
    SoundSystem::detach(node, ctx);
    std::erase(nodes_, node);
    std::erase(analysers_, node);
  }
  const X3DNode *destinationNode(std::size_t index) const {
    return index < nodes_.size() ? nodes_[index] : nullptr;
  }
  const std::vector<x3d::nodes::Analyser *> &analysers() const { return analysers_; }

private:
  std::vector<const X3DNode *> nodes_;
  std::vector<x3d::nodes::Analyser *> analysers_;
};

/** One rendered stereo block as a feed item: the samples of each side. */
std::string samplesJson(const std::string &name, const std::vector<float> &block,
                        const std::string &device, const std::vector<std::string> &stream = {}) {
  std::string out = jstr(name) + ": {\"device\": " + jstr(device) + ", \"stream\": [";
  for (std::size_t i = 0; i < stream.size(); ++i) out += (i ? ", " : "") + jstr(stream[i]);
  out += "], ";
  for (std::size_t side = 0; side < 2; ++side) {
    out += side ? ", \"right\": [" : "\"left\": [";
    for (std::size_t i = side; i < block.size(); i += 2)
      out += (i > 1 ? ", " : "") + num(block[i]);
    out += "]";
  }
  return out + "}";
}

/** An Analyser's latest snapshot as a feed item. A bin of silence is null. */
std::string analysisJson(const std::string &name, const x3d::runtime::AnalyserData &data) {
  const auto list = [](const char *key, const auto &values) {
    std::string out = jstr(key) + ": [";
    for (std::size_t i = 0; i < values.size(); ++i) out += (i ? ", " : "") + num(values[i]);
    return out + "]";
  };
  return jstr(name) + ": {" + list("timeDomain", data.floatTimeDomainData) + ", " +
         list("byteTimeDomain", data.byteTimeDomainData) + ", " +
         list("frequency", data.floatFrequencyData) + ", " +
         list("byteFrequency", data.byteFrequencyData) + "}";
}

/** The scenario of a render run: its input, to the time that was asked for. */
Scenario scenarioFor(const RenderRun &run) {
  Scenario sc;
  sc.ticks = 1;
  if (!run.scenario.empty()) sc = readScenario(run.scenario);
  if (run.fps) sc.fps = *run.fps;
  if (run.until) sc.last = *run.until;
  const double count = std::ceil(sc.last * sc.fps - 1e-6);
  constexpr double kMaxTicks = 1e7;
  if (!(count < kMaxTicks))
    throw ScenarioError("error: " + num(sc.last) + " s at " + num(sc.fps) + " ticks per second is more than 10 million ticks");
  sc.ticks = static_cast<long>(count) + 1;
  const auto late = [&](const Action &a) { return a.t > sc.last + 1e-9; };
  if (run.until) std::erase_if(sc.actions, late);
  else if (const auto it = std::ranges::find_if(sc.actions, late); it != sc.actions.end())
    scenarioError(it->line, "action is after the last tick; give --time or a longer ticks");
  return sc;
}

int runScene(const std::string &scenePath, const Scenario &sc, const RenderRun *render,
             std::string &out, std::ostream &errors, std::ostream *notes) {
  cli::requireFile(scenePath);

  std::shared_ptr<NamedSoundSystem> sound;
  std::vector<x3d::runtime::BrowserRequest> requests; // loadURL and replaceWorld calls of a tick
  std::vector<x3d::runtime::AnchorActivation> links;  // a tick's Anchor clicks on another document
  std::shared_ptr<ScenarioDis> dis;
  std::shared_ptr<ScenarioMedia> media;
  std::unique_ptr<sdk::RuntimeSession> session;
  std::size_t scripts = 0;
  bool scriptEngine = false, physics = false;
  const char *step = "failed to parse";
  try {
    sdk::SessionOptions options;
    options.interaction.pointingSensors = true;
    options.interaction.anchors = true;
    options.anchorActivationHandler = [&links](const x3d::runtime::AnchorActivation &link) {
      links.push_back(link);
    };
    options.interaction.navigation = sc.navigation;
    // Deferred Inline loads and LoadSensor read local files beside the scene.
    {
      const auto slash = scenePath.find_last_of("/\\");
      options.baseUrl = slash == std::string::npos ? "." : scenePath.substr(0, slash);
      options.inlineResolver = sdk::meshInlineResolver();
      options.assetResolver = x3d::runtime::io::file::makeFileResolver(options.baseUrl);
    }
    if (render) render->configure(options, options.baseUrl);
    if (sc.media) {
      media = std::make_shared<ScenarioMedia>(options.assetResolver);
      options.assetResolver = media->assets();
      options.textureResolver = media->textures();
      options.inlineResolver = media->inlines(std::move(options.inlineResolver));
    }
#ifdef X3D_HAVE_PHYSICS
    options.physics.backend = std::make_shared<x3d::runtime::JoltBackend>();
#endif
#ifdef X3D_SIM_HAVE_SCRIPT
    configureScripts(options);
    options.scripts.browserHandler = [&requests](x3d::runtime::BrowserRequest r) {
      requests.push_back(std::move(r));
    };
#endif
    if (sc.dis) options.disNetwork = dis = std::make_shared<ScenarioDis>();
    if (sc.audio) {
      sound = std::make_shared<NamedSoundSystem>(
          std::make_shared<x3d::runtime::BuiltinDspBackend>());
      sound->setAssetResolver(options.assetResolver);
      sound->setAudioDecoder(x3d::runtime::firstAudioDecoderOf({
          x3d::runtime::io::wav::makeWavDecoder(),
#ifdef X3D_HAVE_MPG123
          x3d::runtime::io::mpg123::makeMpg123AudioDecoder(),
#endif
      }));
      sound->setAudioInputOpener(openConstantInput);
      if (sc.audioVoices) sound->setMaxVoices(*sc.audioVoices);
      options.systems.push_back(sound);
    }
    auto document = x3d::codec::parseFile(scenePath, "", {}, x3d::codec::localFileProtoResolver,
                                          options.inlineResolver);
    step = "cannot run";
    if (notes) {
      cli::printWarnings(document, *notes);
      cli::printRouteWarnings(document.scene, *notes);
    }
    session = sdk::RuntimeSession::create(std::move(document), std::move(options));
#ifdef X3D_SIM_HAVE_SCRIPT
    scriptEngine = true;
    sdk::forEachNode(session->scene(), [&](x3d::nodes::X3DNode *n) {
      if (dynamic_cast<const x3d::nodes::Script *>(n))
        ++scripts;
    });
#endif
#ifdef X3D_HAVE_PHYSICS
    physics = true;
#endif
  } catch (const std::exception &e) {
    errors << "error: " << step << " '" << scenePath << "': " << cli::printable(e.what()) << "\n";
    return 2;
  }

  auto &ctx = session->context();
  if (render) ctx.setSurface({render->width, render->height});
  const auto &scene = session->document().scene;
  std::set<std::string> defs;
  for (const auto &[name, node] : scene.defs)
    if (node) defs.insert(name);

  x3d::sim::FieldTracer tracer(scene, sc.watch, &ctx.authorFields());
  tracer.traceNodeFields(true);
  for (const auto &spec : sc.watch) {
    const std::string node = spec.substr(0, spec.rfind('.'));
    if (!tracer.nodeNamed(node)) {
      errors << "error: scenario: watch names no node: " << spec << "\n";
      return 1;
    }
  }

  cli::ScriptLogs scriptLogs(
      notes ? session->scripts().get() : nullptr,
      [&](auto &&visit) { sdk::forEachNode(session->scene(), visit); },
      [&](const X3DNode *n) { return tracer.nameOf(n); });
  if (notes) scriptLogs.print("load", *notes);

  // Every admitted delivery this tick, in order: "Node.field" and its value.
  std::vector<std::pair<std::string, std::string>> events;
  // Events whose payload formats as nothing (an enumeration posted as its C++
  // type). Each takes the value the field changed to in the tick, if it did.
  std::set<std::string> unformatted;
  // A system that re-posts an output during the tick's quiescence loop is one
  // event; a second arrival at an inputOnly field (fan-in) is a second event.
  if (!render) ctx.addDeliveryTap([&](const x3d::runtime::FieldAddress &addr, const std::any &value,
                         bool first) {
    if (!addr.node) return;
    std::string name = tracer.nameOf(addr.node);
    if (name.empty()) name = addr.node->nodeTypeName() + "#?";
    std::string text;
    bool inputOnly = false;
    for (const auto &info : x3d::runtime::effectiveFields(*addr.node, ctx.authorFields()))
      if (info.x3dName == addr.field) {
        inputOnly = info.access == AccessType::InputOnly;
        if (const auto *token = std::any_cast<std::string>(&value)) {
          text = *token;
        } else {
          try {
            text = x3d::codec::formatValue(info.type, value);
          } catch (const std::exception &) {
          }
        }
        if (text.empty()) unformatted.insert(name + "." + addr.field);
        else unformatted.erase(name + "." + addr.field);
        break;
      }
    const std::string key = name + "." + addr.field;
    if (first || inputOnly) {
      events.emplace_back(key, std::move(text));
    } else {
      // A re-post in the same timestamp stays one event; its value is the last.
      for (auto it = events.rbegin(); it != events.rend(); ++it)
        if (it->first == key) {
          it->second = std::move(text);
          break;
        }
    }
  });

  const std::function<std::string(const X3DNode *)> nameOf = [&](const X3DNode *n) {
    std::string name = n ? tracer.nameOf(n) : std::string();
    return name.empty() && n ? "a " + n->nodeTypeName() : name;
  };
  auto apply = [&](const Action &a) {
    const std::string &verb = a.words[0];
    if (verb == "viewer") {
      const auto v = numbers(a, 7);
      ctx.setHeadPose({v[0], v[1], v[2]}, SFRotation{v[3], v[4], v[5], v[6]});
    } else if (verb == "pointer") {
      const auto v = numbers(a, 6);
      ctx.setPointerPresent(true);
      ctx.setPointer(x3d::runtime::Ray{{v[0], v[1], v[2]}, {v[3], v[4], v[5]}});
    } else if (verb == "pointer-away") {
      needWords(a, 0, "takes no arguments");
      ctx.setPointerPresent(false);
    } else if (verb == "button") {
      needWords(a, 1, "needs 0|1");
      ctx.setPointerButton(onOff(a, 1, "0|1"));
    } else if (verb == "click") {
      if (a.words.size() != 2 && a.words.size() != 3)
        scenarioError(a.line, "click needs a node name, or X Y with both from 0 to 1");
      const auto &surface = ctx.surface();
      const auto view = x3d::runtime::sessionView(*session);
      x3d::runtime::PointerAim aim;
      std::string what = a.words[1];
      if (a.words.size() == 3) {
        const auto at = numbers(a, 2);
        if (at[0] < 0 || at[0] > 1 || at[1] < 0 || at[1] > 1)
          scenarioError(a.line, "click X Y takes parts of the picture's width and height, from 0 to 1");
        what += " " + a.words[2];
        aim = x3d::runtime::aimAtPoint(*session, view, at[0], at[1], surface.width, surface.height);
      } else {
        const auto *node = tracer.nodeNamed(what);
        if (!node) scenarioError(a.line, "click names no node: " + what);
        aim = x3d::runtime::aimAtNode(*session, view, node, surface.width, surface.height);
        if (aim.problem != x3d::runtime::PointerAim::Problem::None)
          scenarioError(a.line, "click: " + x3d::runtime::describeProblem(aim, what, nameOf));
      }
      if (notes) {
        std::string met;
        for (const auto *sensor : aim.targets.sensors) met += (met.empty() ? "" : ", ") + nameOf(sensor);
        if (aim.targets.anchor) met += (met.empty() ? "" : ", ") + nameOf(aim.targets.anchor);
        if (met.empty())
          met = aim.pick.hit ? nameOf(aim.pick.path.back()) + ", which reacts to no press" : "nothing";
        char at[48];
        std::snprintf(at, sizeof at, "%.3f %.3f", static_cast<double>(aim.bearing.x),
                      static_cast<double>(aim.bearing.y));
        *notes << "click " << cli::printable(what) << " at " << at << ": " << cli::printable(met) << "\n";
      }
      x3d::runtime::setPointer(ctx, aim.bearing);
      // One change of the button reaches the sensors in each tick.
      ctx.setPointerButton(true);
      ctx.setPointerButton(false);
    } else if (verb == "key-char") {
      needWords(a, 2, "needs C down|up");
      ctx.keys().pushCharacter(a.words[1] == "SPACE" ? " " : a.words[1], onOff(a, 2));
    } else if (verb == "key-action") {
      needWords(a, 2, "needs N down|up");
      ctx.keys().pushActionKey(integer(a, 1), onOff(a, 2));
    } else if (verb == "key-modifier") {
      needWords(a, 2, "needs N down|up");
      ctx.keys().pushModifierKey(integer(a, 1), onOff(a, 2));
    } else if (verb == "key-enter") {
      needWords(a, 0, "takes no arguments");
      ctx.keys().pushTerminator();
    } else if (verb == "key-delete") {
      needWords(a, 0, "takes no arguments");
      ctx.keys().pushDeletion();
    } else if (verb == "nav-key" || verb == "nav-move") {
      if (!session->navigation()) scenarioError(a.line, verb + " needs the navigation directive");
      if (verb == "nav-key") {
        needWords(a, 2, "needs N down|up");
        ctx.keys().setKey(integer(a, 1), onOff(a, 2));
      } else {
        const auto v = numbers(a, 3);
        session->navigation()->setMove(static_cast<float>(v[0]), static_cast<float>(v[1]),
                                       static_cast<float>(v[2]));
      }
    } else if (verb == "send") {
      const std::string &spec = a.words.size() > 1 ? a.words[1] : std::string();
      const auto dot = spec.rfind('.'); // a node name can hold one
      if (dot == std::string::npos) scenarioError(a.line, "send needs Node.field VALUE");
      auto *node = const_cast<X3DNode *>(tracer.nodeNamed(spec.substr(0, dot)));
      if (!node) scenarioError(a.line, "send names no node: " + spec);
      std::string field = spec.substr(dot + 1);
      const X3DFieldType *type = nullptr;
      const auto fields = x3d::runtime::effectiveFields(*node, ctx.authorFields());
      // The declared name, or an inputOutput field's set_ / _changed alias
      // (§4.4.2.2). An initializeOnly field takes no event.
      field = x3d::runtime::resolveFieldAlias(fields, field);
      for (const auto &info : fields) {
        if (info.x3dName != field) continue;
        if (info.access == AccessType::InitializeOnly)
          scenarioError(a.line, "send to an initializeOnly field: " + spec);
        type = &info.type;
        break;
      }
      if (!type) scenarioError(a.line, "send names no field: " + spec);
      // An enumerated field takes its token string.
      std::any value;
      if (*type == X3DFieldType::SFEnum || *type == X3DFieldType::MFEnum) {
        value = x3d::codec::stripEnumQuotes(a.rest);
      } else if (*type == X3DFieldType::SFNode || *type == X3DFieldType::MFNode) {
        // A node value is written as DEF names; NULL is the empty SFNode.
        std::vector<std::shared_ptr<X3DNode>> nodes;
        std::istringstream names(a.rest);
        for (std::string name; names >> name;) {
          if (name == "NULL") continue;
          const auto def = scene.defs.find(name);
          if (def == scene.defs.end() || !def->second)
            scenarioError(a.line, "send names no DEF: " + name);
          nodes.push_back(def->second);
        }
        if (*type == X3DFieldType::MFNode) {
          value = std::move(nodes);
        } else {
          if (nodes.size() > 1) scenarioError(a.line, "an SFNode takes one DEF name: " + spec);
          value = nodes.empty() ? std::shared_ptr<X3DNode>() : nodes.front();
        }
      } else {
        // parseValue repairs a malformed value: `maybe` would be sent as FALSE.
        if (const auto problem = x3d::codec::checkValueSyntax(*type, a.rest))
          scenarioError(a.line, "send " + spec + ": " + *problem);
        value = x3d::codec::parseValue(*type, a.rest);
      }
      if (ctx.postEvent(node, field, std::move(value)) != sdk::FieldWriteResult::Ok)
        scenarioError(a.line, "send was refused: " + spec);
    } else if (verb == "pdu") {
      if (!dis) scenarioError(a.line, "pdu needs the dis directive");
      try {
        dis->inject({a.words.begin() + 1, a.words.end()});
      } catch (const std::exception &e) {
        scenarioError(a.line, e.what());
      }
    } else if (verb == "samples") {
      needWords(a, 0, "takes no arguments");
      if (!sound) scenarioError(a.line, "samples needs the audio directive");
    } else if (verb == "feed" || verb == "mesh") {
      needWords(a, 0, "takes no arguments");
    } else {
      scenarioError(a.line, "unknown action '" + verb + "'");
    }
  };

  out = "{\n";
  out += std::string("  \"scriptEngine\": ") + (scriptEngine ? "true" : "false");
  out += ", \"scripts\": " + std::to_string(scripts);
  out += std::string(", \"physics\": ") + (physics ? "true" : "false") + ",\n";
  out += "  \"routes\": {\"bound\": " + std::to_string(session->routes().routesAdded);
  out += ", \"rejected\": " + std::to_string(session->routes().rejected.size()) + "},\n";

  std::string feeds, meshes;
  std::vector<float> audioBlock;
  std::string samples; // of the tick
  bool wantSamples = false;
  if (sound)
    sound->setAudioOutputSink([&](const x3d::runtime::AudioStreamOutput &block) {
      const auto name = tracer.nameOf(block.node);
      if (wantSamples && !name.empty())
        samples += (samples.empty() ? "" : ", ") + samplesJson(name, *block.samples, *block.mediaDeviceID,
                                                              *block.streamIdentifier);
    });
  std::set<extract::RenderItemId> live;
  try {
    if (!render) tracer.baseline();
    out += "  \"initial\": {";
    {
      bool first = true;
      // An unwatched trace would list every field of every node here.
      if (!sc.watch.empty()) {
        std::set<std::string> traced;
        for (const auto &v : tracer.values()) {
          const std::string name = v.node + "." + v.field;
          out += (first ? "" : ", ") + jstr(name) + ": " + jstr(v.value);
          first = false;
          traced.insert(name);
        }
        // Not an error: a Script's loadURL event can be watched too.
        for (const auto &spec : sc.watch)
          if (notes && !traced.count(spec))
            *notes << "warning: scenario: watch names no traced field: " << cli::printable(spec) << "\n";
      }
    }
    out += "},\n  \"ticks\": [\n";

    std::size_t next = 0;
    const double dt = 1.0 / sc.fps;
    for (long k = 0; k < sc.ticks; ++k) {
      const double rel = render ? std::min(static_cast<double>(k) * dt, sc.last)
                                : static_cast<double>(k) * dt;
      bool wantFeed = false, wantMesh = false;
      wantSamples = false;
      for (; next < sc.actions.size() && sc.actions[next].t <= rel + 1e-9; ++next) {
        apply(sc.actions[next]);
        wantFeed = wantFeed || sc.actions[next].words[0] == "feed";
        wantMesh = wantMesh || sc.actions[next].words[0] == "mesh";
        wantSamples = wantSamples || sc.actions[next].words[0] == "samples";
      }
      events.clear();
      unformatted.clear();
      session->tick(sc.frozen ? sc.t0 : sc.t0 + rel);
      if (notes) scriptLogs.print("tick " + std::to_string(k), *notes);
      if (render) {
        requests.clear();
        links.clear();
        if (media) media->openMovies(*session, sound.get());
        continue;
      }
      // A Script's loadURL or replaceWorld, as an event of that Script: the url
      // list and then its parameters, or the new world's root nodes.
      for (const auto &r : std::exchange(requests, {})) {
        const std::string script = tracer.nameOf(r.script);
        if (r.kind == x3d::runtime::BrowserRequest::Kind::LoadUrl) {
          events.emplace_back(script + ".loadURL",
                              x3d::codec::formatValue(X3DFieldType::MFString, r.url));
          if (!r.parameter.empty())
            events.emplace_back(script + ".loadURL.parameter",
                                x3d::codec::formatValue(X3DFieldType::MFString, r.parameter));
          continue;
        }
        std::vector<std::string> roots;
        for (const auto &node : r.nodes)
          roots.push_back(node->getDEF().empty() ? node->nodeTypeName() : node->getDEF());
        events.emplace_back(script + ".replaceWorld",
                            x3d::codec::formatValue(X3DFieldType::MFString, roots));
      }
      for (const auto &link : std::exchange(links, {})) {
        const std::string anchor = tracer.nameOf(link.anchor);
        events.emplace_back(anchor + ".activated",
                            x3d::codec::formatValue(X3DFieldType::MFString, link.url));
        if (!link.parameter.empty())
          events.emplace_back(anchor + ".activated.parameter",
                              x3d::codec::formatValue(X3DFieldType::MFString, link.parameter));
      }
      std::string audioFeed;
      samples.clear();
      if (sound) {
        for (std::size_t i = 0; i < sound->destinationCount(); ++i) {
          sound->renderStereo(64, 8000, audioBlock, i);
          if (const auto *node = sound->destinationNode(i); wantSamples && node)
            if (const auto name = tracer.nameOf(node); !name.empty())
              samples += (samples.empty() ? "" : ", ") + samplesJson(name, audioBlock,
                                                                    sound->mediaDeviceID(i));
          if (i != 0 || !wantFeed) continue;
          double left = 0, right = 0;
          const auto frames = audioBlock.size() / 2;
          for (std::size_t frame = 0; frame < frames; ++frame) {
            const double l = audioBlock[2 * frame], r = audioBlock[2 * frame + 1];
            left += l * l;
            right += r * r;
          }
          if (frames > 0) {
            left = std::sqrt(left / static_cast<double>(frames));
            right = std::sqrt(right / static_cast<double>(frames));
          }
          audioFeed = ", \"audio\": {\"leftRms\": " + num(left) +
                      ", \"rightRms\": " + num(right) +
                      ", \"rms\": " + num(std::hypot(left, right)) + "}";
        }
        sound->renderStreams(64, 8000, 2);
        if (wantSamples)
          for (auto *analyser : sound->analysers()) {
            const auto name = tracer.nameOf(analyser);
            const auto data = sound->analyserData(*analyser);
            if (data && !name.empty())
              samples += (samples.empty() ? "" : ", ") + analysisJson(name, *data);
          }
        if (wantFeed && audioFeed.empty())
          audioFeed = ", \"audio\": {\"leftRms\": 0, \"rightRms\": 0, \"rms\": 0}";
      }
      const auto delta = session->delta();
      // Removals first: an id can be in both lists of one delta.
      for (auto id : delta.removed) live.erase(id);
      for (auto id : delta.added) live.insert(id);
      const auto trace = tracer.diff(static_cast<int>(k), rel);
      for (auto &event : events)
        if (event.second.empty() && unformatted.count(event.first))
          for (const auto &c : trace.changes)
            if (c.node + "." + c.field == event.first) event.second = c.value;

      char tbuf[32];
      std::snprintf(tbuf, sizeof tbuf, "%.6f", rel);
      out += "    {\"tick\": " + std::to_string(k) + ", \"t\": " + tbuf + ", \"events\": [";
      for (std::size_t i = 0; i < events.size(); ++i)
        out += std::string(i ? ", " : "") + "[" + jstr(events[i].first) + ", " +
               jstr(events[i].second) + "]";
      out += "], \"changes\": [";
      for (std::size_t i = 0; i < trace.changes.size(); ++i) {
        const auto &c = trace.changes[i];
        out += std::string(i ? ", " : "") + "[" + jstr(c.node + "." + c.field) + ", " +
               jstr(c.value) + "]";
      }
      out += "], \"delta\": [" + std::to_string(delta.added.size()) + ", " +
             std::to_string(delta.removed.size()) + ", " +
             std::to_string(delta.updatedTransform.size()) + ", " +
             std::to_string(delta.updatedGeometry.size()) + ", " +
             std::to_string(delta.updatedMaterial.size()) + ", " +
             std::to_string(delta.updatedSkinPose.size()) + "]";
      if (dis) out += ", \"pdus\": " + dis->takeSent();
      if (media) {
        media->openMovies(*session, sound.get());
        out += ", \"fetched\": " + media->takeFetched();
      }
      out += "}";
      out += k + 1 < sc.ticks ? ",\n" : "\n";

      if (wantFeed || wantSamples) {
        // Sampled destinations are items of the frame, beside the drawn ones.
        auto snapshot = wantFeed ? feedJson(*session, live, tracer, defs)
                                 : std::string("{\"items\": {}}");
        if (!samples.empty()) {
          const auto items = snapshot.find('{', 1) + 1;
          snapshot.insert(items, samples + (snapshot[items] == '}' ? "" : ", "));
        }
        snapshot.pop_back();
        feeds += std::string(feeds.empty() ? "" : ",\n") + "    {\"tick\": " +
                 std::to_string(k) + ", \"t\": " + tbuf + ", \"feed\": " +
                 snapshot + audioFeed + "}}";
      }
      if (wantMesh) {
        meshes += std::string(meshes.empty() ? "" : ",\n") + "    {\"tick\": " +
                  std::to_string(k) + ", \"t\": " + tbuf + ", \"items\": " +
                  meshJson(*session, live, tracer, defs) + "}";
      }
    }
    if (render) return render->finished(*session, sc.last, nameOf);
    if (next < sc.actions.size())
      scenarioError(sc.actions[next].line, "action is after the last tick");
  } catch (const ScenarioError &) {
    throw;
  } catch (const std::exception &e) {
    errors << "error: run failed: " << cli::printable(e.what()) << "\n";
    return 2;
  }
  out += "  ],\n  \"feeds\": [\n" + feeds + (feeds.empty() ? "" : "\n") + "  ]";
  // Only a scenario that asks for meshes gets the key.
  if (!meshes.empty()) out += ",\n  \"meshes\": [\n" + meshes + "\n  ]";
  out += "\n}\n";
  return 0;
}

} // namespace

int runRequest(const std::string &scene, const std::string &scenario,
               std::string &result, std::ostream &errors, std::ostream *notes) {
  try {
    return runScene(scene, readScenario(scenario), nullptr, result, errors, notes);
  } catch (const ScenarioError &e) {
    errors << e.what() << '\n';
    return 1;
  } catch (const std::exception &e) {
    errors << "error: " << e.what() << '\n';
    return 2;
  }
}

int runForRender(const RenderRun &run, std::ostream &errors) {
  try {
    std::string trace;
    return runScene(run.scene, scenarioFor(run), &run, trace, errors, &errors);
  } catch (const ScenarioError &e) {
    errors << e.what() << '\n';
    return 1;
  }
}

} // namespace x3d::scene_run::detail
