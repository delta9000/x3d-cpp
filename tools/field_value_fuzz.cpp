// libFuzzer harness for extreme field values. The input picks a suite scene and
// gives a few of its fields values such as NaN, infinity, FLT_MAX, INT_MIN or a
// list of another length: some before the session starts, some while it runs.
// The scene then runs with every system a host can attach (Jolt, sound, Scripts,
// pointer, walking), and everything a host can ask for is read.
//
// Sanitizer reports, Jolt's own checks and runs that never end fail; exceptions
// that the API documents do not. X3D_FUZZ_TRACE=1 prints the scene and the
// values while an input is replayed.

#include "FuzzChoices.hpp"
#include "scene_run_detail.hpp"
#include "sim_tracer.hpp"

#include "BuiltinDspBackend.hpp"
#include "FieldValueIO.hpp"
#include "JoltBackend.hpp"
#include "NavigationSystem.hpp"
#include "SoundSystem.hpp"
#include "WavDecoder.hpp"
#include "X3DParse.hpp"
#include "io/file/FileResolver.hpp"
#include "x3d/import.hpp"
#include "x3d/session.hpp"

#include <algorithm>
#include <any>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <new>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace core = x3d::core;
namespace ex = x3d::runtime::extract;
namespace rt = x3d::runtime;
namespace sdk = x3d::sdk;
using core::AccessType;
using x3d::nodes::X3DNode;
using x3d::test::Choices;

const bool kTrace = std::getenv("X3D_FUZZ_TRACE") != nullptr;

constexpr float kFloats[] = {
    1, 0, -1, -0.f, 0.5f, 100, 1e5f, 1e-7f, 1e-20f, 1e-42f, 3.14159265f, 16777216.f, 2.2e9f, -2.2e9f,
    1e10f, -1e10f, 1e19f, 1.9e19f, 1e20f, FLT_MAX, -FLT_MAX, INFINITY, -INFINITY, NAN};
constexpr double kDoubles[] = {4.3e9, 9.3e18, -9.3e18, 1e300, 1e-300, 5e-324, DBL_MAX, -DBL_MAX};
constexpr int kInts[] = {0,   1,     2,     3,       5,       100,     255,         -1,
                         -2,  46341, 65536, 1000000, 1 << 30, INT_MAX, INT_MIN + 1, INT_MIN};

void setExtreme(Choices &in, float &v) { v = in.from(kFloats); }
void setExtreme(Choices &in, double &v) { v = in.below(2) ? in.from(kDoubles) : double(in.from(kFloats)); }
void setExtreme(Choices &in, int &v) { v = in.from(kInts); }

// The numbers in a value, for one reader of every type.
template <class F> void eachNumber(float &v, F &&f) { f(v); }
template <class F> void eachNumber(double &v, F &&f) { f(v); }
template <class F> void eachNumber(int &v, F &&f) { f(v); }
template <class F, class V>
  requires requires(V v) { v.x; v.y; }
void eachNumber(V &v, F &&f) {
  f(v.x);
  f(v.y);
  if constexpr (requires { v.z; }) f(v.z);
  if constexpr (requires { v.w; }) f(v.w);
  if constexpr (requires { v.angle; }) f(v.angle);
}
template <class F, class C>
  requires requires(C c) { c.r; }
void eachNumber(C &v, F &&f) {
  f(v.r);
  f(v.g);
  f(v.b);
  if constexpr (requires { v.a; }) f(v.a);
}
template <class F, class M>
  requires requires(M m) { m.matrix; }
void eachNumber(M &v, F &&f) {
  for (auto &row : v.matrix)
    for (auto &number : row) f(number);
}
template <class F> void eachNumber(core::SFImage &v, F &&f) {
  f(v.width);
  f(v.height);
  f(v.numComponents);
}
template <class F, class T> void eachNumber(std::vector<T> &list, F &&f) {
  for (auto &value : list) eachNumber(value, f);
}

template <class T> struct IsList : std::false_type {};
template <class T> struct IsList<std::vector<T>> : std::true_type {};

template <class T> void makeExtreme(Choices &in, T &value) {
  if constexpr (IsList<T>::value) {
    if (value.empty() || in.below(4) == 1) {
      static constexpr std::size_t kSizes[] = {1, 2, 3, 4, 7, 50, 0};
      value.resize(in.from(kSizes));
    }
  }
  const auto kind = in.below(3);
  if (kind == 0) { // the same number throughout
    std::vector<std::uint8_t> bytes{std::uint8_t(in.below(256)), std::uint8_t(in.below(256))};
    eachNumber(value, [&](auto &number) {
      Choices same(bytes.data(), bytes.size());
      setExtreme(same, number);
    });
  } else {
    eachNumber(value, [&](auto &number) {
      if (kind == 1 || in.below(5) == 1) setExtreme(in, number);
    });
  }
}

template <class... Ts> bool makeExtremeOneOf(Choices &in, std::any &value) {
  const auto held = [&](auto *typed) { return typed ? (makeExtreme(in, *typed), true) : false; };
  return ((held(std::any_cast<Ts>(&value)) || held(std::any_cast<std::vector<Ts>>(&value))) || ...);
}
bool makeExtreme(Choices &in, std::any &value) {
  if (auto *flag = std::any_cast<bool>(&value)) return *flag = in.below(2), true;
  return makeExtremeOneOf<float, double, int, core::SFVec2f, core::SFVec2d, core::SFVec3f, core::SFVec3d, core::SFVec4f,
                          core::SFVec4d, core::SFColor, core::SFColorRGBA, core::SFRotation, core::SFMatrix3f,
                          core::SFMatrix3d, core::SFMatrix4f, core::SFMatrix4d, core::SFImage>(in, value);
}

// Gives up to eight fields extreme values: in a running session through events,
// before that by writing the document.
void changeFields(Choices &in, rt::Scene &scene, rt::RuntimeSession *session) {
  const auto closed = session ? AccessType::InitializeOnly : AccessType::InputOnly;
  std::vector<std::pair<X3DNode *, const core::FieldInfo *>> fields;
  sdk::forEachNode(scene, [&](X3DNode *node) {
    for (const auto &field : node->fields()) {
      // A million vertices or particles are allowed, and too slow under the sanitizers.
      const bool dense = field.x3dName.ends_with("Tessellation") || field.x3dName == "tessellationScale" ||
                         field.x3dName == "maxParticles";
      if (!dense && !field.isNode() && !field.isEnum() && field.get && field.set &&
          field.access != AccessType::OutputOnly && field.access != closed)
        fields.emplace_back(node, &field);
    }
  });
  if (fields.empty()) return;
  for (unsigned n = 1 + in.below(8); n > 0; --n) {
    const auto [node, field] = in.from(fields);
    std::any value = field->get(*node);
    if (!makeExtreme(in, value)) continue;
    if (kTrace)
      std::fprintf(stderr, "  %s: %s.%s = %.300s\n", session ? "event" : "document", node->nodeTypeName().c_str(),
                   field->x3dName.c_str(), x3d::codec::formatValue(field->type, value).c_str());
    if (session) {
      try {
        (void)session->context().postEvent(node, field->x3dName, value);
      } catch (const std::invalid_argument &) {
        // A value that the field refuses.
      }
    } else {
      field->set(*node, value);
    }
  }
}

rt::Mat4 projection() { return ex::perspective(0.785f, 1.f, 0.1f, 1000.f); }

// Everything a host can ask of a session. `heavy`: the whole feed too.
void readAll(rt::RuntimeSession &session, std::set<ex::RenderItemId> &live, const x3d::sim::FieldTracer &tracer,
             const std::set<std::string> &defs, bool heavy) {
  const auto delta = session.delta();
  for (const auto id : delta.removed) live.erase(id);
  live.insert(delta.added.begin(), delta.added.end());
  if (!heavy) return;
  (void)x3d::scene_run::detail::feedJson(session, live, tracer, defs);
  auto &extractor = session.extractor();
  // A tessellation of INT_MIN is a mesh at the size limit, which takes half a minute to write as text.
  std::size_t vertices = 0;
  for (const auto id : live)
    if (const auto &item = extractor.item(id); item.mesh) vertices += item.mesh->positions.size();
  if (vertices < 200'000) (void)x3d::scene_run::detail::meshJson(session, live, tracer, defs);
  (void)extractor.sceneWorldBounds();
  (void)extractor.camera();
  (void)extractor.projectors();
  (void)extractor.environmentLights();
  (void)extractor.renderedTextures();
  (void)extractor.generatedCubeMaps();
  (void)extractor.lightFrame();
  (void)extractor.background();
  (void)extractor.fog();
  for (const auto id : live) {
    (void)extractor.localBounds(id);
    (void)extractor.particleMesh(id);
    (void)extractor.deformedMesh(id);
    (void)extractor.skinFrame(id);
    (void)extractor.skinStream(id);
  }
  std::vector<std::uint16_t> seen(std::max<std::size_t>(extractor.itemCount(), live.empty() ? 1 : *live.rbegin() + 1));
  const rt::ViewVolume view{projection()};
  extractor.visiblePlacements({&view, 1}, seen);
  (void)session.pickAll();
  (void)session.pickAll(rt::Ray{{0.1f, 0.1f, 10}, {0, 0, -1}});
  (void)session.pickPixel(0, 50, 50);
  (void)session.navigationState();
  (void)session.pointerTarget();
}

void run(Choices &in, const std::string &path) {
  auto document = x3d::codec::parseFile(path, "", {}, x3d::codec::localFileProtoResolver, sdk::meshInlineResolver());
  changeFields(in, document.scene, nullptr);

  rt::SessionOptions options;
  options.interaction.pointingSensors = options.interaction.anchors = options.interaction.navigation = true;
  options.baseUrl = std::filesystem::path(path).parent_path().generic_string();
  options.inlineResolver = sdk::meshInlineResolver();
  options.assetResolver = rt::io::file::makeFileResolver(options.baseUrl);
  options.physics.backend = std::make_shared<rt::JoltBackend>();
  x3d::scene_run::detail::configureScripts(options);
  options.scripts.browserHandler = [](rt::BrowserRequest) {};
  const auto sound = std::make_shared<rt::SoundSystem>(std::make_shared<rt::BuiltinDspBackend>());
  sound->setAssetResolver(options.assetResolver);
  sound->setAudioDecoder(rt::io::wav::makeWavDecoder());
  options.systems.push_back(sound);

  const auto session = rt::RuntimeSession::create(std::move(document), std::move(options));
  auto &context = session->context();
  const x3d::sim::FieldTracer tracer(session->document().scene, {}, &context.authorFields());
  std::set<std::string> defs;
  for (const auto &[name, node] : session->document().scene.defs)
    if (node) defs.insert(name);

  std::set<ex::RenderItemId> live;
  std::vector<float> samples;
  double now = 0;
  constexpr int kTicks = 8;
  context.setHeadPose({0.1f, 0.2f, 1}, core::SFRotation{0, 1, 0, 0.1f});
  for (int tick = 0; tick < kTicks; ++tick) {
    const float move = float(tick);
    context.setPointerPresent(true);
    context.setPointer(rt::Ray{{0.05f * move, 0.02f, 10}, {0.01f * move, 0, -1}});
    context.setPointerButton(tick % 4 == 1 || tick % 4 == 2);
    if (const auto navigation = session->navigation()) navigation->setMove(tick > 3 ? 1.f : 0.f, 0.2f, 0);
    if (tick == 2) context.keys().pushCharacter("a", true);
    if (tick % 2 == 1 && tick > 1) changeFields(in, session->scene(), session.get());
    rt::ViewVolume view{projection() * session->extractor().camera().viewMatrix};
    view.eye = rt::ViewEye{{0.1f, 0.2f, 10}};
    view.pixels = {100, 100};
    session->setViews({&view, 1});
    session->tick(now);
    now += tick == kTicks - 2 ? 5.0 : 0.05; // the last tick comes after a pause
    for (std::size_t i = 0; i < sound->destinationCount(); ++i) sound->renderStereo(64, 8000, samples, i);
    readAll(*session, live, tracer, defs, tick == 1 || tick == kTicks - 1);
  }
  const auto all = session->fullSnapshot();
  (void)ex::writeGlb(session->extractor(), all.added);
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  static const auto files = x3d::test::sceneFiles(X3D_SCENE_DIR);
  Choices in(data, size);
  const auto &path = in.from(files);
  if (kTrace) std::fprintf(stderr, "%s\n", path.c_str());
  try {
    run(in, path);
  } catch (const std::bad_alloc &) {
    throw; // no value may ask for more memory than there is
  } catch (const std::exception &error) {
    // Refused files, and reads such as setViews that name a camera that is not finite.
    if (kTrace) std::fprintf(stderr, "  exception: %s\n", error.what());
  }
  return 0;
}
