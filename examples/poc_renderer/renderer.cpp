// Advances the scene and schedules its on-screen and off-screen passes.
#include "detail/FrameDetail.hpp"
#include <GLFW/glfw3.h>

#include "../LayerRender.hpp"
#include "MediaTimeSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"
#include "input.hpp"

#include <cstddef>
#include <cstdio>
#include <fstream>

namespace poc::detail {

void setRegion(const ex::ViewportRegion &region) {
  glViewport(region.x, region.y, region.width, region.height);
  glScissor(region.x, region.y, region.width, region.height);
}

GLuint CubeTextures::generatedCubeTex(const void *node) const {
  auto found = generatedCubes.find(node);
  return found == generatedCubes.end() ? 0 : found->second.tex;
}

namespace {

using x3d::runtime::Mat4;
using x3d::runtime::Aabb;
using namespace x3d::core;

namespace render = x3d::examples;
using ex::lookAt;

// Read the current framebuffer back and write a binary PPM (P6). Used by the
// --screenshot acceptance path so the GL output is captured directly from the
// driver (glReadPixels), independent of the window system's root-pixmap readback
// — which a GPU swap chain under Xvfb does not expose. GL origin is bottom-left,
// so flip rows to top-down for the PPM.
bool writeFramebufferPPM(const std::string &path, int w, int h) {
  if (w <= 0 || h <= 0) return false;
  std::vector<unsigned char> px(static_cast<std::size_t>(w) * h * 3);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
  std::ofstream out(path, std::ios::binary);
  if (!out) return false;
  out << "P6\n" << w << " " << h << "\n255\n";
  for (int row = h - 1; row >= 0; --row) // flip bottom-up GL -> top-down PPM.
    out.write(reinterpret_cast<const char *>(
                  px.data() + static_cast<std::size_t>(row) * w * 3),
              static_cast<std::streamsize>(w) * 3);
  return static_cast<bool>(out);
}

} // namespace

int runRenderer(GLFWwindow *win, x3d::runtime::Scene &scene,
                x3d::runtime::X3DExecutionContext &ctx, ex::SceneExtractor &extractor,
                ex::MeshBuildOptions &meshOptions, x3d::runtime::io::stbtt::StbttFontLibrary &fonts,
                const std::string &scenePath, const std::string &sceneDir,
                const RenderOptions &options) {
  const bool uiEnabled = options.screenshotPath.empty() && !options.animate;

  // The context needs physical framebuffer dimensions before extracting layout frames.
  auto updateSurface = [&] {
    int width = 0, height = 0;
    float scaleY = 1.0f;
    glfwGetFramebufferSize(win, &width, &height);
    glfwGetWindowContentScale(win, nullptr, &scaleY);
    ctx.setSurface({width, height, scaleY * (96.0f / 72.0f)});
  };
  updateSurface();

  // Light up the full behavior runtime (TimeSensor clock, interpolators,
  // followers, event utilities, view-dependent, key sensors, viewpoint bind) so
  // authored animation/sensors actually run — then add the interactive systems.
  meshOptions.shaders.compiler = compileAuthorStage;
  x3d::runtime::attachStandardRuntime(scene, ctx, nullptr, {}, {}, meshOptions.shaders);
  auto navSys = x3d::runtime::attachInteraction(
      scene, ctx, {.pointingSensors = true, .anchors = true, .navigation = true});
  InputBridge input(ctx, win, navSys);
  std::vector<render::LayerPass> passes;
  int lastWidth = 0, lastHeight = 0;

  Diagnostics diagnostics;
  if (uiEnabled) diagnostics.init(win);

  // 3. Shaders.
  //   phongProg (lit.vert / lit.frag) — Blinn-Phong + textures + normal-map.
  //   unlitProg (unlit.vert / unlit.frag) — lines/points/normal-less.
  //   pbrProg (lit.vert / pbr.frag) — metallic-roughness analytic BRDF.
  //   authorProg — compiled on demand per ComposedShader (cached by source hash).
  const std::string shaderDir = X3D_POC_SHADER_DIR;

  GlyphAtlas glyphAtlas;
  DrawPrograms programs;
  programs.initPhong(shaderDir, glyphAtlas, fonts);
  SplatPass splats(shaderDir);
  VolumePass volumes(shaderDir);
  BoxPass boxes(shaderDir);
  ShadowMaps shadows;
  programs.initUnlitAndPbr(shaderDir, options, shadows);
  Background background(shaderDir);

  // 4. Extract once (frame-0 full snapshot) and upload each GeomId once.
  //
  // The GpuMesh cache is keyed by GeomId (node* + contentVersion). Several
  // RenderItems (e.g. a DEF'd Shape USE'd under two Transforms) legitimately
  // share one GeomId — they upload once and instance N times, each with its own
  // per-path model uniform. We refcount by GeomId so a GpuMesh is GC'd only when
  // the last item referencing it leaves the scene (delta.removed), and a geometry
  // content change (delta.updatedGeometry bumps contentVersion -> a new GeomId
  // key) re-extracts + re-uploads under the new key while the stale key is GC'd.
  GpuMeshes gpuMeshes;
  std::unordered_map<ex::GeomId, int, ex::GeomIdHash> meshRefs;
  GpuSkins gpuSkins;

  auto acquireMesh = [&](const ex::RenderItem &it) {
    if (gpuMeshes.find(it.geometry) == gpuMeshes.end())
      gpuMeshes.emplace(it.geometry, uploadMesh(*it.mesh));
    ++meshRefs[it.geometry];
  };
  // §40 particles: a per-item CPU mesh like a skin's reference fallback,
  // re-expanded every frame (refreshParticles), sprites facing `view`'s camera.
  auto particleSkin = [&](ex::RenderItemId id, const Mat4 &view) {
    const Mat4 cameraToWorld = view.inverse();
    return uploadSkin(extractor.item(id),
                      extractor.particleMesh(id, cameraToWorld.transformDirection({1, 0, 0}),
                                             cameraToWorld.transformDirection({0, 1, 0})),
                      true);
  };
  auto acquireSkin = [&](ex::RenderItemId id) {
    const auto &it = extractor.item(id);
    if (it.particles) {
      gpuSkins.emplace(id, particleSkin(id, Mat4::identity()));
      return;
    }
    if (!it.skin) return;
    // Joint displacers add offsets after skinning; those skins use the
    // reference CPU mesh. Everything else skins on the GPU.
    bool fallback = !it.skin->binding->displacers.empty() ||
                    it.mesh->sourceCoordIndex.size() != it.mesh->positions.size();
    ex::MeshData bindMesh = *it.mesh;
    if (!fallback) {
      const auto &binding = *it.skin->binding;
      for (std::size_t i = 0; i < bindMesh.positions.size(); ++i) {
        auto source = it.mesh->sourceCoordIndex[i];
        if (source < binding.bindPositions.size())
          bindMesh.positions[i] = binding.bindPositions[source];
        // Authored bind normal when present; otherwise keep the normal the
        // mesh builder generated for the bind pose.
        if (i < it.mesh->sourceNormalIndex.size() && i < bindMesh.normals.size()) {
          auto normal = it.mesh->sourceNormalIndex[i];
          if (normal < binding.bindNormals.size())
            bindMesh.normals[i] = binding.bindNormals[normal];
        }
      }
    }
    GpuSkin skin = uploadSkin(it, fallback ? extractor.deformedMesh(id) : bindMesh, fallback);
    if (!fallback) updateSkinPose(skin, it, ctx.geoProjection());
    gpuSkins.emplace(id, skin);
    std::fprintf(stderr, "[poc] skin item %u: %s, %zu influences\n",
                 static_cast<unsigned>(id), fallback ? "CPU reference" : "GPU palette",
                 it.skin->binding->influences.size());
  };
  // Drop one reference to a GeomId; delete the GpuMesh when it hits zero.
  auto releaseMesh = [&](const ex::GeomId &gid) {
    auto rit = meshRefs.find(gid);
    if (rit == meshRefs.end()) return;
    if (--rit->second <= 0) {
      meshRefs.erase(rit);
      auto mit = gpuMeshes.find(gid);
      if (mit != gpuMeshes.end()) {
        glDeleteVertexArrays(1, &mit->second.vao);
        glDeleteBuffers(1, &mit->second.vbo);
        glDeleteBuffers(1, &mit->second.ebo);
        gpuMeshes.erase(mit);
      }
    }
  };

  // Per-item GeomId shadow: the GeomId each RenderItemId currently references on
  // the GPU. delta() reports changed ids, not their previous GeomId, so we track
  // it consumer-side to know which GpuMesh to release on a content bump / removal.
  std::unordered_map<ex::RenderItemId, ex::GeomId> itemGeom;

  ex::RenderDelta snapshot = extractor.fullSnapshot();
  for (ex::RenderItemId id : snapshot.added) {
    const ex::RenderItem &it = extractor.item(id);
    acquireMesh(it);
    acquireSkin(id);
    itemGeom[id] = it.geometry;
  }
  std::fprintf(stderr, "[poc] extracted %zu render item(s), %zu unique mesh(es)\n",
               extractor.itemCount(), gpuMeshes.size());

  auto boundsRevision = ctx.sceneTopologyRevision();
  Aabb sceneBounds = ctx.layerIndex().layerSet() ? Aabb{} : extractor.sceneWorldBounds();
  auto fitCamera = [&](ex::CameraDesc &camera) {
    // Straight-on front for --front (matches NIST front view); otherwise a 3/4
    // angle that reveals depth for the default "no Viewpoint" framing.
    const SFVec3f dir = options.frontView ? SFVec3f{0.0f, 0.0f, 1.0f} : SFVec3f{0.45f, 0.35f, 1.0f};
    camera.viewMatrix = ex::fitCamera(sceneBounds, camera.fieldOfView, dir, 1.25f).viewMatrix;
  };


  // A 1x1 opaque-white texture bound to unit 0 whenever a draw has no real
  // texture. The lit shader statically samples uTexture (guarded at runtime by
  // uHasTexture), and GL's debug validation flags a sampler whose bound texture
  // is incomplete/zero even when that branch is skipped — so keep unit 0 always
  // complete to silence the "no defined base level" warning flood. White means a
  // stray sample (shouldn't happen) is a no-op multiply.
  GLuint whiteTex = 0;
  glGenTextures(1, &whiteTex);
  glBindTexture(GL_TEXTURE_2D, whiteTex);
  const unsigned char kWhitePixel[4] = {255, 255, 255, 255};
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, kWhitePixel);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glBindTexture(GL_TEXTURE_2D, 0);

  glEnable(GL_DEPTH_TEST);
  // let the unlit vertex shader size GL_POINTS (PointSet) via gl_PointSize.
  glEnable(GL_PROGRAM_POINT_SIZE);
  // Culling is per-draw, driven by MeshData.ccw/solid (set in the draw
  // loop). Leave it disabled here as the default state; each draw enables/disables
  // and picks the front-face winding for its own mesh.
  glDisable(GL_CULL_FACE);


  // the consumer's asset resolver (local-file, relative to the scene dir)
  // and a URL/inline-keyed GL texture cache. Both live outside the SDK; the SDK
  // surfaced only URLs/inline-pixels. A future async/http backend would swap in
  // a resolver that returns Pending without blocking the frame.
  MaterialTextures textures{makeLocalFileResolver(sceneDir, sceneDir), {}, {}, {}, whiteTex};
  background.uploadTransparentTexture();
  auto &movieState = textures.movieState;
  movieState.rootBase = sceneDir;
  movieState.context = &ctx;
  movieState.timing = ctx.findSystem<x3d::runtime::MediaTimeSystem>();

  // 5. Render loop.
  double t0 = glfwGetTime();
  double lastFrameClock = t0;
  int frameNo = 0;
  int animFrame = 0;
  int exitCode = 0;
  const int animTotal = static_cast<int>(options.animDuration * options.animFps + 0.5);
  CubeTextures cubes;
  auto &generatedCubes = cubes.generatedCubes;
  auto &generatedIrradiance = cubes.generatedIrradiance;
  GLuint generatedFbo = 0, generatedDepth = 0;
  int generatedDepthSize = 0;
  // Draw one cube: six size x size views with a pi/2 field of view from its
  // world origin along the world axes (ADR-0108), without the Shapes that use
  // the cube.
  auto renderCube = [&](auto &renderView, const render::LayerPass &pass,
                        const ex::GeneratedCubeMapDesc &gen, bool srgb) {
    CubeTextures::GeneratedCube &cube = generatedCubes[gen.node];
    const int size = render::renderTargetSide(gen.size);
    if (!cube.tex || cube.size != size || cube.srgb != srgb) {
      if (cube.tex) glDeleteTextures(1, &cube.tex);
      glGenTextures(1, &cube.tex);
      glBindTexture(GL_TEXTURE_2D_ARRAY, cube.tex);
      glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8,
                   size, size, 6, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
      glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      cube.size = size;
      cube.srgb = srgb;
    }
    if (!generatedFbo) glGenFramebuffers(1, &generatedFbo);
    if (!generatedDepth) glGenRenderbuffers(1, &generatedDepth);
    glBindFramebuffer(GL_FRAMEBUFFER, generatedFbo);
    if (generatedDepthSize != size) { // match the colour layer exactly
      glBindRenderbuffer(GL_RENDERBUFFER, generatedDepth);
      glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, size, size);
      glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                                generatedDepth);
      generatedDepthSize = size;
    }
    // Never leave the target bound where a draw could sample it.
    for (int unit : kCubeUnits) {
      glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
      glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    }
    if (gMaxStages == 8)
      for (int e = 0; e < kMaxEnvLights; ++e) {
        glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + kEnvSpecularUnit + e));
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
      }
    glActiveTexture(GL_TEXTURE0);
    const SFVec3f origin = gen.worldOrigin;
    auto axis = [](float x, float y, float z) { return SFVec3f{x, y, z}; };
    const std::array<std::array<SFVec3f, 2>, 6> faces{{
        {axis(0, 0, -1), axis(0, 1, 0)}, // front
        {axis(0, 0, 1), axis(0, 1, 0)},  // back
        {axis(-1, 0, 0), axis(0, 1, 0)}, // left
        {axis(1, 0, 0), axis(0, 1, 0)},  // right
        {axis(0, 1, 0), axis(0, 0, 1)},  // top
        {axis(0, -1, 0), axis(0, 0, -1)}, // bottom
    }};
    auto faceCamera = pass.layer.camera;
    faceCamera.ortho = false;
    faceCamera.fieldOfView = 1.57079632679f;
    const ex::ViewportRegion region{0, 0, size, size, 1.0f};
    for (int layer = 0; layer < 6; ++layer) {
      const SFVec3f look = faces[layer][0];
      glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, cube.tex, 0,
                                layer);
      setRegion(region);
      glClearColor(0, 0, 0, 1);
      glClear(GL_COLOR_BUFFER_BIT);
      faceCamera.viewMatrix = lookAt(origin,
          {origin.x + look.x, origin.y + look.y, origin.z + look.z}, faces[layer][1]);
      renderView(pass, faceCamera, region, size, size, gen.node);
    }
  };
  // Re-render each cube whose update is not NONE (generatedCubeMaps), with
  // the pass generatedCubePass picks. The faces are stored sRGB-decodable for
  // an EnvironmentLight's cube when the PBR program exists, else when the
  // first Shape using it is PBR-shaded. A generated diffuse cube of an
  // EnvironmentLight is read back and projected to irradiance coefficients.
  auto renderGeneratedCubes = [&](auto &renderView) {
    for (const ex::GeneratedCubeMapDesc &d : extractor.generatedCubeMaps()) {
      const render::LayerPass *pass = render::generatedCubePass(passes, d);
      if (!d.render || !pass) continue;
      bool lights = false, diffuse = false;
      for (const auto &p : passes)
        for (const ex::EnvironmentLightDesc &L : p.environmentLights) {
          diffuse = diffuse || L.diffuseTexture.generatedCube.node == d.node;
          lights = lights || diffuse || L.specularTexture.generatedCube.node == d.node;
        }
      const bool srgb =
          programs.pbrProg && (lights || (!d.users.empty() && extractor.item(d.users.front()).material.model ==
                                                         ex::MaterialModel::Physical));
      renderCube(renderView, *pass, d, srgb);
      if (!diffuse) continue;
      const CubeTextures::GeneratedCube &cube = generatedCubes[d.node];
      const std::size_t face = static_cast<std::size_t>(cube.size) * cube.size * 4;
      std::vector<unsigned char> rgba(face * 6);
      glBindTexture(GL_TEXTURE_2D_ARRAY, cube.tex);
      glPixelStorei(GL_PACK_ALIGNMENT, 1);
      glGetTexImage(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
      glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
      std::array<ex::TexturePixels, 6> faces;
      for (std::size_t f = 0; f < 6; ++f) {
        faces[f].width = faces[f].height = static_cast<std::uint32_t>(cube.size);
        faces[f].components = 3;
        faces[f].rgba.assign(rgba.begin() + static_cast<std::ptrdiff_t>(f * face),
                             rgba.begin() + static_cast<std::ptrdiff_t>((f + 1) * face));
      }
      generatedIrradiance[d.node] = ex::projectIrradiance(faces);
    }
  };

  // §18.4.7 RenderedTexture: a width x height colour target per texture node
  // (gRenderedTextures, sampled by resolveTexRef) with its own depth texture,
  // drawn from the texture's camera when renderedTextures() says so. colorDepth
  // selects the channels sampled (1: R as grey, 2: R as grey + A, 3: RGB,
  // 4: RGBA); depthMap samples the depth texture as grey instead.
  struct RenderedTarget {
    GLuint color = 0, depth = 0;
    int width = 0, height = 0;
  };
  std::unordered_map<const void *, RenderedTarget> renderedTargets;
  GLuint renderedFbo = 0;
  auto renderRenderedTextures = [&](auto &renderView) {
    for (const ex::RenderedTextureDesc &d : extractor.renderedTextures()) {
      if (!d.render) continue;
      RenderedTarget &target = renderedTargets[d.node];
      const int w = render::renderTargetSide(d.width), h = render::renderTargetSide(d.height);
      if (!target.color || target.width != w || target.height != h) {
        if (target.color) glDeleteTextures(1, &target.color);
        if (target.depth) glDeleteTextures(1, &target.depth);
        glGenTextures(1, &target.color);
        glBindTexture(GL_TEXTURE_2D, target.color);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, nullptr);
        glGenTextures(1, &target.depth);
        glBindTexture(GL_TEXTURE_2D, target.depth);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0,
                     GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        for (GLuint tex : {target.color, target.depth}) {
          glBindTexture(GL_TEXTURE_2D, tex);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        }
        glBindTexture(GL_TEXTURE_2D, 0);
        target.width = w;
        target.height = h;
      }
      const GLint grey = GL_RED, one = GL_ONE, alpha = GL_ALPHA;
      const GLint swizzle[4] = {
          d.depthMap || d.colorDepth <= 2 ? grey : GL_RED,
          d.depthMap || d.colorDepth <= 2 ? grey : GL_GREEN,
          d.depthMap || d.colorDepth <= 2 ? grey : GL_BLUE,
          d.depthMap || d.colorDepth == 1 || d.colorDepth == 3 ? one : alpha};
      const GLuint sampled = d.depthMap ? target.depth : target.color;
      glBindTexture(GL_TEXTURE_2D, sampled);
      glTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_RGBA, swizzle);
      glBindTexture(GL_TEXTURE_2D, 0);
      // Never leave the target bound where this pass could sample it.
      gRenderedTextures.erase(d.node);
      if (!renderedFbo) glGenFramebuffers(1, &renderedFbo);
      glBindFramebuffer(GL_FRAMEBUFFER, renderedFbo);
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                             target.color, 0);
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                             target.depth, 0);
      const auto pass = render::renderedTexturePass(
          extractor, d, [&](ex::RenderItemId id) { return itemGeom.contains(id); });
      setRegion(pass.region);
      // A scene without a Background clears to transparent black.
      const auto &bg = pass.layer.background;
      const SFColor clear = bg.node && !bg.skyColor.empty() ? bg.skyColor.front() : SFColor{0, 0, 0};
      glClearColor(clear.r, clear.g, clear.b, bg.node ? 1.0f : 0.0f);
      glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
      renderView(pass, pass.layer.camera, pass.region, d.width, d.height, nullptr,
                 /*fixedRegion=*/true);
      gRenderedTextures[d.node] = sampled;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
  };

  while (!glfwWindowShouldClose(win)) {
    // Draw one layer, generated cube face or RenderedTexture scene into the
    // bound framebuffer. Items whose material uses the GeneratedCubeMapTexture
    // `exclude` are skipped (§34.4.2: a generated cube does not see the
    // geometry it is applied to). A cube face or RenderedTexture pass
    // (`fixedRegion`) draws every item into `region`.
    auto renderView = [&](const render::LayerPass &pass, const ex::CameraDesc &camera,
                          const ex::ViewportRegion &region, int w, int h,
                          const void *exclude, bool fixedRegion = false) {
      const View view{pass, camera, region, w, h, exclude, fixedRegion};
      setRegion(region);
      glClear(GL_DEPTH_BUFFER_BIT);
      background.draw(pass.layer.background, camera, region, textures);

      if ((programs.phongProg || programs.unlitProg || programs.pbrProg) &&
          (!pass.items.empty() || !pass.boxes.empty())) {
        const ViewLights lighting(view, extractor, gpuMeshes, gpuSkins, textures, cubes, shadows);
        std::vector<const ex::RenderItem *> splatItems; // X3D 4.1 GaussianSplats
        VolumeItems volumeItems; // §41 (eye z)
        programs.drawItems(view, extractor, gpuMeshes, gpuSkins, textures, cubes, lighting,
                           boxes, glyphAtlas.glyphAtlasTex, frameNo, diagnostics.wireframe,
                           volumeItems, splatItems);
        volumes.draw(view, extractor.snapshotLocalFogs(), volumeItems);
        splats.draw(view, splatItems);

        glBindVertexArray(0);
        glDisable(GL_CULL_FACE); // leave a clean default for the next frame.
        for (int ci = 0; ci < static_cast<int>(ex::ClipPlaneList::kMaxClipPlanes); ++ci)
          glDisable(GL_CLIP_DISTANCE0 + ci); // background/ImGui draw unclipped.
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL); // keep ImGui/textured quads solid.
      }
    };

    // --animate advances time at a fixed dt so the capture is deterministic and
    // loop-seamless (independent of the software-GL frame rate under Xvfb). Start
    // at +dt (not 0): the bring-up tick(0.0) already consumed t=0, and delta()
    // enforces a strictly-increasing time per tick (as the interactive path gets
    // for free from glfwGetTime()).
    double now = options.animate ? static_cast<double>(animFrame + 1) / options.animFps
                         : glfwGetTime() - t0;
    const double frameClock = glfwGetTime();
    const double frameDt = options.animate ? (1.0 / static_cast<double>(options.animFps))
                                   : (frameClock - lastFrameClock);
    lastFrameClock = frameClock;
    // Use the previous frame's layers for input, then extract at the current size.
    input.feedPointerRays(passes, lastWidth, lastHeight);
    updateSurface();
    ctx.tick(now); // exactly one tick per frame (seam contract).

    // Call delta() exactly once per tick (the seam contract —
    // tick() clears the dirty set at its end, so delta() reads it once). Apply
    // the buckets to the GPU caches before drawing:
    //   * updatedGeometry: the GeomId.contentVersion changed, so the item
    //       references a new GeomId. Release the stale GeomId, acquire the new
    //       one (re-extract+re-upload via uploadMesh; glBufferData orphans the
    //       old buffer store implicitly under the new VBO).
    //   * updatedTransform: the per-path worldTransform changed — no GPU upload,
    //       the model uniform is re-read from extractor.item() at draw time, so
    //       nothing to do here beyond the (free) re-read in the draw loop.
    //   * added: a new placement — acquire its mesh, shadow its GeomId.
    //   * removed: a placement left — release its mesh, drop the shadow.
    ex::RenderDelta d = extractor.delta();
    background.prune();
    volumes.prune();
    glyphAtlas.refresh(fonts, extractor);

    for (ex::RenderItemId id : d.removed) {
      auto skin = gpuSkins.find(id);
      if (skin != gpuSkins.end()) { destroySkin(skin->second); gpuSkins.erase(skin); }
      auto sit = itemGeom.find(id);
      if (sit != itemGeom.end()) { releaseMesh(sit->second); itemGeom.erase(sit); }
    }
    for (ex::RenderItemId id : d.added) {
      const ex::RenderItem &it = extractor.item(id);
      acquireMesh(it);
      acquireSkin(id);
      itemGeom[id] = it.geometry;
    }
    for (ex::RenderItemId id : d.updatedGeometry) {
      const ex::RenderItem &it = extractor.item(id);
      auto sit = itemGeom.find(id);
      if (sit != itemGeom.end() && sit->second != it.geometry)
        releaseMesh(sit->second);  // drop the stale-contentVersion GeomId.
      acquireMesh(it);             // re-extract + re-upload under the new GeomId.
      auto skin = gpuSkins.find(id);
      if (skin != gpuSkins.end()) { destroySkin(skin->second); gpuSkins.erase(skin); }
      acquireSkin(id);
      itemGeom[id] = it.geometry;
    }
    for (ex::RenderItemId id : d.updatedSkinPose) {
      auto skin = gpuSkins.find(id);
      if (skin == gpuSkins.end()) continue;
      if (skin->second.cpuFallback) {
        GpuSkin next = uploadSkin(extractor.item(id), extractor.deformedMesh(id), true);
        destroySkin(skin->second);
        skin->second = next;
      } else {
        updateSkinPose(skin->second, extractor.item(id), ctx.geoProjection());
      }
    }
    // updatedTransform needs no GPU work: the model uniform is sourced from
    // extractor.item(id).worldTransform in the draw loop every frame.

    const int w = ctx.surface().width, h = ctx.surface().height;
    passes = render::planLayers(extractor, w, h, [&](ex::RenderItemId id) {
      return itemGeom.contains(id);
    });
    lastWidth = w;
    lastHeight = h;
    const bool layered = ctx.layerIndex().layerSet() != nullptr;
    if (boundsRevision != ctx.sceneTopologyRevision()) {
      boundsRevision = ctx.sceneTopologyRevision();
      sceneBounds = layered ? Aabb{} : extractor.sceneWorldBounds();
    }
    for (auto &pass : passes) {
      auto &camera = pass.layer.camera;
      if (layered) {
        render::applyClipDistances(pass, ctx, extractor);
      } else if (!sceneBounds.empty) {
        if (options.frontView || !ctx.boundViewpoint(nullptr)) {
          fitCamera(camera);
          if (options.frontView) camera.ortho = false;
        }
        ex::fitClipPlanes(camera, sceneBounds);
      }
    }

    // §40: the particles moved this tick; sprites face the first pass's camera.
    if (!passes.empty())
      for (auto &[id, skin] : gpuSkins)
        if (extractor.item(id).particles) {
          GpuSkin next = particleSkin(id, passes.front().layer.camera.viewMatrix);
          destroySkin(skin);
          skin = next;
        }

    // §18.4.7 RenderedTexture: draw each texture due this frame (nested ones
    // first), then §34.4.2 GeneratedCubeMapTexture: refresh every cube whose
    // update is not NONE (renderGeneratedCubes), then draw the frame.
    glEnable(GL_SCISSOR_TEST);
    renderRenderedTextures(renderView);
    renderGeneratedCubes(renderView);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    for (const auto &pass : passes)
      renderView(pass, pass.layer.camera, pass.region, w, h, nullptr);
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, w, h);

    if (uiEnabled)
      diagnostics.draw(win, input, scenePath, frameDt, now, extractor, gpuMeshes,
                       textures.texCache);

    // --animate: dump every frame as <dir>/frame_NNNN.ppm at the fixed dt, then
    // exit after duration*fps frames. The realtime GL loop (interpolators,
    // sequencers, ROUTEs) captured headlessly into a demo reel.
    if (options.animate) {
      int sw = 0, sh = 0;
      glfwGetFramebufferSize(win, &sw, &sh);
      char tail[24];
      std::snprintf(tail, sizeof tail, "/frame_%04d.ppm", animFrame + 1);
      if (!writeFramebufferPPM(options.framesDir + tail, sw, sh)) {
        std::fprintf(stderr, "[poc] cannot write %s%s\n", options.framesDir.c_str(), tail);
        exitCode = 1;
        break;
      }
      glfwSwapBuffers(win);
      glfwPollEvents();
      if (++animFrame >= animTotal) break;
      continue;
    }

    // --screenshot: render a few warm-up frames (so a Pending texture/atlas has
    // resolved on a later frame), capture the GL framebuffer via
    // glReadPixels, then exit. Captures the real driver output regardless of the
    // window system (a GPU swap chain under Xvfb is invisible to root readback).
    if (!options.screenshotPath.empty() && ++frameNo >= 3) {
      int sw = 0, sh = 0;
      glfwGetFramebufferSize(win, &sw, &sh);
      if (writeFramebufferPPM(options.screenshotPath, sw, sh))
        std::fprintf(stderr, "[poc] wrote screenshot %s (%dx%d)\n",
                     options.screenshotPath.c_str(), sw, sh);
      else {
        std::fprintf(stderr, "[poc] cannot write %s\n", options.screenshotPath.c_str());
        exitCode = 1;
      }
      glfwSwapBuffers(win);
      break;
    }

    glfwSwapBuffers(win);
    glfwPollEvents();
  }

  // 6. Teardown.
  if (uiEnabled) diagnostics.shutdown();
  for (auto &kv : gpuMeshes) {
    glDeleteVertexArrays(1, &kv.second.vao);
    glDeleteBuffers(1, &kv.second.vbo);
    glDeleteBuffers(1, &kv.second.ebo);
  }
  for (auto &kv : gpuSkins) destroySkin(kv.second);
  if (programs.phongProg) glDeleteProgram(programs.phongProg);
  if (programs.unlitProg) glDeleteProgram(programs.unlitProg);
  if (programs.pbrProg)   glDeleteProgram(programs.pbrProg);
  if (splats.splatProg) glDeleteProgram(splats.splatProg);
  if (volumes.volumeProg) glDeleteProgram(volumes.volumeProg);
  background.release();
  boxes.release();
  volumes.releaseTexturesAndVao();
  splats.releaseBuffers();
  for (auto &kv : programs.authorProgCache) if (kv.second) glDeleteProgram(kv.second);
  textures.cubeMaps.release();
  glfwDestroyWindow(win);
  glfwTerminate();
  return exitCode;
}

} // namespace poc::detail
