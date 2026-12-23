#include "c_api_internal.hpp"

#include "Layering.hpp"
#include "CameraFit.hpp"

#include <cmath>
#include <limits>
#include <span>

using namespace x3d::c_api;

struct x3d_lights {
  std::vector<runtime::extract::LightDesc> lights;
};

struct x3d_environment {
  bool hasBackground = false;
  std::vector<float> skyColor, skyAngle, groundColor, groundAngle;
  float transparency = 0;
  runtime::Mat4 orientation = runtime::Mat4::identity();
  runtime::extract::FogDesc fog;
  bool headlight = true;
  std::vector<std::optional<x3d::c_api::TextureCopy>> faces;
};

struct x3d_projectors {
  const x3d_session *session = nullptr;
  std::vector<runtime::extract::ProjectorDesc> list;
  std::vector<x3d::c_api::TextureCopy> textures;
};

struct x3d_generated_cube_maps {
  std::vector<runtime::extract::GeneratedCubeMapDesc> list;
};

struct x3d_environment_lights {
  struct Placement {
    int32_t layer;
    uint64_t target;
  };
  const x3d_session *session = nullptr;
  std::vector<runtime::extract::EnvironmentLightDesc> list;
  std::vector<std::optional<x3d::c_api::TextureCopy>> diffuse, specular;
  std::vector<Placement> placements;
};

namespace {

std::vector<float> flattenColors(const std::vector<x3d::core::SFColor> &colors) {
  std::vector<float> out;
  out.reserve(colors.size() * 3);
  for (const auto &c : colors) out.insert(out.end(), {c.r, c.g, c.b});
  return out;
}

runtime::Aabb boundsOf(const x3d_bounds &b) {
  runtime::Aabb box;
  box.empty = b.empty != 0;
  if (box.empty) return box;
  box.min = {b.min[0], b.min[1], b.min[2]};
  box.max = {b.max[0], b.max[1], b.max[2]};
  require(std::isfinite(box.min.x) && std::isfinite(box.min.y) && std::isfinite(box.min.z) &&
              std::isfinite(box.max.x) && std::isfinite(box.max.y) && std::isfinite(box.max.z) &&
              box.min.x <= box.max.x && box.min.y <= box.max.y && box.min.z <= box.max.z,
          X3D_ERR_ARGUMENT, "bounds are not finite or min exceeds max");
  return box;
}

void cameraData(const runtime::extract::CameraDesc &camera, x3d_camera_data &result) {
  std::copy(camera.viewMatrix.m.begin(), camera.viewMatrix.m.end(), result.view);
  result.field_of_view = camera.fieldOfView;
  result.near_plane = camera.nearPlane;
  result.far_plane = camera.farPlane;
  result.far_limited = camera.farLimited;
  result.ortho = camera.ortho;
  const auto bounds = camera.orthoBounds();
  std::copy(bounds.begin(), bounds.end(), result.ortho_extent);
}

std::unique_ptr<x3d_environment> makeEnvironment(const runtime::extract::BackgroundDesc &bg,
                                                 const runtime::extract::FogDesc &fog,
                                                 bool headlight) {
  auto env = std::make_unique<x3d_environment>();
  env->hasBackground = bg.node != nullptr;
  env->skyColor = flattenColors(bg.skyColor);
  env->skyAngle = bg.skyAngle;
  env->groundColor = flattenColors(bg.groundColor);
  env->groundAngle = bg.groundAngle;
  env->transparency = bg.transparency;
  env->orientation = bg.orientation;
  for (const auto *face : {&bg.front, &bg.back, &bg.left, &bg.right, &bg.top, &bg.bottom}) {
    env->faces.push_back(runtime::extract::BackgroundDesc::authoredFace(*face)
                             ? std::optional(copyTexture(*face)) : std::nullopt);
  }
  env->fog = fog;
  env->headlight = headlight;
  return env;
}

x3d_fog_type fogType(runtime::extract::FogDesc::Type type) {
  return type == runtime::extract::FogDesc::Type::Exponential ? X3D_FOG_EXPONENTIAL
                                                              : X3D_FOG_LINEAR;
}

// A texture field that the scene left NULL: a URL ref with no url and no content.
bool authoredTexture(const runtime::extract::TextureRef &ref) {
  using Source = runtime::extract::TextureRef::Source;
  return ref.source != Source::Url || !ref.url.empty() || ref.resolvedPixels.ready();
}

const x3d::c_api::TextureCopy &environmentTextureAt(const x3d_environment_lights &lights, size_t index,
                                                   x3d_environment_texture which) {
  require(which == X3D_ENVIRONMENT_DIFFUSE || which == X3D_ENVIRONMENT_SPECULAR, X3D_ERR_ARGUMENT,
          "which must be X3D_ENVIRONMENT_DIFFUSE or X3D_ENVIRONMENT_SPECULAR");
  require(index < lights.list.size(), X3D_ERR_NOT_FOUND, "no such EnvironmentLight");
  const auto &texture = which == X3D_ENVIRONMENT_DIFFUSE ? lights.diffuse[index] : lights.specular[index];
  require(texture.has_value(), X3D_ERR_NOT_FOUND, "texture is not authored");
  return *texture;
}

x3d_cube_map_update updateOf(const std::string &update) {
  if (update == "ALWAYS") return X3D_CUBE_MAP_ALWAYS;
  if (update == "NEXT_FRAME_ONLY") return X3D_CUBE_MAP_NEXT_FRAME_ONLY;
  return X3D_CUBE_MAP_NONE;
}

// The caller's camera, whose size counts the members it knows.
x3d_camera_data cameraFrom(const x3d_camera_data *camera, size_t size) {
  require(camera && size >= offsetof(x3d_camera_data, far_limited) + sizeof(uint8_t), X3D_ERR_ARGUMENT,
          "camera is null or its size is too small");
  x3d_camera_data full{};
  std::memcpy(&full, camera, std::min(size, sizeof full));
  return full;
}

template <class Desc, class Applies>
void indicesFor(const std::vector<Desc> &list, const x3d_session *owner, const x3d_session *pointer,
                uint32_t id, uint32_t *indices, size_t capacity, size_t *count, Applies applies) {
  auto &total = output(count);
  require(indices || capacity == 0, X3D_ERR_ARGUMENT, "index buffer is null");
  const auto &session = checkedSession(pointer);
  require(owner == &session, X3D_ERR_ARGUMENT, "list belongs to another session");
  const auto &item = checkedItem(session, id);
  std::size_t n = 0;
  for (std::size_t i = 0; i < list.size(); ++i) {
    if (!applies(list[i], item)) continue;
    if (n < capacity) indices[n] = static_cast<uint32_t>(i);
    ++n;
  }
  total = n;
}

runtime::extract::LayerDesc layerAt(const x3d_session *pointer, size_t index) {
  auto layers = checkedSession(pointer).runtime->extractor().layers();
  require(index < layers.size(), X3D_ERR_NOT_FOUND, "no such layer");
  return std::move(layers[index]);
}
runtime::extract::RenderedTextureDesc renderedTextureAt(const x3d_session &session,
                                                        size_t index) {
  auto list = session.runtime->extractor().renderedTextures();
  require(index < list.size(), X3D_ERR_NOT_FOUND, "no such RenderedTexture");
  return std::move(list[index]);
}

} // namespace

extern "C" {

x3d_status x3d_session_visible_items(const x3d_session *pointer, const x3d_view *views,
                                      uint32_t view_count, uint16_t *masks, size_t capacity,
                                      size_t *count) {
  return boundary([&] {
    auto &total = output(count);
    const auto &ex = checkedSession(pointer).runtime->extractor();
    std::array<runtime::ViewVolume, 16> batch;
    require(views && view_count && view_count <= batch.size(), X3D_ERR_ARGUMENT,
            "expected 1 to 16 views");
    require(masks || !capacity, X3D_ERR_ARGUMENT, "mask buffer is null");
    for (uint32_t i = 0; i < view_count; ++i) batch[i] = viewVolumeOf(givenAt(views, i));
    total = ex.itemCount();
    if (capacity < total) return;
    ex.visiblePlacements(std::span{batch}.first(view_count), {masks, ex.itemCount()});
  });
}

x3d_status x3d_reverse_projection(const x3d_camera_data *pointer, size_t camera_size, float aspect,
                                  float *out) {
  return boundary([&] {
    const auto c = cameraFrom(pointer, camera_size);
    require(out && aspect > 0 && std::isfinite(aspect) && (c.ortho || c.near_plane > 0) &&
                (!(c.ortho || c.far_limited) || c.far_plane > c.near_plane),
            X3D_ERR_ARGUMENT, "invalid camera projection");
    sdk::CameraDesc camera;
    camera.ortho = c.ortho;
    camera.orthoFieldOfView.assign(c.ortho_extent, c.ortho_extent + 4);
    camera.fieldOfView = c.field_of_view;
    camera.nearPlane = c.near_plane;
    camera.farPlane = c.far_plane;
    camera.farLimited = c.far_limited;
    const auto p = runtime::extract::reverseProjection(camera, aspect);
    std::copy_n(p.m.data(), 16, out);
  });
}

x3d_status x3d_off_axis_projection(const float *eye, const float *ll, const float *lr,
    const float *ul, float n, float f, uint8_t limited, uint8_t reverse, float *proj, float *view) {
  return boundary([&] {
    require(eye && ll && lr && ul && proj && view,
            X3D_ERR_ARGUMENT, "invalid wall arguments");
    auto point = [](const float *v) { return x3d::core::SFVec3f{v[0], v[1], v[2]}; };
    const auto p = runtime::extract::offAxisProjection(point(eye), point(ll), point(lr), point(ul),
                                                       n, f, limited != 0, reverse != 0);
    const auto v = runtime::extract::offAxisView(point(eye), point(ll), point(lr), point(ul));
    require(p.m[11] == -1 && std::ranges::all_of(p.m, [](float x) { return std::isfinite(x); }),
            X3D_ERR_ARGUMENT, "invalid wall projection");
    std::copy_n(p.m.data(), 16, proj);
    std::copy_n(v.m.data(), 16, view);
  });
}

x3d_status x3d_session_camera(const x3d_session *pointer, x3d_camera_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    cameraData(checkedSession(pointer).runtime->extractor().camera(), result);
  });
}

x3d_status x3d_session_bounds(const x3d_session *pointer, x3d_bounds *out) {
  return boundary([&] {
    auto &result = output(out);
    copyBounds(result, checkedSession(pointer).runtime->extractor().sceneWorldBounds());
  });
}

x3d_status x3d_session_visible_bounds(const x3d_session *pointer, x3d_bounds *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    requireIdle(session);
    copyBounds(result, session.runtime->context().visibleSceneBounds());
  });
}

x3d_status x3d_fit_camera(const x3d_bounds *bounds, float fov, const float *direction, float margin,
                          x3d_camera_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto box = boundsOf(required(bounds));
    x3d::core::SFVec3f dir{0, 0, 1};
    if (direction) dir = {direction[0], direction[1], direction[2]};
    require(std::isfinite(fov) && std::isfinite(margin) && std::isfinite(dir.x) &&
                std::isfinite(dir.y) && std::isfinite(dir.z),
            X3D_ERR_ARGUMENT, "field of view, direction and margin must be finite");
    cameraData(runtime::extract::fitCamera(box, fov, dir, margin > 0 ? margin : 1.0f), result);
  });
}

x3d_status x3d_fit_clip_planes(x3d_camera_data *camera, size_t camera_size, const x3d_bounds *bounds) {
  return boundary([&] {
    const auto c = cameraFrom(camera, camera_size);
    const auto box = boundsOf(required(bounds));
    require(std::ranges::all_of(c.view, [](float x) { return std::isfinite(x); }), X3D_ERR_ARGUMENT,
            "camera view is not finite");
    sdk::CameraDesc desc;
    std::copy_n(c.view, 16, desc.viewMatrix.m.begin());
    desc.nearPlane = c.near_plane;
    desc.farPlane = c.far_plane;
    runtime::extract::fitClipPlanes(desc, box);
    camera->near_plane = desc.nearPlane;
    camera->far_plane = desc.farPlane;
  });
}

x3d_status x3d_session_lights(const x3d_session *pointer, x3d_lights **out) {
  return boundary([&] {
    auto &result = output(out);
    auto lights = std::make_unique<x3d_lights>();
    lights->lights = checkedSession(pointer).runtime->extractor().snapshotLights();
    result = lights.release();
  });
}

x3d_status x3d_lights_count(const x3d_lights *lights, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(lights).lights.size();
  });
}

x3d_status x3d_lights_at(const x3d_lights *pointer, size_t index, x3d_light_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &lights = required(pointer).lights;
    require(index < lights.size(), X3D_ERR_NOT_FOUND, "no such light");
    const auto &l = lights[index];
    using Type = runtime::extract::LightDesc::Type;
    result.type = l.type == Type::Point ? X3D_LIGHT_POINT
                : l.type == Type::Spot ? X3D_LIGHT_SPOT : X3D_LIGHT_DIRECTIONAL;
    copy3(result.color, l.color);
    result.intensity = l.intensity;
    result.ambient_intensity = l.ambientIntensity;
    copy3(result.direction, l.worldDirection);
    copy3(result.location, l.worldLocation);
    copy3(result.attenuation, l.attenuation);
    result.radius = l.radius;
    result.beam_width = l.beamWidth;
    result.cut_off_angle = l.cutOffAngle;
    result.global = l.global;
    result.shadows = l.shadows;
    result.shadow_intensity = l.shadowIntensity;
    copyMatrix(result.world_to_falloff, l.worldToFalloff);
  });
}

void x3d_lights_free(x3d_lights *lights) { delete lights; }

x3d_status x3d_session_item_lights(const x3d_session *pointer, uint32_t id, uint32_t *indices,
                                   size_t capacity, size_t *count) {
  return boundary([&] {
    auto &total = output(count);
    require(indices || capacity == 0, X3D_ERR_ARGUMENT, "index buffer is null");
    const auto &session = checkedSession(pointer);
    checkedItem(session, id);
    const auto &lit = session.runtime->extractor().lightsOf(id);
    for (std::size_t i = 0; i < lit.size() && i < capacity; ++i)
      indices[i] = static_cast<uint32_t>(lit[i]);
    total = lit.size();
  });
}

x3d_status x3d_session_environment(const x3d_session *pointer, x3d_environment **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto &extractor = session.runtime->extractor();
    result = makeEnvironment(extractor.background(), extractor.fog(), extractor.headlight()).release();
  });
}

x3d_status x3d_environment_view(const x3d_environment *pointer, x3d_environment_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &env = required(pointer);
    const auto data = [](const std::vector<float> &v) { return v.empty() ? nullptr : v.data(); };
    result.has_background = env.hasBackground;
    result.sky_color = data(env.skyColor);
    result.sky_color_count = env.skyColor.size() / 3;
    result.sky_angle = data(env.skyAngle);
    result.sky_angle_count = env.skyAngle.size();
    result.ground_color = data(env.groundColor);
    result.ground_color_count = env.groundColor.size() / 3;
    result.ground_angle = data(env.groundAngle);
    result.ground_angle_count = env.groundAngle.size();
    result.background_transparency = env.transparency;
    std::copy(env.orientation.m.begin(), env.orientation.m.end(), result.background_orientation);
    copy3(result.fog_color, env.fog.color);
    result.fog_type = fogType(env.fog.fogType);
    result.fog_visibility_range = env.fog.visibilityRange;
    result.headlight = env.headlight;
  });
}

x3d_status x3d_environment_face(const x3d_environment *pointer, size_t face,
                                x3d_texture_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &env = required(pointer);
    require(face < 6, X3D_ERR_ARGUMENT, "face index must be 0-5");
    require(face < env.faces.size() && env.faces[face], X3D_ERR_NOT_FOUND,
            "Background does not author this face");
    result = textureView(*env.faces[face]);
  });
}

void x3d_environment_free(x3d_environment *environment) { delete environment; }

x3d_status x3d_session_local_fog_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = checkedSession(pointer).runtime->extractor().snapshotLocalFogs().size();
  });
}

x3d_status x3d_session_local_fog_at(const x3d_session *pointer, size_t index,
                                 x3d_local_fog_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &fogs = checkedSession(pointer).runtime->extractor().snapshotLocalFogs();
    require(index < fogs.size(), X3D_ERR_NOT_FOUND, "no such LocalFog");
    copy3(result.color, fogs[index].color);
    result.fog_type = fogType(fogs[index].fogType);
    result.visibility_range = fogs[index].visibilityRange;
  });
}

x3d_status x3d_session_layer_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = checkedSession(pointer).runtime->extractor().layers().size();
  });
}

x3d_status x3d_session_set_surface(x3d_session *pointer, uint32_t width, uint32_t height,
                                   float pixels_per_point) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    constexpr uint32_t kMaxSurface = 65536;
    require(width > 0 && height > 0 && width <= kMaxSurface && height <= kMaxSurface,
            X3D_ERR_ARGUMENT, "surface width and height must be 1 to 65536 pixels");
    require(std::isfinite(pixels_per_point) && pixels_per_point >= 0, X3D_ERR_ARGUMENT,
            "pixels_per_point must be finite and not negative");
    x3d::runtime::layout::Surface surface;
    surface.width = static_cast<int>(width);
    surface.height = static_cast<int>(height);
    if (pixels_per_point > 0) surface.pixelsPerPoint = pixels_per_point;
    session.runtime->context().setSurface(surface);
  });
}

x3d_status x3d_session_layer_at(const x3d_session *pointer, size_t index, x3d_layer_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto layer = layerAt(pointer, index);
    result.ordinal = layer.ordinal;
    copyViewport(result.viewport, layer.viewport);
    result.pickable = layer.pickable;
    result.active = layer.active;
    result.headlight = layer.headlight;
  });
}

x3d_status x3d_session_layer_camera(const x3d_session *pointer, size_t index, x3d_camera_data *out,
                                    size_t size) {
  return fill(out, size, [&](auto &result) { cameraData(layerAt(pointer, index).camera, result); });
}

x3d_status x3d_session_layer_environment(const x3d_session *pointer, size_t index,
                                         x3d_environment **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto layer = layerAt(pointer, index);
    result = makeEnvironment(layer.background, layer.fog, layer.headlight).release();
  });
}

x3d_status x3d_session_projectors(const x3d_session *pointer, x3d_projectors **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    auto projectors = std::make_unique<x3d_projectors>();
    projectors->session = &session;
    projectors->list = session.runtime->extractor().projectors();
    for (const auto &p : projectors->list) projectors->textures.push_back(copyTexture(p.texture));
    result = projectors.release();
  });
}

x3d_status x3d_session_projected_light_revisions(const x3d_session *pointer,
                                                 x3d_projected_light_revisions *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto revisions =
        checkedSession(pointer).runtime->extractor().projectedLightRevisions();
    result.projectors = revisions.projectors;
    result.projector_bindings = revisions.projectorBindings;
    result.environment_lights = revisions.environmentLights;
    result.environment_light_bindings = revisions.environmentLightBindings;
  });
}

x3d_status x3d_projectors_count(const x3d_projectors *projectors, size_t *out) {
  return boundary([&] { output(out) = required(projectors).list.size(); });
}

x3d_status x3d_projectors_at(const x3d_projectors *pointer, size_t index,
                              x3d_projector_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &list = required(pointer).list;
    require(index < list.size(), X3D_ERR_NOT_FOUND, "no such projector");
    const auto &p = list[index];
    result.type = p.type == runtime::extract::ProjectorDesc::Type::Parallel
                      ? X3D_PROJECTOR_PARALLEL : X3D_PROJECTOR_PERSPECTIVE;
    copy3(result.color, p.color);
    result.intensity = p.intensity;
    result.ambient_intensity = p.ambientIntensity;
    result.shadows = p.shadows;
    result.shadow_intensity = p.shadowIntensity;
    copy3(result.location, p.worldLocation);
    copy3(result.direction, p.worldDirection);
    copy3(result.up, p.worldUp);
    result.near_distance = p.nearDistance;
    result.far_distance = p.farDistance;
    result.aspect_ratio = p.aspectRatio;
    result.field_of_view = p.fieldOfView;
    result.parallel_field_of_view[0] = p.parallelFieldOfView.x;
    result.parallel_field_of_view[1] = p.parallelFieldOfView.y;
    result.parallel_field_of_view[2] = p.parallelFieldOfView.z;
    result.parallel_field_of_view[3] = p.parallelFieldOfView.w;
    copyMatrix(result.view, p.view);
    copyMatrix(result.projection, p.projection);
    result.global = p.global;
  });
}

x3d_status x3d_projectors_texture(const x3d_projectors *pointer, size_t index,
                                  x3d_texture_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &projectors = required(pointer);
    require(index < projectors.textures.size(), X3D_ERR_NOT_FOUND, "no such projector");
    result = textureView(projectors.textures[index]);
  });
}

void x3d_projectors_free(x3d_projectors *projectors) { delete projectors; }

x3d_status x3d_projectors_for_item(const x3d_projectors *pointer, const x3d_session *session,
                                   uint32_t id, uint32_t *indices, size_t capacity,
                                   size_t *count) {
  return boundary([&] {
    const auto &projectors = required(pointer);
    indicesFor(projectors.list, projectors.session, session, id, indices, capacity, count,
               runtime::extract::projectorApplies);
  });
}

x3d_status x3d_session_environment_lights(const x3d_session *pointer,
                                          x3d_environment_lights **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    auto lights = std::make_unique<x3d_environment_lights>();
    lights->session = &session;
    lights->list = session.runtime->extractor().environmentLights();
    const auto texture = [](const runtime::extract::TextureRef &ref) {
      return authoredTexture(ref) ? std::optional(copyTexture(ref)) : std::nullopt;
    };
    lights->placements.reserve(lights->list.size());
    for (const auto &l : lights->list) {
      lights->diffuse.push_back(texture(l.diffuseTexture));
      lights->specular.push_back(texture(l.specularTexture));
      int32_t layer = 0;
      if (l.path.size() >= 2 && runtime::layering::isLayerSet(l.path.front()))
        layer = runtime::layering::ordinalOf(l.path.front(), l.path[1]);
      lights->placements.push_back({layer, reinterpret_cast<std::uintptr_t>(l.renderedScene)});
    }
    result = lights.release();
  });
}

x3d_status x3d_environment_lights_count(const x3d_environment_lights *lights, size_t *out) {
  return boundary([&] { output(out) = required(lights).list.size(); });
}

x3d_status x3d_environment_lights_at(const x3d_environment_lights *pointer, size_t index,
                                      x3d_environment_light_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &lights = required(pointer);
    require(index < lights.list.size(), X3D_ERR_NOT_FOUND, "no such EnvironmentLight");
    const auto &l = lights.list[index];
    copy3(result.color, l.color);
    result.intensity = l.intensity;
    result.ambient_intensity = l.ambientIntensity;
    result.shadows = l.shadows;
    result.shadow_intensity = l.shadowIntensity;
    result.diffuse_coefficients = l.hasDiffuseCoefficients() ? l.diffuseCoefficients.data() : nullptr;
    copy3(result.origin, l.worldOrigin);
    copyMatrix(result.environment_to_world, l.environmentToWorld);
    result.global = l.global;
    result.has_diffuse_texture = lights.diffuse[index].has_value();
    result.has_specular_texture = lights.specular[index].has_value();
    result.layer = lights.placements[index].layer;
    result.target = lights.placements[index].target;
  });
}

x3d_status x3d_environment_lights_texture(const x3d_environment_lights *pointer, size_t index,
                                          x3d_environment_texture which, x3d_texture_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    result = textureView(environmentTextureAt(required(pointer), index, which));
  });
}

x3d_status x3d_environment_lights_texture_stage_at(const x3d_environment_lights *pointer, size_t index,
                                                x3d_environment_texture which, size_t stage, x3d_texture_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &stages = environmentTextureAt(required(pointer), index, which).stages;
    require(stage < stages.size(), X3D_ERR_NOT_FOUND, "no such texture stage");
    result = textureView(stages[stage]);
  });
}

void x3d_environment_lights_free(x3d_environment_lights *lights) { delete lights; }

x3d_status x3d_environment_lights_for_item(const x3d_environment_lights *pointer,
                                           const x3d_session *session, uint32_t id,
                                           uint32_t *indices, size_t capacity, size_t *count) {
  return boundary([&] {
    const auto &lights = required(pointer);
    indicesFor(lights.list, lights.session, session, id, indices, capacity, count,
               runtime::extract::environmentLightApplies);
  });
}

x3d_status x3d_session_generated_cube_maps(const x3d_session *pointer,
                                           x3d_generated_cube_maps **out) {
  return boundary([&] {
    auto &result = output(out);
    auto maps = std::make_unique<x3d_generated_cube_maps>();
    maps->list = checkedSession(pointer).runtime->extractor().generatedCubeMaps();
    result = maps.release();
  });
}

x3d_status x3d_generated_cube_maps_count(const x3d_generated_cube_maps *maps, size_t *out) {
  return boundary([&] { output(out) = required(maps).list.size(); });
}

x3d_status x3d_generated_cube_maps_at(const x3d_generated_cube_maps *maps, size_t index,
                                       x3d_generated_cube_map_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &list = required(maps).list;
    require(index < list.size(), X3D_ERR_NOT_FOUND, "generated cube map index out of range");
    const auto &d = list[index];
    result.target = reinterpret_cast<std::uintptr_t>(d.node);
    result.size = static_cast<uint32_t>(std::max(0, d.size));
    result.render = d.render;
    result.update = updateOf(d.update);
    result.origin[0] = d.worldOrigin.x;
    result.origin[1] = d.worldOrigin.y;
    result.origin[2] = d.worldOrigin.z;
    result.user_count = d.users.size();
  });
}

x3d_status x3d_generated_cube_maps_users(const x3d_generated_cube_maps *maps, size_t index,
                                         uint32_t *ids, size_t capacity, size_t *count) {
  return boundary([&] {
    auto &total = output(count);
    const auto &list = required(maps).list;
    require(index < list.size(), X3D_ERR_NOT_FOUND, "generated cube map index out of range");
    const auto &users = list[index].users;
    require(ids || capacity == 0, X3D_ERR_ARGUMENT, "ids is null");
    std::copy_n(users.begin(), std::min(capacity, users.size()), ids);
    total = users.size();
  });
}

void x3d_generated_cube_maps_free(x3d_generated_cube_maps *maps) { delete maps; }

x3d_status x3d_session_rendered_texture_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    output(out) = checkedSession(pointer).runtime->extractor().renderedTextures().size();
  });
}

x3d_status x3d_session_rendered_texture_at(const x3d_session *pointer, size_t index,
                                        x3d_rendered_texture_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    auto &session = checkedSession(pointer);
    auto t = renderedTextureAt(session, index);
    auto [cached, added] = session.renderedTextureUrls.try_emplace(index);
    auto &urls = cached->second;
    if (added) {
      urls.text.assign(t.output.urls.begin(), t.output.urls.end());
      for (const auto &url : urls.text) urls.views.push_back(viewOf(url));
      urls.baseUrl = std::move(t.output.baseUrl);
    }
    result.target = reinterpret_cast<std::uintptr_t>(t.node);
    result.width = static_cast<uint32_t>(t.width);
    result.height = static_cast<uint32_t>(t.height);
    result.color_depth = static_cast<uint32_t>(t.colorDepth);
    result.depth_map = t.depthMap;
    result.render = t.render;
    result.headlight = t.headlight;
    result.write = t.output.write;
    result.urls = urls.views.empty() ? nullptr : urls.views.data();
    result.url_count = urls.views.size();
    result.base_url = urls.baseUrl.c_str();
    result.frame = t.output.frame;
  });
}

x3d_status x3d_session_rendered_texture_camera(const x3d_session *pointer, size_t index,
                                               x3d_camera_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    cameraData(renderedTextureAt(checkedSession(pointer), index).camera, result);
  });
}

x3d_status x3d_session_rendered_texture_environment(const x3d_session *pointer, size_t index,
                                                    x3d_environment **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto t = renderedTextureAt(checkedSession(pointer), index);
    result = makeEnvironment(t.background, t.fog, t.headlight).release();
  });
}

} // extern "C"
