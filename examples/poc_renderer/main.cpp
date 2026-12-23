// OpenGL consumer of the headless runtime extraction API.
// Usage: kUsage below (x3d_poc_renderer --help).

#include "detail/RendererDetail.hpp"
#include <GLFW/glfw3.h>

#include "Mat4.hpp"
#include "SceneExtractor.hpp"
#include "StbttFontLibrary.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "X3DSceneBridge.hpp"
#include "io/file/FileResolver.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

namespace {

using namespace poc::detail;

using x3d::runtime::Mat4;
using namespace x3d::core;
using namespace x3d::nodes;

const char *const kUsage =
    "usage: x3d_poc_renderer [options] [scene.x3d]\n"
    "  -w <px>, -H <px>         window and screenshot size (default 1280 x 720)\n"
    "  -o, --screenshot <file>  write a P6 PPM after three frames and exit\n"
    "  --animate <dir>          write frame_NNNN.ppm into an existing directory and exit\n"
    "  --fps <n>                frames per second with --animate (default 30)\n"
    "  --duration <s>           seconds to capture with --animate (default 4)\n"
    "  --front                  ignore the Viewpoint; view all from the front, down -Z\n"
    "  --pbr-shader <name>      fragment shader for PhysicalMaterial (default pbr.frag)\n"
    "  --headless               extract and print counts; no window or GL context\n"
    "  -h, --help               print this help\n"
    "With no scene argument the bundled assets/multishape.x3d is used.\n";

// Report GL errors and state diagnostics.
void APIENTRY glDebugCallback(GLenum source, GLenum type, GLuint id,
                              GLenum severity, GLsizei /*length*/,
                              const GLchar *message, const void * /*user*/) {
  if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return; // quiet the spam
  std::fprintf(stderr, "[GL] src=0x%x type=0x%x id=%u sev=0x%x: %s\n", source,
               type, id, severity, message);
}

void glfwErrorCallback(int code, const char *desc) {
  std::fprintf(stderr, "[GLFW] error %d: %s\n", code, desc);
}

// Map the X3D font families (SERIF / SANS / TYPEWRITER, §15.4.1) to TTF paths
// for the glyph atlas. Resolution order per family: env override
// (X3D_POC_FONT_SERIF/SANS/TYPEWRITER) -> bundled assets/fonts/ -> a few common
// system locations. Only families whose file exists are added; an empty map
// leaves the SDK's monospace stub in place (Text falls back to blank cells).
std::map<std::string, std::string> resolveFontFaces() {
  // Bundled Liberation faces (third_party/fonts/, shared with the SDK text
  // tests; SIL OFL). X3D_POC_FONT_DIR overrides the directory; each family also
  // takes a per-family env override (X3D_POC_FONT_SERIF/SANS/TYPEWRITER).
  const char *dirEnv = std::getenv("X3D_POC_FONT_DIR");
  const std::string dir = std::string(dirEnv && *dirEnv ? dirEnv : X3D_POC_FONT_DIR) + "/";
  struct Fam { const char *key; const char *env; const char *file; };
  const Fam fams[] = {
    {"SERIF", "X3D_POC_FONT_SERIF", "LiberationSerif-Regular.ttf"},
    {"SANS", "X3D_POC_FONT_SANS", "LiberationSans-Regular.ttf"},
    {"TYPEWRITER", "X3D_POC_FONT_TYPEWRITER", "LiberationMono-Regular.ttf"},
  };
  const auto exists = [](const std::string &p) {
    std::ifstream f(p, std::ios::binary);
    return static_cast<bool>(f);
  };
  std::map<std::string, std::string> out;
  for (const Fam &fam : fams) {
    if (const char *e = std::getenv(fam.env); e && exists(e)) { out[fam.key] = e; continue; }
    if (const std::string a = dir + fam.file; exists(a)) out[fam.key] = a;
  }
  return out;
}

} // namespace

bool poc::detail::loadFonts(x3d::runtime::io::stbtt::StbttFontLibrary &fonts,
                            ex::SceneExtractor &extractor) {
  if (!fonts.update(extractor.fontLibraries())) return false;
  for (const auto &diag : fonts.diagnostics())
    std::fprintf(stderr, "[poc] FontLibrary '%s': no font loaded from its url\n",
                 diag.nodeDEF.c_str());
  extractor.invalidateText();
  return true;
}

int main(int argc, char **argv) {
  // 0. Arguments. X3D_POC_PBR_SHADER is the default of --pbr-shader.
  bool headless = false;
  std::string scenePath;
  RenderOptions options;
  if (const char *e = std::getenv("X3D_POC_PBR_SHADER"); e && *e) options.pbrShaderName = e;
  int windowWidth = 1280, windowHeight = 720;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--headless") headless = true;
    else if (a == "--front") options.frontView = true;
    else if ((a == "--screenshot" || a == "-o") && i + 1 < argc) options.screenshotPath = argv[++i];
    else if (a == "-w" && i + 1 < argc) windowWidth = std::atoi(argv[++i]);
    else if (a == "-H" && i + 1 < argc) windowHeight = std::atoi(argv[++i]);
    else if (a == "--animate" && i + 1 < argc) { options.animate = true; options.framesDir = argv[++i]; }
    else if (a == "--fps" && i + 1 < argc) options.animFps = std::atoi(argv[++i]);
    else if (a == "--duration" && i + 1 < argc) options.animDuration = std::atof(argv[++i]);
    else if (a == "--pbr-shader" && i + 1 < argc) options.pbrShaderName = argv[++i];
    else if (a == "-h" || a == "--help") {
      std::fputs(kUsage, stdout);
      return 0;
    } else if (!a.empty() && a[0] != '-' && scenePath.empty()) scenePath = a;
    else {
      std::fprintf(stderr, "[poc] unknown or incomplete option: %s\n%s", a.c_str(), kUsage);
      return 1;
    }
  }
  const double animFrames = options.animDuration * options.animFps;
  if (options.animate && (options.animFps < 1 || !(animFrames >= 0.5 && animFrames <= 100000))) {
    std::fprintf(stderr, "[poc] --animate needs --fps and --duration that give 1 to 100000 frames\n");
    return 1;
  }
  if (scenePath.empty())
    scenePath = std::string(X3D_POC_ASSET_DIR) + "/multishape.x3d";

  // 1. Parse the scene and bring up the runtime context (SDK side).
  std::fprintf(stderr, "[poc] loading %s\n", scenePath.c_str());

  x3d::runtime::X3DDocument doc;
  try {
    doc = x3d::codec::parseFile(scenePath);
  } catch (const std::exception &e) {
    std::fprintf(stderr, "[poc] parse failed: %s\n", e.what());
    return 1;
  }

  x3d::runtime::Scene &scene = doc.getScene();
  x3d::runtime::X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  // Report rejected routes before drawing the remaining scene.
  x3d::runtime::BridgeResult bridge = ctx.buildFrom(scene);
  if (!bridge.ok()) {
    std::fprintf(stderr,
                 "[poc] scene bridge reported %zu rejected route(s):\n",
                 bridge.rejected.size());
    for (const auto &r : bridge.rejected)
      std::fprintf(stderr, "  - %s\n", r.reason.c_str());
    // Non-fatal for the PoC: rejected ROUTEs only drop animation, geometry
    // still renders. Log loudly and continue.
  } else {
    std::fprintf(stderr, "[poc] scene bridge ok (%zu route(s) added)\n",
                 bridge.routesAdded);
  }

  ctx.tick(0.0); // resolve bindings + initial transforms/bounds.

  // Decode scene-relative image files once and retain the resolved pixels.
  // A url is relative to its own document, which may be an Inline elsewhere.
  const std::string sceneDir = dirOf(scenePath);
  const auto resolveTexture = [&sceneDir](const std::string &url, const std::string &base) {
    return makeLocalTextureResolver(base.empty() ? sceneDir : base)(url);
  };

  // bake a glyph atlas (stb_truetype, via the SDK's x3d_stbtt io module)
  // and wire it into the FontMetrics seam so Text renders real letterforms.
  // FontLibrary fonts (X3D 4.1) load relative to their document and join the
  // atlas; the atlas is rebaked and uploaded again when they arrive. The CPU
  // bake needs no GL; the atlas texture is uploaded later (GL path only).
  x3d::runtime::io::stbtt::StbttFontLibrary fonts(
      resolveFontFaces(),
      ex::resourceResolverFrom(ex::AssetResolverWithBase(
          [sceneDir](const std::string &url, ex::AssetKind kind, const std::string &base) {
            return makeLocalFileResolver(base.empty() ? sceneDir : base)(url, kind);
          })),
      64);
  ex::MeshBuildOptions meshOptions;
  meshOptions.fontMetrics = fonts.metrics();
  // §31: authored shaders are selected against this GL context's compiler.
  auto glReady = std::make_shared<bool>(false);
  meshOptions.shaders.resolver = x3d::runtime::io::file::makeFileResolver(dirOf(scenePath));
  meshOptions.shaders.validator = makeGlShaderValidator(glReady);
  ex::SceneExtractor extractor(ctx, scene, meshOptions, ex::makeNullTextureResolver(),
                               resolveTexture, sceneDir);

  // Extract diagnostics without creating a GL context or opening a display.
  // Load the scene's FontLibrary fonts; Text is laid out in them on the next
  // delta (after a fullSnapshot, the following one).
  if (headless) {
    ex::RenderDelta snap = extractor.fullSnapshot();
    if (loadFonts(fonts, extractor)) snap = extractor.fullSnapshot();
    std::size_t items = extractor.itemCount();
    std::size_t firstVerts =
        items ? extractor.item(snap.added.front()).mesh->positions.size() : 0;
    std::fprintf(stderr,
                 "[poc] headless: %zu render item(s); item[0] has %zu vertices\n",
                 items, firstVerts);
    for (ex::RenderItemId id : snap.added) {
      const auto &it = extractor.item(id);
      if (it.skin)
        std::fprintf(stderr, "[poc] headless skin %u: corners=%zu normal indices=%zu influences=%zu displacers=%zu\n",
                     static_cast<unsigned>(id), it.mesh->sourceCoordIndex.size(),
                     it.mesh->sourceNormalIndex.size(), it.skin->binding->influences.size(),
                     it.skin->binding->displacers.size());
    }

    // Count shared geometry with distinct per-path transforms.
    std::unordered_map<const X3DNode *, std::vector<ex::RenderItemId>> byGeomNode;
    for (ex::RenderItemId id = 0; id < items; ++id)
      byGeomNode[extractor.item(id).geometry.node].push_back(id);
    std::size_t sharedDistinct = 0; // geom nodes with >=2 placements at distinct xforms.
    for (const auto &kv : byGeomNode) {
      if (kv.second.size() < 2) continue;
      const Mat4 &m0 = extractor.item(kv.second.front()).worldTransform;
      for (std::size_t i = 1; i < kv.second.size(); ++i) {
        if (extractor.item(kv.second[i]).worldTransform.m !=
            m0.m) { // column-major array compare
          ++sharedDistinct;
          break;
        }
      }
    }

    // Count base-color/diffuse textures with usable texture coordinates.
    std::size_t texturedItems = 0;
    for (ex::RenderItemId id = 0; id < items; ++id) {
      const ex::RenderItem &it = extractor.item(id);
      if (it.mesh->texcoords.empty()) continue;
      for (const ex::TextureRef &t : it.material.textures) {
        if (t.slot == ex::TextureRef::Slot::BaseColor ||
            t.slot == ex::TextureRef::Slot::Diffuse) {
          ++texturedItems;
          break;
        }
      }
    }
    std::fprintf(stderr, "[poc] headless: textured_items=%zu\n", texturedItems);

    // Count URL textures with decoded pixels; inline textures bypass the resolver.
    std::size_t resolvedTextures = 0;
    for (ex::RenderItemId id = 0; id < items; ++id) {
      for (const ex::TextureRef &t : extractor.item(id).material.textures) {
        if (t.source == ex::TextureRef::Source::Url &&
            t.resolvedPixels.ready() && !t.resolvedPixels.pixels->rgba.empty())
          ++resolvedTextures;
      }
    }
    std::fprintf(stderr, "[poc] headless: resolved_textures=%zu\n",
                 resolvedTextures);

    std::size_t glyphMeshItems = 0;
    for (ex::RenderItemId id = 0; id < items; ++id)
      if (extractor.item(id).mesh->isGlyphMesh) ++glyphMeshItems;
    std::fprintf(stderr, "[poc] headless: glyph_mesh_items=%zu\n",
                 glyphMeshItems);
    // §23.4.4: reserve a slot for the headlight independently of authored lights.
    bool headlightOn = true;
    if (const X3DNode *nav = ctx.boundNavigationInfo())
      headlightOn =
          x3d::runtime::geombounds::getField<bool>(*nav, "headlight", true);
    std::vector<ex::LightDesc> lights = extractor.lights();
    std::size_t directional = 0;
    for (const auto &L : lights)
      if (L.type == ex::LightDesc::Type::Directional) ++directional;
    const std::size_t lightCap =
        headlightOn ? static_cast<std::size_t>(kMaxLights - 1)
                    : static_cast<std::size_t>(kMaxLights);
    const std::size_t litLights =
        std::min(lights.size(), lightCap) + (headlightOn ? 1u : 0u);
    bool firstHasNormals =
        items ? extractor.item(snap.added.front()).mesh->hasNormals : false;
    SFColorRGBA c0 =
        items ? extractor.item(snap.added.front()).material.toRGBA()
              : SFColorRGBA{0, 0, 0, 0};

    std::size_t transparentItems = 0;
    for (ex::RenderItemId id = 0; id < items; ++id) {
      const ex::RenderItem &item = extractor.item(id);
      if (item.material.blended(item.mesh && item.mesh->colorsHaveAlpha))
        ++transparentItems;
    }
    std::fprintf(stderr,
                 "[poc] headless lit: headlight=%s directional_lights=%zu authored_lights=%zu "
                 "effective_lit_lights=%zu item[0] hasNormals=%s "
                 "diffuse=rgba(%.2f,%.2f,%.2f,%.2f) transparent_items=%zu\n",
                 headlightOn ? "true" : "false", directional, lights.size(), litLights,
                 firstHasNormals ? "true" : "false", c0.r, c0.g, c0.b, c0.a,
                 transparentItems);

    std::printf("render_items=%zu first_item_vertices=%zu shared_geom_distinct_xform=%zu "
                "lit_lights=%zu first_item_normals=%d transparent_items=%zu "
                "resolved_textures=%zu glyph_mesh_items=%zu\n",
                items, firstVerts, sharedDistinct, litLights,
                firstHasNormals ? 1 : 0, transparentItems, resolvedTextures,
                glyphMeshItems);
    if (items == 0) {
      std::fprintf(stderr, "[poc] headless: NO render items extracted\n");
      return 1;
    }
    return 0;
  }

  // 2. GLFW + GL core-3.3 context (Wayland-native, X11/XWayland fallback).
  glfwSetErrorCallback(glfwErrorCallback);
  const char *osmesa = std::getenv("X3D_POC_OSMESA");
  const bool offscreen = (!options.screenshotPath.empty() || options.animate) && osmesa && std::string_view(osmesa) == "1";
  if (offscreen) glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_NULL);
  if (!glfwInit()) {
    std::fprintf(stderr, "[poc] glfwInit failed\n");
    return 1;
  }

  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, offscreen ? GLFW_FALSE : GLFW_TRUE);
  if (offscreen) glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_OSMESA_CONTEXT_API);
  glfwWindowHint(GLFW_DEPTH_BITS, 24);
  glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);

  windowWidth = std::clamp(windowWidth, 1, 8192);
  windowHeight = std::clamp(windowHeight, 1, 8192);
  GLFWwindow *win =
      glfwCreateWindow(windowWidth, windowHeight, "x3d-cpp PoC renderer", nullptr, nullptr);
  if (!win) {
    std::fprintf(stderr, "[poc] glfwCreateWindow failed\n");
    glfwTerminate();
    return 1;
  }
  glfwMakeContextCurrent(win);
  // vsync on for interactive use; OFF for the --screenshot acceptance path so a
  // GPU swap chain under a headless X server (Xvfb) does not block on vblank.
  glfwSwapInterval((options.screenshotPath.empty() && !options.animate) ? 1 : 0);

  if (!gladLoadGL(reinterpret_cast<GLADloadfunc>(glfwGetProcAddress))) {
    std::fprintf(stderr, "[poc] gladLoadGL failed\n");
    glfwDestroyWindow(win);
    glfwTerminate();
    return 1;
  }
  *glReady = true; // Author shaders validate by compiling in this context.
  {
    GLint units = 0;
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &units);
    if (units <= kEnvSpecularUnit + kMaxEnvLights - 1) gMaxStages = 4;
    gAmbientShininessUnits = units > kShininessUnit;
    if (units <= kCubeUnits[3]) gMaxCubes = 1; // The cube bank keeps unit 12 only.
  }
  // aFogDepth's value wherever the attribute array is off: no authored depth.
  glVertexAttrib1f(12, -1.0f);
  std::fprintf(stderr, "[poc] GL_VERSION  : %s\n", glGetString(GL_VERSION));
  std::fprintf(stderr, "[poc] GL_RENDERER : %s\n", glGetString(GL_RENDERER));

  // GL_KHR_debug callback (if the driver granted a debug context).
  GLint flags = 0;
  glGetIntegerv(GL_CONTEXT_FLAGS, &flags);
  if (flags & GL_CONTEXT_FLAG_DEBUG_BIT) {
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback(glDebugCallback, nullptr);
    glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, nullptr,
                          GL_TRUE);
    std::fprintf(stderr, "[poc] GL_KHR_debug callback installed\n");
  }

  return runRenderer(win, scene, ctx, extractor, meshOptions, fonts,
                     scenePath, sceneDir, options);
}
