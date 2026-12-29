#include "Picture.hpp"

#include "AuthorShader.hpp"
#include "BuiltinFont.hpp"
#include "Framebuffer.hpp"
#include "ImageWrite.hpp"
#include "SceneFiles.hpp"
#include "SceneRender.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <optional>
#include <span>
#include <utility>

namespace x3d::cpuraster {

namespace {

std::string number(double v) {
  char text[32];
  std::snprintf(text, sizeof text, "%.3g", std::abs(v) < 1e-3 ? 0.0 : v);
  return text;
}

std::string point(const core::SFVec3f &p) {
  return number(p.x) + " " + number(p.y) + " " + number(p.z);
}

std::string shapesText(std::size_t n) {
  return n == 1 ? "the one shape" : n == 2 ? "both shapes" : "all " + std::to_string(n) + " shapes";
}

/// Where the scene's shapes are for the camera of their layer.
struct Census {
  std::size_t shapes = 0, inView = 0;
  std::size_t behind = 0, beyond = 0;          // behind the near plane, past an authored far plane
  std::size_t sizeless = 0;                    // without any extent
  bool elsewhere = false;                      // only layers without a viewport hold shapes
  std::size_t clear = 0, around = 0, unlit = 0; // of those in view
  rt::Aabb bounds;
};

Census census(const rt::X3DExecutionContext &ctx, ex::SceneExtractor &extractor,
              const runtime::SessionView &view, const PictureOptions &options) {
  Census out;
  auto passes = examples::planLayers(extractor, options.width, options.height,
                                     [](ex::RenderItemId) { return true; });
  for (auto &pass : passes) {
    const auto &camera = pass.layer.active ? view.camera : pass.layer.camera;
    const auto eye = camera.viewMatrix.inverse().transformPoint({0, 0, 0});
    const bool dark = pass.lights.empty() && pass.environmentLights.empty() && !pass.layer.headlight;
    for (const auto id : pass.items) {
      const auto &item = extractor.item(id);
      ++out.shapes;
      auto local = extractor.localBounds(id);
      if (local.empty) local = ctx.localBounds(item.geometry.node);
      if (local.empty) {
        ++out.sizeless;
        continue;
      }
      const auto world = local.transformed(item.worldTransform);
      out.bounds.unionWith(world);
      const auto seen = world.transformed(camera.viewMatrix);
      if (!ex::screenBox(world, camera, pass.region)) {
        out.behind += -seen.min.z < camera.nearPlane;
        continue;
      }
      if (camera.farLimited && -seen.max.z > camera.farPlane) {
        ++out.beyond;
        continue;
      }
      ++out.inView;
      out.clear += item.material.transparency >= 1;
      out.around += eye.x >= world.min.x && eye.x <= world.max.x && eye.y >= world.min.y &&
                    eye.y <= world.max.y && eye.z >= world.min.z && eye.z <= world.max.z;
      out.unlit += dark && item.material.model != ex::MaterialModel::Unlit;
    }
  }
  out.elsewhere = !out.shapes && extractor.itemCount() > 0;
  return out;
}

std::vector<std::string> whyEmpty(const Census &c, const runtime::SessionView &view, bool drew) {
  std::vector<std::string> out;
  if (c.elsewhere) {
    out.push_back("the viewport of the layer that holds the shapes has no area");
    return out;
  }
  if (!c.shapes) {
    out.push_back("the scene draws no shapes: it needs a Shape with geometry that is not switched "
                  "off, not scaled to zero and visible, in a Layer that is visible and in the order of "
                  "its LayerSet");
    return out;
  }
  const auto eye = view.camera.viewMatrix.inverse().transformPoint({0, 0, 0});
  const auto ahead = view.camera.viewMatrix.inverse().transformDirection({0, 0, -1});
  if (!c.inView) {
    const std::string all = shapesText(c.shapes);
    const std::string verb = c.shapes == 1 ? " is " : " are ";
    if (c.beyond == c.shapes)
      out.push_back(all + verb + "farther away than the view reaches, " + number(view.camera.farPlane) +
                    " (NavigationInfo visibilityLimit or the Viewpoint's farDistance)");
    else if (c.sizeless == c.shapes)
      out.push_back(all + (c.shapes == 1 ? " has" : " have") +
                    " no size: such as a ParticleSystem without live particles, or geometry without points");
    else if (c.behind == c.shapes)
      out.push_back(all + verb + "behind the camera");
    else
      out.push_back(all + verb + "outside the view");
    if (!c.bounds.empty)
      out.push_back("the camera is at " + point(eye) + " looking along " + point(ahead) +
                    "; the shapes lie between " + point(c.bounds.min) + " and " + point(c.bounds.max));
    return out;
  }
  if (c.clear == c.inView)
    out.push_back("every shape in view has transparency 1");
  if (drew) {
    out.push_back(c.unlit == c.inView
                      ? "no light reaches the shapes, so they are as dark as the background: the "
                        "headlight is off and there is no light node"
                      : "the shapes in view have the colour of the background");
  } else if (c.clear != c.inView) {
    if (c.around)
      out.push_back("the camera is inside a shape, whose back faces are not drawn while solid is TRUE");
    else
      out.push_back("the shapes in view draw no pixel: their faces point away and solid is TRUE (check "
                    "ccw, or set solid FALSE), they are smaller than a pixel, or an alphaMode MASK, a "
                    "ClipPlane or a Viewport cuts them away");
  }
  return out;
}

} // namespace

struct PictureMaker::Impl {
  BuiltinFont font = makeBuiltinFont();
  std::unique_ptr<SceneFiles> files;
  AuthorShaderCache shaders;
  GeneratedCubeCache cubes;
  RenderedTextureCache textures;
  std::vector<std::string> missing;
};

PictureMaker::PictureMaker() : impl_(std::make_unique<Impl>()) {}
PictureMaker::~PictureMaker() = default;

void PictureMaker::configure(runtime::SessionOptions &options, const std::string &sceneDir) {
  impl_->files = std::make_unique<SceneFiles>(
      sceneDir, SceneFiles::Schemes{},
      [this](const std::string &url) { impl_->missing.push_back(url); });
  options.meshOptions.fontMetrics = impl_->font.metrics;
  options.meshOptions.shaders.resolver = impl_->files->fetchFrom(sceneDir);
  options.meshOptions.shaders.validator = interpreterShaderValidator();
  if (!options.textureResolverWithBase)
    options.textureResolverWithBase = [this](const std::string &url, const std::string &base) {
      return impl_->files->texture(url, base);
    };
}

std::vector<std::string> PictureMaker::takeMissingTextures() {
  return std::exchange(impl_->missing, {});
}

Picture PictureMaker::draw(runtime::RuntimeSession &session, const runtime::SessionView &view,
                           const PictureOptions &options) {
  auto &ctx = session.context();
  // LOD levels and Billboards follow the camera of the picture. The volume goes
  // before the next tick, so VisibilitySensors keep to the scene's own view.
  const float aspect = static_cast<float>(options.width) / static_cast<float>(options.height);
  const rt::Mat4 toWorld = view.camera.viewMatrix.inverse();
  const runtime::ViewEye eye{toWorld.transformPoint({0, 0, 0}), toWorld.transformDirection({0, 1, 0})};
  const std::array volumes{ex::projection(view.camera, aspect) * view.camera.viewMatrix};
  const bool indexed =
      !ctx.viewCount() &&
      ctx.setViewVolumes(volumes, std::array{eye}, rt::ClipDepth::MinusOneToOne,
                         std::array{runtime::ViewPixels{options.width, options.height}});
  struct Restore {
    rt::X3DExecutionContext &ctx;
    bool active;
    ~Restore() { if (active) (void)ctx.setViewVolumes({}); }
  } restore{ctx, indexed};
  const auto delta = session.fullSnapshot(indexed ? std::optional<std::size_t>(0) : std::nullopt);

  RenderOptions render;
  render.width = options.width;
  render.height = options.height;
  render.samples = options.samples;
  render.camera = view.camera;
  render.camera->projection.reset();
  render.glyphAtlas = &impl_->font.atlas;
  render.generatedCubes = &impl_->cubes;
  render.renderedTextures = &impl_->textures;
  render.authorShaderFor = impl_->shaders.hook();
  auto &extractor = session.extractor();
  const Framebuffer frame = renderScene(ctx, extractor, render);
  render.backgroundOnly = true;
  const Framebuffer background = renderScene(ctx, extractor, render);

  Picture out;
  out.width = options.width;
  out.height = options.height;
  out.truncated = delta.truncated;
  out.rgba = frame.resolved();
  const auto plain = background.resolved();
  std::size_t changed = 0;
  for (std::size_t i = 0; i + 3 < out.rgba.size(); i += 4)
    changed += !std::equal(out.rgba.begin() + static_cast<std::ptrdiff_t>(i),
                           out.rgba.begin() + static_cast<std::ptrdiff_t>(i) + 3,
                           plain.begin() + static_cast<std::ptrdiff_t>(i));
  out.coverage = static_cast<double>(changed) /
                 (static_cast<double>(options.width) * static_cast<double>(options.height));
  const auto counted = census(ctx, extractor, view, options);
  out.shapes = counted.shapes;
  out.inView = counted.inView;
  if (out.empty()) {
    bool drew = false;
    for (int y = 0; y < frame.height() && !drew; ++y)
      for (int x = 0; x < frame.width() && !drew; ++x)
        for (int k = 0; k < frame.samples(); ++k) drew |= frame.sampleDepth(x, y, k) > 0;
    out.reasons = whyEmpty(counted, view, drew);
  }
  return out;
}

std::string Picture::png() const { return encodePngRGB(width, height, rgba.data()); }

} // namespace x3d::cpuraster
