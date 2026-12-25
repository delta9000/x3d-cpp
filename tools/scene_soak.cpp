// scene_soak — run scenes for a long session and fail when memory keeps growing.
//
//   x3d_scene_soak MODE [--seconds S] [--iterations N] [--shard I/N] [--leak BYTES] SCENE...
//
// SCENE is a file, or a directory for every .x3d file under it. The Script
// scenes are built in: `scripts` takes the directory of their sound file.
//
// One iteration of each MODE:
//   tick      one tick of the scene with a moving pointer, keys and sound output
//   edit      insert the whole scene into a running session, tick, remove it, tick
//   reload    a new session of the scene
//   scripts   one tick of each built-in scene whose Script creates, replaces or removes something
//   teardown  one session per scene whose nodes are read and written after it is gone; this
//             measures nothing, so run it under a sanitizer
//
// The heap is sampled at the end of an iteration. A leak raises even the lowest
// samples, while a table that is swept once it has doubled does not, so the
// verdict compares the lowest sample of two later stretches of the run. A scene
// that seems to grow runs four times as long before it counts as a leak.
// --leak drops BYTES per iteration, to show that the check can fail.
//
// Prints one line per scene. Exit code: 0 clean, 1 a leak or a failed scene, 2 usage.

#include "AssetDocumentResolvers.hpp"
#include "BuiltinDspBackend.hpp"
#include "NavigationSystem.hpp"
#include "QuickJsBackend.hpp"
#include "SoundSystem.hpp"
#include "WavDecoder.hpp"
#include "X3DParse.hpp"
#include "io/file/FileResolver.hpp"
#include "x3d/import.hpp"
#include "x3d/session.hpp"
#if defined(X3D_HAVE_PHYSICS)
#include "x3d/physics.hpp"
#endif

#include <malloc.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <new>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace rt = x3d::runtime;
namespace sdk = x3d::sdk;
using Clock = std::chrono::steady_clock;

struct Run {
  double seconds = 2;
  long iterations = 100000;
  std::size_t leak = 0;
  std::size_t shard = 0, shards = 1;
};

long heapBytes() {
  const auto info = mallinfo2();
  return long(info.uordblks + info.hblkhd);
}

// A session with everything a host can switch on, driven by a made-up user.
class Session {
public:
  Session(rt::X3DDocument document, const std::string &directory, rt::extract::AssetResolver assets = {}) {
    if (!assets) assets = rt::io::file::makeFileResolver(directory);
    sdk::SessionOptions options;
    options.interaction.pointingSensors = options.interaction.anchors = options.interaction.navigation = true;
    options.baseUrl = directory;
    options.assetResolver = assets;
    options.inlineResolver = x3d::codec::assetResolversFrom(assets).inlineScene;
#if defined(X3D_HAVE_PHYSICS)
    options.physics.backend = sdk::makeJoltBackend();
#endif
    options.scripts.engines.push_back(std::make_shared<rt::QuickJsBackend>());
    options.scripts.resolver = assets;
    options.scripts.sceneFactory = x3d::codec::makeStringSceneFactory();
    options.scripts.browserHandler = [](rt::BrowserRequest) {};
    sound_ = std::make_shared<rt::SoundSystem>(std::make_shared<rt::BuiltinDspBackend>());
    sound_->setAssetResolver(assets);
    sound_->setAudioDecoder(rt::io::wav::makeWavDecoder());
    options.systems.push_back(sound_);
    session_ = sdk::RuntimeSession::create(std::move(document), std::move(options));
    (void)session_->fullSnapshot();
  }

  void step() {
    const long k = ticks_++;
    const double now = double(k) / 30;
    auto &context = session_->context();
    context.setPointerPresent(k % 300 < 250);
    context.setPointer(rt::Ray{{0, 0, 10}, {float(std::sin(now * 0.9) * 0.5), float(std::cos(now * 0.7) * 0.4), -1}});
    context.setPointerButton(k % 90 < 20);
    if (k % 60 == 0) context.keys().pushCharacter("a", true);
    if (k % 60 == 5) context.keys().pushCharacter("a", false);
    session_->tick(now);
    if (k % 10 == 0)
      for (std::size_t i = 0; i < sound_->destinationCount(); ++i) sound_->renderStereo(64, 8000, block_, i);
    (void)session_->delta();
  }
  void steps(int count) {
    while (count-- > 0) step();
  }

  sdk::RuntimeSession &operator*() { return *session_; }
  sdk::RuntimeSession *operator->() { return session_.get(); }

private:
  std::shared_ptr<rt::SoundSystem> sound_;
  std::unique_ptr<sdk::RuntimeSession> session_;
  std::vector<float> block_;
  long ticks_ = 0;
};

struct Result {
  long iterations = 0;
  double growth = 0; // bytes per iteration
  bool leaks = false;
};

// Tables that are swept as they double, each at its own pace, move the lowest samples this much.
constexpr long kNoise = 128 * 1024;
constexpr long kFewest = 200; // iterations that a slow scene runs whatever the time

// Repeats `iterate` and judges the heap samples it leaves.
Result soak(const Run &run, Session *session, double allowed, const auto &iterate) {
  Result result;
  std::vector<long> heap;
  heap.reserve(std::size_t(run.iterations) * 5); // not part of the growth
  // A session keeps every load warning for the host to read.
  const auto warnings = [&] { return session ? long((*session)->document().inlineWarnings.size()) : 0; };
  const long earlier = warnings();
  for (int stretch = 1; stretch <= 4; stretch += 3) { // then four times as long again
    const auto start = Clock::now();
    const double limit = run.seconds * stretch;
    for (long i = 0; i < run.iterations * stretch; ++i) {
      iterate();
      if (run.leak) {
        char *lost = new char[run.leak];
        std::fill_n(lost, run.leak, 'x');
        asm volatile("" : : "r"(lost) : "memory"); // the allocation must happen
      }
      heap.push_back(heapBytes());
      if (i >= kFewest && std::chrono::duration<double>(Clock::now() - start).count() > limit) break;
    }
    const auto n = std::ptrdiff_t(heap.size());
    const auto at = [&](std::ptrdiff_t tenths) { return heap.begin() + n * tenths / 10; };
    const long before = *std::min_element(at(4), std::max(at(7), at(4) + 1));
    const long after = *std::min_element(at(7), heap.end());
    result.iterations = long(n);
    const double kept = 1024 * double(warnings() - earlier) / double(n);
    result.growth = double(after - before) / std::max(1.0, double(n) * 0.3) - kept;
    result.leaks = after - before > kNoise && result.growth > allowed;
    if (!result.leaks) break;
  }
  return result;
}

bool report(const std::string &mode, const std::string &name, const Result &result) {
  std::printf("%s %s %s: %ld iterations, %.2f bytes each\n", result.leaks ? "LEAK" : "ok  ", mode.c_str(),
              name.c_str(), result.iterations, result.growth);
  return !result.leaks;
}

std::string directoryOf(const std::string &file) {
  const auto parent = std::filesystem::path(file).parent_path().string();
  return parent.empty() ? "." : parent;
}

rt::X3DDocument load(const std::string &file) {
  return x3d::codec::parseFile(file, "", {}, x3d::codec::localFileProtoResolver, sdk::meshInlineResolver());
}

std::string textOf(const std::string &file) {
  std::ifstream in(file, std::ios::binary);
  if (!in) throw std::runtime_error("cannot read " + file);
  return {std::istreambuf_iterator<char>(in), {}};
}

// Text for an edit must declare what it uses, unlike a file that is loaded, and
// the session's scene must declare as much. Declare everything in both.
std::string everyComponent() {
  std::string components;
  for (const auto &[name, level] :
       {std::pair{"CADGeometry", 2}, {"Core", 2}, {"CubeMapTexturing", 3}, {"DIS", 2}, {"EnvironmentalEffects", 4},
        {"Followers", 1}, {"Geospatial", 3}, {"Grouping", 3}, {"HAnim", 3}, {"Interpolation", 5}, {"Layering", 1},
        {"Layout", 2}, {"Lighting", 3}, {"Navigation", 3}, {"Networking", 4}, {"NURBS", 4}, {"ParticleSystems", 3},
        {"Picking", 3}, {"Rendering", 5}, {"RigidBodyPhysics", 2}, {"Shaders", 1}, {"Shape", 5}, {"Sound", 3},
        {"Text", 1}, {"TextureProjection", 3}, {"Texturing", 4}, {"Texturing3D", 2}, {"VolumeRendering", 4}})
    components += "<component name='" + std::string(name) + "' level='" + std::to_string(level) + "'/>";
  return components;
}

std::string fullScene(const std::string &body) {
  return "<X3D profile='Full' version='4.1'><head>" + everyComponent() + "</head><Scene>" + body + "</Scene></X3D>";
}

// Adds the nodes of `text` to a running session whose scene is one Group.
void insertAll(Session &session, const std::string &text) {
  for (const auto &node : session->createNodes(text)) {
    try {
      session->insertNode(nullptr, "", session->childNodes(nullptr, "").size(), node);
    } catch (const std::invalid_argument &) {
      // A file may hold nodes at its top, such as metadata, that no edit can put there.
    }
  }
}

void removeAll(Session &session) {
  for (auto roots = session->childNodes(nullptr, "").size(); roots > 1; --roots)
    session->removeNode(nullptr, "", roots - 1);
}

bool soakScene(const std::string &mode, const std::string &file, const Run &run) {
  const std::string directory = directoryOf(file);
  if (mode == "tick") {
    Session session(load(file), directory);
    return report(mode, file, soak(run, &session, 1, [&] { session.step(); }));
  }
  if (mode == "reload")
    return report(mode, file, soak(run, nullptr, 16, [&] { Session(load(file), directory).steps(4); }));

  std::string text = textOf(file);
  if (const auto head = text.find("</head>"); head != std::string::npos) text.insert(head, everyComponent());
  else if (const auto scene = text.find("<Scene"); scene != std::string::npos)
    text.insert(scene, "<head>" + everyComponent() + "</head>");
  Session session(x3d::codec::parseDocument(fullScene("<Group/>")), directory);
  session.steps(2);
  const auto nodes = session->context().sceneNodes().size();
  const auto result = soak(run, &session, 16, [&] {
    insertAll(session, text);
    session.steps(4);
    removeAll(session);
    session.steps(3);
  });
  const bool clean = report(mode, file, result);
  const auto left = session->context().sceneNodes().size();
  if (left == nodes) return clean;
  std::printf("LEFT %s %s: %zu nodes in the emptied scene, %zu at the start\n", mode.c_str(), file.c_str(), left, nodes);
  return false;
}

// Nodes that a host still holds stay usable after the session that ran them.
bool tearDown(const std::string &file) {
  std::size_t count = 0;
  for (const int ticks : {0, 3}) {
    std::vector<std::shared_ptr<sdk::X3DNode>> kept;
    {
      Session session(load(file), directoryOf(file));
      for (int i = 0; i < ticks; ++i) {
        session.step();
        if (i == 1)
          while (session->childNodes(nullptr, "").size() > 1) kept.push_back(session->removeNode(nullptr, "", 0));
      }
      for (const auto *node : session->context().sceneNodes())
        if (auto owner = session->context().sceneNodeRef(node)) kept.push_back(std::move(owner));
    }
    for (const auto &node : kept)
      for (const auto &field : node->fields()) {
        if (!field.get || !field.set) continue;
        try {
          const auto value = field.get(*node);
          if (value.has_value()) field.set(*node, value);
        } catch (const std::bad_alloc &) {
          throw;
        } catch (const std::exception &) {
          // Not every value a field reports is one its setter takes.
        }
      }
    count += kept.size();
  }
  std::printf("ok   teardown %s: %zu nodes\n", file.c_str(), count);
  return true;
}

// Scenes whose Script changes something on every tick. `nodes` stands before
// the Script, and each DEF in `uses` ("name:Type") is a field of it.
struct ScriptScene {
  const char *name;
  const char *nodes;
  const char *uses;
  const char *tick;
};

const ScriptScene kScriptScenes[] = {
    {"nodes", "", "", R"(var shape = new SFNode('Shape { geometry Box {} appearance Appearance { material Material {} } }');
      g.children = n % 2 ? new MFNode(shape) : new MFNode();)"},
    {"environment", "", "", R"(g.children = n % 2 ? new MFNode(new SFNode('Transform { children [ PointLight { shadows TRUE }
      Viewpoint {} Fog {} Background {} ProximitySensor { size 99 99 99 } VisibilitySensor { size 1 1 1 } TouchSensor {}
      Collision {} LOD { children [ Group {} Group {} ] range 5 } Billboard {} ] }')) : new MFNode();)"},
    {"particles", "", "", R"(g.children = n % 4 < 2 ? new MFNode(new SFNode(
      'ParticleSystem { emitter PointEmitter { speed 1 } maxParticles 50 particleLifetime 1 }')) : new MFNode();)"},
    {"physics", "", "", R"(g.children = n % 4 < 2 ? new MFNode(new SFNode('RigidBodyCollection { bodies [
      RigidBody { position 0 3 0 geometry CollidableShape { shape Shape { geometry Box {} } } } RigidBody { position 0 9 0 } ]
      collider CollisionCollection { collidables CollidableShape { shape Shape { geometry Sphere {} } } } }')) : new MFNode();)"},
    {"audio-graph", "", "", R"(g.children = n % 2 ? new MFNode(new SFNode('AudioDestination { children [
      Gain { children [ OscillatorSource { loop TRUE } ] } BiquadFilter { children OscillatorSource {} }
      Convolver { children OscillatorSource {} } ] }')) : new MFNode();)"},
    {"scripts", "", "", R"(g.children = new MFNode(new SFNode(
      'Script { inputOnly SFTime q field SFNode h Group {} url "ecmascript: function q(v) {}" }'));)"},
    {"from-string", "", "", R"(g.children = Browser.createX3DFromString('<X3D version="4.0" profile="Full"><Scene>' +
      '<Transform DEF="X"><Shape><Appearance><Material/></Appearance><Box/></Shape></Transform></Scene></X3D>').rootNodes;)"},
    {"proto", "", "", R"(g.children = Browser.createX3DFromString('<X3D version="4.0" profile="Full"><Scene>' +
      '<ProtoDeclare name="P"><ProtoInterface><field name="c" type="SFVec3f" accessType="inputOutput" value="1 1 1"/>' +
      '</ProtoInterface><ProtoBody><Shape><Box><IS><connect nodeField="size" protoField="c"/></IS></Box></Shape>' +
      '</ProtoBody></ProtoDeclare><ProtoInstance name="P"/></Scene></X3D>').rootNodes;)"},
    {"named-nodes", "", "", R"(var s = Browser.currentScene, q = s.createNode('Group');
      s.addRootNode(q); s.updateNamedNode('N' + n % 50, q); s.removeRootNode(q);)"},
    {"routes", "<Shape><Appearance><Material DEF='M'/></Appearance><Box/></Shape>", "M:Material",
     R"(Browser[n % 2 ? 'addRoute' : 'deleteRoute'](T, 'fraction_changed', M, 'set_transparency');)"},
    {"bind", "<Viewpoint DEF='A'/><Viewpoint DEF='B' position='0 1 10'/><NavigationInfo/>", "A:Viewpoint B:Viewpoint",
     R"((n % 2 ? A : B).set_bind = true; if (n % 4 === 3) A.set_bind = false;)"},
    {"inline-load", "<Inline DEF='I' url='child.x3d'/>", "I:Inline", "I.load = n % 2 === 0;"},
    {"inline-geometry-load", "<Shape><InlineGeometry DEF='I' url='child.x3d'/></Shape>", "I:InlineGeometry",
     "I.load = n % 2 === 0;"},
    {"inline-new", "", "", "g.children = n % 6 < 3 ? new MFNode(new SFNode('Inline { url \"child.x3d\" }')) : new MFNode();"},
    {"inline-geometry-new", "", "", R"(g.children = n % 6 < 3 ? new MFNode(new SFNode(
      'Shape { geometry InlineGeometry { url "child.x3d" } }')) : new MFNode();)"},
    {"inline-missing", "<Inline DEF='I' url='child.x3d'/>", "I:Inline",
     "I.url = new MFString('missing' + n % 20 + '.x3d');"},
    {"texture-missing", "<Shape><Appearance><ImageTexture DEF='I' url='none.png'/></Appearance><Box/></Shape>"
                        "<LoadSensor><ImageTexture USE='I' containerField='children'/></LoadSensor>",
     "I:ImageTexture", "I.url = new MFString('missing' + n % 20 + '.png');"},
    {"script-url", "<Script DEF='Z' url='ecmascript: function initialize() {}'/>", "Z:Script",
     R"(Z.url = new MFString('ecmascript: function initialize() {} function q(v) {} var k = ' + n % 1000 + ';');)"},
    {"mesh", "<Shape><IndexedFaceSet coordIndex='0 1 2 -1 3 4 5 -1 6 7 8 -1'><Coordinate DEF='C'/></IndexedFaceSet></Shape>",
     "C:Coordinate", R"(var v = new MFVec3f();
      for (var j = 0; j < 30; ++j) v[j] = new SFVec3f(j, j % 3 + Math.sin(n + j), n % 7);
      C.point = v;)"},
    {"pixels", "<Shape><Appearance><PixelTexture DEF='I' image='1 1 3 0xff0000'/></Appearance><Box/></Shape>",
     "I:PixelTexture", "I.image = new SFImage(2, 2, 3, new MFInt32(n % 255, n % 200, 7, 9));"},
    {"text", "<Shape><Text DEF='X'/></Shape>", "X:Text", "X.string = new MFString('count ' + n);"},
    {"sound", "<Sound><AudioClip DEF='A' url='probe-source.wav'/></Sound>", "A:AudioClip",
     "if (n % 15 === 0) A.startTime = t; if (n % 15 === 10) A.stopTime = t;"},
    {"values", "", "", R"(var v = new MFVec3f();
      for (var j = 0; j < 50; ++j) v[j] = new SFVec3f(j, n, 0);
      kept['k' + n % 10] = v; kept.s = new MFString('a' + n, 'b' + n);)"},
    {"log", "", "", "Browser.println('tick ' + n);"},
    {"throws", "", "", "undefinedFunction(n);"},
};

const char kChild[] = R"(<X3D profile='Full' version='4.0'><Scene>
<Transform DEF='K'><Shape><Appearance><Material/></Appearance><Box/></Shape><TouchSensor/><TimeSensor DEF='TT' loop='true'/></Transform>
<PositionInterpolator DEF='PI' key='0 1' keyValue='0 0 0 1 1 1'/>
<ROUTE fromNode='TT' fromField='fraction_changed' toNode='PI' toField='set_fraction'/>
<ROUTE fromNode='PI' fromField='value_changed' toNode='K' toField='translation'/></Scene></X3D>)";

std::string sceneOf(const ScriptScene &scene) {
  std::string fields;
  std::istringstream uses(scene.uses);
  for (std::string use; uses >> use;) {
    const auto colon = use.find(':');
    const std::string def = use.substr(0, colon), type = use.substr(colon + 1);
    fields += "<field name='" + def + "' type='SFNode' accessType='initializeOnly'><" + type + " USE='" + def + "'/></field>";
  }
  return fullScene("<TimeSensor DEF='T' loop='true'/><Group DEF='G'/>" +
         std::string(scene.nodes) +
         "<Script DEF='S' directOutput='true'><field name='tick' type='SFTime' accessType='inputOnly'/>"
         "<field name='g' type='SFNode' accessType='initializeOnly'><Group USE='G'/></field>"
         "<field name='T' type='SFNode' accessType='initializeOnly'><TimeSensor USE='T'/></field>" + fields +
         "<![CDATA[ecmascript:\nvar n = 0, kept = {};\nfunction tick(t) { ++n; " + scene.tick + " }\n]]></Script>"
         "<ROUTE fromNode='T' fromField='time' toNode='S' toField='tick'/>");
}

bool soakScript(const ScriptScene &scene, const std::string &media, const Run &run) {
  const auto files = rt::io::file::makeFileResolver(media);
  Session session(x3d::codec::parseDocument(fullScene("<Group/>")), media,
                  [&](const std::string &url, rt::extract::AssetKind kind) {
                    if (url.find("child.x3d") == std::string::npos) return files(url, kind);
                    return rt::extract::AssetResult::makeReady({std::begin(kChild), std::end(kChild) - 1});
                  });
  // A Script holds what it created until it leaves the scene, so replace it now and then.
  const std::string text = sceneOf(scene);
  long ticks = 0;
  return report("scripts", scene.name, soak(run, &session, 4, [&] {
    if (ticks++ % 40 == 0) {
      removeAll(session);
      insertAll(session, text);
    }
    session.step();
  }));
}

std::vector<std::string> filesIn(const std::vector<std::string> &names) {
  std::vector<std::string> files;
  for (const auto &name : names) {
    if (!std::filesystem::is_directory(name)) {
      files.push_back(name);
      continue;
    }
    const auto first = files.size();
    for (const auto &entry : std::filesystem::recursive_directory_iterator(name))
      if (entry.path().extension() == ".x3d") files.push_back(entry.path().string());
    std::sort(files.begin() + std::ptrdiff_t(first), files.end());
  }
  return files;
}

int usage() {
  std::fputs("usage: x3d_scene_soak tick|edit|reload|teardown|scripts [--seconds S] [--iterations N] [--shard I/N]"
             " [--leak BYTES] SCENE_OR_DIRECTORY...\n",
             stderr);
  return 2;
}

} // namespace

int main(int argc, char **argv) {
  const std::string mode = argc > 1 ? argv[1] : "";
  Run run;
  std::vector<std::string> names;
  for (int i = 2; i < argc; ++i) {
    const std::string argument = argv[i];
    if (argument.rfind("--", 0) != 0) {
      names.push_back(argument);
      continue;
    }
    if (argument == "--shard") {
      unsigned long shard = 0, shards = 0;
      if (i + 1 >= argc || std::sscanf(argv[++i], "%lu/%lu", &shard, &shards) != 2 || !shard || shard > shards) return usage();
      run.shard = shard - 1;
      run.shards = shards;
      continue;
    }
    char *end = nullptr;
    const double value = i + 1 < argc ? std::strtod(argv[++i], &end) : 0;
    if (!end || *end || !(value > 0) || value > 1e7) return usage();
    if (argument == "--seconds") run.seconds = value;
    else if (argument == "--iterations") run.iterations = std::max(10L, long(value));
    else if (argument == "--leak") run.leak = std::size_t(value);
    else return usage();
  }
  const bool scripts = mode == "scripts", known = scripts || mode == "tick" || mode == "edit" ||
                                                  mode == "reload" || mode == "teardown";
  if (!known || names.empty() || (scripts && names.size() != 1)) return usage();

  bool clean = true;
  const auto guarded = [&](const std::string &name, const auto &check) {
    try {
      clean = check() && clean;
    } catch (const std::exception &error) {
      std::printf("FAIL %s %s: %s\n", mode.c_str(), name.c_str(), error.what());
      clean = false;
    }
    std::fflush(stdout);
  };
  std::size_t turn = 0;
  const auto mine = [&] { return turn++ % run.shards == run.shard; };
  if (scripts) {
    for (const auto &scene : kScriptScenes)
      if (mine()) guarded(scene.name, [&] { return soakScript(scene, names[0], run); });
  } else {
    for (const auto &name : filesIn(names))
      if (mine()) guarded(name, [&] { return mode == "teardown" ? tearDown(name) : soakScene(mode, name, run); });
  }
  return clean ? 0 : 1;
}
