// Headless CPU rasterizer for extracted X3D scenes.
// --frag runs an author GLSL fragment shader through the interpreter.
//
// Usage: kUsage below (x3d_cpu_raster --help).

#include "GeometryBounds.hpp"
#include "RenderItem.hpp"
#include "SceneExtractor.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "X3DSceneBridge.hpp"
#include "io/file/FileResolver.hpp"
#ifdef X3D_CPURASTER_CURL
#include "HttpResolver.hpp"
#include "SchemeRouter.hpp"
#endif

#include "cpuraster/AuthorShader.hpp"
#include "cpuraster/BuiltinFont.hpp"
#include "cpuraster/Framebuffer.hpp"
#include "cpuraster/GlslInterpreter.hpp"
#include "cpuraster/MaterialShader.hpp"
#include "cpuraster/ProceduralTexture.hpp"
#include "cpuraster/SceneRender.hpp"
#include "cpuraster/glsl.hpp"

#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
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
    "  --samples <1|4>        samples per pixel; 4 is 4x multisample antialiasing\n"
    "  --splat-lod <px>       merge splats up to this projected diameter (default off)\n"
    "  --splat-budget <n>     cap splats per layer or capture view (default unlimited)\n"
    "  --frag <file.glsl>     run an author fragment shader through the interpreter\n"
    "  --headless             extract and self-check only; print counts, no image\n"
    "  --animate              render frames over time into --frames-dir\n"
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
  double splatPixels = 0;
  std::size_t splatBudget = std::numeric_limits<std::size_t>::max();

  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if ((a == "-o" || a == "--out") && i + 1 < argc) outPath = argv[++i];
    else if ((a == "-w" || a == "--width") && i + 1 < argc) width = std::atoi(argv[++i]);
    else if ((a == "-H" || a == "--height") && i + 1 < argc) height = std::atoi(argv[++i]);
    else if (a == "--samples" && i + 1 < argc) samples = std::atoi(argv[++i]);
    else if ((a == "--splat-lod" || a == "--splat-budget") && i + 1 < argc) {
      const std::string value = argv[++i];
      const auto number = [&](auto &out) {
        const char *end = value.data() + value.size();
        const auto result = std::from_chars(value.data(), end, out);
        return result.ec == std::errc{} && result.ptr == end;
      };
      if (a == "--splat-lod" ? !number(splatPixels) || !std::isfinite(splatPixels) || splatPixels < 0
                             : !number(splatBudget) || !splatBudget) {
        std::fprintf(stderr, "[cpu-raster] invalid %s: %s\n", a.c_str(), value.c_str());
        return 1;
      }
    }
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

  x3d::runtime::X3DDocument doc;
  try {
    doc = x3d::codec::parseFile(scenePath);
  } catch (const std::exception &e) {
    std::fprintf(stderr, "[cpu-raster] parse failed: %s\n", e.what());
    return 1;
  }

  x3d::runtime::Scene &scene = doc.getScene();
  x3d::runtime::X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  x3d::runtime::BridgeResult bridge = ctx.buildFrom(scene);
  if (!bridge.ok())
    std::fprintf(stderr, "[cpu-raster] scene bridge: %zu rejected route(s)\n",
                 bridge.rejected.size());

  // Built-in glyph font so Text nodes render as readable letters: its metrics
  // (with atlas UVs) go to the extractor, its atlas is bound in the glyph draw.
  cr::BuiltinFont font = cr::makeBuiltinFont();
  ex::MeshBuildOptions meshOpts;
  meshOpts.fontMetrics = font.metrics;
  // Texture resolver: procedural images and stb-decoded local/fetched bytes.
  ex::AssetResolver fetch;
  auto file = x3d::runtime::io::file::makeFileResolver(dirOf(scenePath));
#ifdef X3D_CPURASTER_CURL
  auto http = x3d::runtime::io::curl::makeHttpResolver();
  fetch =
      ex::makeSchemeRouter({{"file", file},
                            {"http", http},
                            {"https", http},
                            {"ftp", x3d::runtime::io::curl::makeFtpResolver()}},
                           file);
#endif
  // §31: ShaderPart urls load like textures; a program is valid when its
  // fragment stage compiles in the interpreter (else selection falls through).
  meshOpts.shaders.resolver = fetch ? fetch : file;
  meshOpts.shaders.validator = cr::interpreterShaderValidator();
  if (animate)
    x3d::runtime::attachStandardRuntime(scene, ctx, nullptr, {}, {}, meshOpts.shaders);
  ctx.setSurface({std::max(1, width), std::max(1, height)});
  ctx.tick(0.0); // resolve bindings + initial transforms/bounds.

  ex::SceneExtractor extractor(
      ctx, scene, meshOpts, cr::makeTextureResolver(dirOf(scenePath), fetch));
  ex::RenderDelta snap = extractor.fullSnapshot();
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

  cr::RenderOptions opt;
  opt.width = width;
  opt.height = height;
  opt.samples = samples;
  std::optional<cr::SplatLod> splatLod;
  if (splatPixels > 0 || splatBudget != std::numeric_limits<std::size_t>::max())
    splatLod.emplace(splatPixels, splatBudget);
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
      extractor.fullSnapshot();
      if (splatLod) splatLod->beginFrame();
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

  cr::Framebuffer fb = cr::renderScene(ctx, extractor, opt);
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
