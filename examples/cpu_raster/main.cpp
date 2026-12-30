// Headless CPU rasterizer for extracted X3D scenes.
// --frag runs an author GLSL fragment shader through the interpreter.
//
// Usage: kUsage below (x3d_cpu_raster --help).

#include "RenderItem.hpp"
#include "SceneExtractor.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "X3DSceneBridge.hpp"
#include "io/file/FileResolver.hpp"
#include "ImportInlineResolver.hpp"
#ifdef X3D_CPURASTER_CURL
#include "HttpResolver.hpp"
#endif

#include "x3d/extract.hpp"

#include "../../tools/cli_report.hpp"
#ifdef X3D_CPURASTER_SCRIPT
#include "QuickJsBackend.hpp"
#endif

#include "cpuraster/AuthorShader.hpp"
#include "cpuraster/BuiltinFont.hpp"
#include "cpuraster/Framebuffer.hpp"
#include "cpuraster/GlslInterpreter.hpp"
#include "cpuraster/MaterialShader.hpp"
#include "cpuraster/ProceduralTexture.hpp"
#include "cpuraster/SceneFiles.hpp"
#include "cpuraster/SceneRender.hpp"
#include "cpuraster/glsl.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace ex = x3d::runtime::extract;
namespace cr = x3d::cpuraster;
using namespace x3d::core;   // MFString etc. (ADR-0039 namespaces)
using namespace x3d::nodes;  // X3DNode (ADR-0039 namespaces)

namespace {

const char *const kUsage =
    "usage: x3d_cpu_raster [options] [scene.x3d]\n"
    "  -o, --out <file>       output image (default cpu_raster.png; .ppm writes P6)\n"
    "  -w, --width <px>       image width (default 800)\n"
    "  -H, --height <px>      image height (default 600)\n"
    "  --splat-lod PX COUNT   refine splats above PX up to COUNT per layer\n"
    "  --camera <file>        view then reverse-Z projection, 32 column-major floats\n"
    "  --samples <1|4>        samples per pixel; 4 is 4x multisample antialiasing\n"
    "  --frag <file.glsl>     run an author fragment shader through the interpreter\n"
    "  --headless             extract and self-check only; print counts, no image\n"
    "  --animate              render frames over time into --frames-dir, with Scripts\n"
    "  --fps <n>              frames per second with --animate (default 30)\n"
    "  --duration <s>         seconds to render with --animate (default 4)\n"
    "  --frames-dir <dir>     where --animate writes frame_NNNN.ppm\n"
    "  --gentex <dir>         write the procedural test textures as PPMs and exit\n"
    "  -h, --help             print this help\n"
    "With no scene argument the bundled assets/raster_smoke.x3d is used.\n";

std::string readTextFile(const std::string &path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

// Directory portion of a path (so a relative texture url resolves next to the
// scene), mirroring the PoC's dirOf.
std::string dirOf(const std::string &path) {
  auto slash = path.find_last_of("/\\");
  return (slash == std::string::npos) ? std::string(".") : path.substr(0, slash);
}

// Dump the built-in procedural textures as PPM files into `dir` for inspection.
int genTextures(const std::string &dir) {
  const std::pair<const char *, ex::TexturePixels> set[] = {
      {"checker", cr::makeChecker()},   {"uvgrid", cr::makeUvGrid()},
      {"gradient", cr::makeGradient()}, {"brick", cr::makeBrick()},
      {"bars", cr::makeColorBars()}};
  for (const auto &[name, tex] : set) {
    const std::string path = dir + "/" + name + ".ppm";
    if (!cr::writePpm(path, tex)) {
      std::fprintf(stderr, "[cpu-raster] failed to write %s\n", path.c_str());
      return 1;
    }
    std::fprintf(stderr, "[cpu-raster] wrote %s (%ux%u)\n", path.c_str(),
                 tex.width, tex.height);
  }
  return 0;
}

} // namespace

int main(int argc, char **argv) {
  std::string scenePath;
  std::string outPath = "cpu_raster.png"; // PNG by default; .ppm still honored.
  std::string fragPath;
  std::string genTexDir; // --gentex <dir>: dump procedural textures and exit.
  int width = 800, height = 600;
  bool headless = false;
  bool animate = false;
  int fps = 30;
  double duration = 4.0;
  std::string framesDir;
  int samples = 1;

  cr::RenderOptions opt;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if ((a == "-o" || a == "--out") && i + 1 < argc) outPath = argv[++i];
    else if ((a == "-w" || a == "--width") && i + 1 < argc) width = std::atoi(argv[++i]);
    else if ((a == "-H" || a == "--height") && i + 1 < argc) height = std::atoi(argv[++i]);
    else if (a == "--splat-lod" && i + 2 < argc) {
      auto &lod = cr::splat_detail::lod;
      char *end;
      lod.pixels = std::strtod(argv[++i], &end);
      const bool pixelsOk = !*end && lod.pixels > 0 && std::isfinite(lod.pixels);
      lod.budget = std::strtoull(argv[++i], &end, 10);
      if (!pixelsOk || *end || !lod.budget || lod.budget > 0xffffffffu) {
        std::fprintf(stderr, "[cpu-raster] --splat-lod needs a positive size in pixels and a count in 1..4294967295\n");
        return 1;
      }
    }
    else if (a == "--camera" && i + 1 < argc) {
      std::ifstream file(argv[++i]);
      auto &host = opt.hostCamera.emplace();
      for (auto *matrix : {&host.view, &host.projection})
        for (float &value : matrix->m)
          if (!(file >> value) || !std::isfinite(value)) {
            std::fprintf(stderr, "[cpu-raster] --camera: %s needs 32 finite values\n", argv[i]);
            return 2;
          }
      if (!file.eof() && (file >> std::ws).peek() != EOF) {
        std::fprintf(stderr, "[cpu-raster] --camera: %s has more than 32 values\n", argv[i]);
        return 2;
      }
    }
    else if (a == "--samples" && i + 1 < argc) samples = std::atoi(argv[++i]);
    else if (a == "--frag" && i + 1 < argc) fragPath = argv[++i];
    else if (a == "--gentex" && i + 1 < argc) genTexDir = argv[++i];
    else if (a == "--headless") headless = true;
    else if (a == "--animate") animate = true;
    else if (a == "--fps" && i + 1 < argc) fps = std::atoi(argv[++i]);
    else if (a == "--duration" && i + 1 < argc) duration = std::atof(argv[++i]);
    else if (a == "--frames-dir" && i + 1 < argc) framesDir = argv[++i];
    else if (a == "-h" || a == "--help") {
      std::fputs(kUsage, stdout);
      return 0;
    } else if (!a.empty() && a[0] != '-') scenePath = a;
    else {
      std::fprintf(stderr, "[cpu-raster] unknown or incomplete option: %s\n%s", a.c_str(), kUsage);
      return 1;
    }
  }

  constexpr int kMaxImageSide = 16384;
  if (width < 1 || height < 1 || width > kMaxImageSide || height > kMaxImageSide) {
    std::fprintf(stderr, "[cpu-raster] -w/-H must be in 1..%d\n", kMaxImageSide);
    return 1;
  }

  if (samples != 1 && samples != 4) {
    std::fprintf(stderr, "[cpu-raster] --samples must be 1 or 4\n");
    return 1;
  }

  if (!genTexDir.empty()) return genTextures(genTexDir);
  if (scenePath.empty())
    scenePath = std::string(X3D_CPURASTER_ASSET_DIR) + "/raster_smoke.x3d";

  std::fprintf(stderr, "[cpu-raster] loading %s\n", scenePath.c_str());

  // glTF Inlines keep their images as data: urls for the texture resolver.
  const auto loaders = x3d::runtime::importer::assetResolversWithGltf(
      x3d::runtime::io::file::makeFileDocumentResolver(dirOf(scenePath)));
  x3d::runtime::X3DDocument doc;
  try {
    doc = x3d::codec::parseFile(scenePath, "", {}, loaders.proto, loaders.inlineScene);
  } catch (const std::exception &e) {
    std::fprintf(stderr, "[cpu-raster] parse failed: %s\n", e.what());
    return 1;
  }

  x3d::runtime::Scene &scene = doc.getScene();
  x3d::runtime::X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  for (const auto &w : doc.inlineWarnings)
    std::fprintf(stderr, "[cpu-raster] Inline '%s' not loaded: %s\n", w.inlineDEF.c_str(), w.detail.c_str());
  x3d::runtime::BridgeResult bridge = ctx.buildFrom(scene);
  if (!bridge.ok())
    std::fprintf(stderr, "[cpu-raster] scene bridge: %zu rejected route(s)\n",
                 bridge.rejected.size());

  // Built-in glyph font so Text nodes render as readable letters: its metrics
  // (with atlas UVs) go to the extractor, its atlas is bound in the glyph draw.
  cr::BuiltinFont font = cr::makeBuiltinFont();
  ex::MeshBuildOptions meshOpts;
  meshOpts.fontMetrics = font.metrics;
  const std::string sceneDir = dirOf(scenePath);
  cr::SceneFiles::Schemes schemes;
#ifdef X3D_CPURASTER_CURL
  schemes["http"] = schemes["https"] = x3d::runtime::io::curl::makeHttpResolver();
  schemes["ftp"] = x3d::runtime::io::curl::makeFtpResolver();
#endif
  cr::SceneFiles files(sceneDir, std::move(schemes), [](const std::string &url) {
    std::fprintf(stderr, "[cpu-raster] texture not loaded: %.200s\n", url.c_str());
  });
  const auto resolveTexture = [&files](const std::string &url, const std::string &base) {
    return files.texture(url, base);
  };
  // §31: ShaderPart urls load like textures; a program is valid when its
  // fragment stage compiles in the interpreter (else selection falls through).
  meshOpts.shaders.resolver = files.fetchFrom(sceneDir);
  meshOpts.shaders.validator = cr::interpreterShaderValidator();
#ifdef X3D_CPURASTER_SCRIPT
  std::optional<x3d::cli::ScriptLogs> scriptLogs;
#endif
  if (animate) {
    x3d::runtime::attachStandardRuntime(scene, ctx, nullptr, {}, {}, meshOpts.shaders);
#ifdef X3D_CPURASTER_SCRIPT
    const auto scripts = std::make_shared<x3d::runtime::ScriptSystem>(
        std::make_shared<x3d::runtime::QuickJsBackend>(), "x3d_cpu_raster", "4.1",
        x3d::runtime::io::file::makeFileResolver(sceneDir));
    scripts->setScene(&scene);
    scripts->setDocument(&doc);
    scripts->setProtoResolver(loaders.proto);
    scripts->setSceneFactory(x3d::codec::makeStringSceneFactory());
    x3d::runtime::ScriptSystem::attachTo(scripts, scene, ctx);
    scriptLogs.emplace(scripts.get(), [&](auto &&visit) { x3d::sdk::forEachNode(scene, visit); },
                       [](const X3DNode *n) { return n->getDEF(); });
    scriptLogs->print("load", std::cerr);
#else
    std::size_t inert = 0;
    x3d::sdk::forEachNode(scene, [&](X3DNode *n) { inert += n->nodeTypeName() == "Script"; });
    if (inert)
      std::fprintf(stderr, "[cpu-raster] built without a Script engine: %zu Script node(s) do nothing\n", inert);
#endif
  }
  std::optional<std::size_t> viewIndex;
  if (opt.hostCamera) {
    using namespace x3d::runtime;
    if (!animate) attachViewDependent(scene, ctx);
    const auto &host = *opt.hostCamera;
    const auto pose = host.view.tryInverse();
    if (!pose || !host.projection.tryInverse()) {
      std::fprintf(stderr, "[cpu-raster] --camera: a matrix has no inverse\n");
      return 2;
    }
    const ViewEye eye{pose->transformPoint({}), pose->transformDirection({0,1,0})};
    if (!ctx.setViewVolumes(std::array{host.projection * host.view}, std::array{eye},
                            ClipDepth::ZeroToOne, std::array{ViewPixels{width, height}})) {
      std::fprintf(stderr, "[cpu-raster] --camera: the matrices do not form a view volume\n");
      return 2;
    }
    viewIndex = 0;
  }
  ctx.setSurface({std::max(1, width), std::max(1, height)});
  ctx.tick(0.0); // resolve bindings + initial transforms/bounds.

  ex::SceneExtractor extractor(
      ctx, scene, meshOpts, ex::makeNullTextureResolver(), resolveTexture, sceneDir);
  ex::RenderDelta snap = extractor.fullSnapshot(viewIndex);
  const std::size_t items = extractor.itemCount();

  if (headless) {
    std::size_t firstVerts =
        items ? extractor.item(snap.added.front()).mesh->positions.size() : 0;
    std::size_t phong = 0, physical = 0, unlit = 0, transparent = 0, textured = 0;
    for (ex::RenderItemId id = 0; id < items; ++id) {
      const ex::RenderItem &it = extractor.item(id);
      switch (it.material.model) {
        case ex::MaterialModel::Phong: ++phong; break;
        case ex::MaterialModel::Physical: ++physical; break;
        case ex::MaterialModel::Unlit: ++unlit; break;
      }
      if (it.material.blended(it.mesh && it.mesh->colorsHaveAlpha))
        ++transparent;
      if (!it.material.textures.empty()) ++textured;
    }
    std::printf("render_items=%zu first_item_vertices=%zu phong=%zu physical=%zu "
                "unlit=%zu transparent=%zu textured=%zu\n",
                items, firstVerts, phong, physical, unlit, transparent, textured);
    if (items == 0) {
      std::fprintf(stderr, "[cpu-raster] NO render items extracted\n");
      return 1;
    }
    return 0;
  }

  opt.width = width;
  opt.height = height;
  opt.samples = samples;
  opt.glyphAtlas = &font.atlas;
  // §34.4.2: generated cube faces persist across --animate frames.
  cr::GeneratedCubeCache generatedCubes;
  opt.generatedCubes = &generatedCubes;

  // Scene-authored shaders: each item's selected ComposedShader/ProgramShader
  // (RenderItem::shaderProgram) runs its fragment stage in the interpreter.
  cr::AuthorShaderCache authorShaders;
  opt.authorShaderFor = authorShaders.hook();

  // --frag: compile an author GLSL fragment shader once and apply it to every
  // item via the interpreter, overriding scene-authored programs.
  cr::InterpretedProgram authorProg;
  bool haveAuthor = false;
  if (!fragPath.empty()) {
    std::string src = readTextFile(fragPath);
    if (src.empty()) {
      std::fprintf(stderr, "[cpu-raster] cannot read --frag %s\n", fragPath.c_str());
      return 1;
    }
    std::string err;
    if (!authorProg.compile(src, &err)) {
      std::fprintf(stderr, "[cpu-raster] GLSL compile error: %s\n", err.c_str());
      return 1;
    }
    haveAuthor = true;
    std::fprintf(stderr, "[cpu-raster] author fragment shader compiled (%s)\n",
                 fragPath.c_str());
  }

  if (haveAuthor) {
    opt.authorShaderFor =
        [&authorProg](const ex::RenderItem &it,
                      const std::vector<cr::EyeLight> &lights,
                      bool hasColors) -> cr::FragmentShader {
      return cr::makeInterpretedShader(authorProg, it.material, lights, hasColors);
    };
  }

  if (animate) {
    if (fps <= 0 || duration <= 0.0 || framesDir.empty()) {
      std::fprintf(stderr, "[cpu-raster] --animate needs --fps>0, --duration>0, "
                           "and --frames-dir <dir>\n");
      return 1;
    }
    if (framesDir.back() == '/') framesDir.pop_back(); // avoid "dir//frame_..."
    constexpr double kMaxFrames = 100000.0;
    const double frameCount = duration * fps;
    if (!std::isfinite(frameCount) || frameCount > kMaxFrames) {
      std::fprintf(stderr, "[cpu-raster] --animate: duration*fps must be finite and at most %.0f\n",
                   kMaxFrames);
      return 1;
    }
    const int nFrames = static_cast<int>(std::lround(frameCount));
    if (nFrames == 0) {
      std::fprintf(stderr, "[cpu-raster] --animate: duration*fps rounds to 0 "
                           "frames; nothing to render\n");
      return 1;
    }
    for (int f = 0; f < nFrames; ++f) {
      ctx.tick(static_cast<double>(f) / fps);
#ifdef X3D_CPURASTER_SCRIPT
      scriptLogs->print("frame " + std::to_string(f), std::cerr);
#endif
      extractor.fullSnapshot(viewIndex);
      cr::Framebuffer frame = cr::renderScene(ctx, extractor, opt);
      char suffix[32];
      std::snprintf(suffix, sizeof suffix, "/frame_%04d.ppm", f);
      const std::string p = framesDir + suffix;
      if (!frame.writePPM(p)) {
        std::fprintf(stderr, "[cpu-raster] failed to write %s\n", p.c_str());
        return 1;
      }
    }
    std::fprintf(stderr, "[cpu-raster] wrote %d frame(s) -> %s\n", nFrames,
                 framesDir.c_str());
    return 0;
  }

  auto &lod = cr::splat_detail::lod;
  if (lod.budget) {
    for (const auto id : snap.added) {
      const auto &item = extractor.item(id);
      if (item.mesh && item.mesh->splats && item.mesh->splats->count())
        lod.tree(item);
    }
  }
  const double prepared = lod.buildMs;
  const auto start = std::chrono::steady_clock::now();
  cr::Framebuffer fb = cr::renderScene(ctx, extractor, opt);
  const double elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  const double build = cr::splat_detail::lod.buildMs;
  std::fprintf(stderr, "[cpu-raster] hierarchy %.3f ms, render %.3f ms\n", build, elapsed - (build - prepared));
  if (cr::splat_detail::lod.budget)
    std::fprintf(stderr, "[cpu-raster] selected %zu splats\n", cr::splat_detail::lod.selected);
  // Dispatch by extension: PNG (default) via the vendored encoder, else PPM.
  auto endsWith = [&](const char *e) {
    const std::string s(e);
    return outPath.size() >= s.size() &&
           outPath.compare(outPath.size() - s.size(), s.size(), s) == 0;
  };
  const bool wrote = endsWith(".ppm") ? fb.writePPM(outPath) : fb.writePNG(outPath);
  if (!wrote) {
    std::fprintf(stderr, "[cpu-raster] failed to write %s\n", outPath.c_str());
    return 1;
  }
  std::fprintf(stderr, "[cpu-raster] rendered %zu item(s) -> %s (%dx%d)\n", items,
               outPath.c_str(), width, height);
  return 0;
}
