#include "c_api_internal.hpp"

#include "MediaTimeSystem.hpp"
#include "Texture3D.hpp"
#include "TextureOutputs.hpp"
#include "x3d/nodes/MovieTexture.hpp"

#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>

using namespace x3d::c_api;

struct x3d_material {
  runtime::extract::MaterialDesc desc;
  bool volumeBoxDefault = false;
  std::vector<x3d::c_api::TextureCopy> textures;
  std::unique_ptr<x3d_material> back;
};

namespace x3d::c_api {

x3d::c_api::TextureCopy copyTexture(const runtime::extract::TextureRef &ref) {
  using Ref = runtime::extract::TextureRef;
  x3d::c_api::TextureCopy t;
  switch (ref.slot) {
  case Ref::Slot::BaseColor: t.slot = X3D_TEXTURE_BASE_COLOR; break;
  case Ref::Slot::Normal: t.slot = X3D_TEXTURE_NORMAL; break;
  case Ref::Slot::Emissive: t.slot = X3D_TEXTURE_EMISSIVE; break;
  case Ref::Slot::Occlusion: t.slot = X3D_TEXTURE_OCCLUSION; break;
  case Ref::Slot::MetallicRoughness: t.slot = X3D_TEXTURE_METALLIC_ROUGHNESS; break;
  case Ref::Slot::Specular: t.slot = X3D_TEXTURE_SPECULAR; break;
  case Ref::Slot::Diffuse: t.slot = X3D_TEXTURE_DIFFUSE; break;
  case Ref::Slot::Shininess: t.slot = X3D_TEXTURE_SHININESS; break;
  case Ref::Slot::Ambient: t.slot = X3D_TEXTURE_AMBIENT; break;
  }
  t.urls.assign(ref.url.begin(), ref.url.end());
  t.baseUrl = ref.baseUrl;
  t.texcoordSet = static_cast<uint32_t>(std::max(0, ref.channel));
  t.repeatS = ref.repeatS;
  t.repeatT = ref.repeatT;
  if (ref.multiStage) { // the defaults below for a texture that is not a MultiTexture stage
    t.multiMode = ref.multiMode;
    t.multiSource = ref.multiSource;
    t.multiFunction = ref.multiFunction;
    t.multiColor = {ref.multiColor.r, ref.multiColor.g, ref.multiColor.b};
    t.multiAlpha = ref.multiAlpha;
  }
  t.sampler = ref.extSampler;
  t.hasTexCoordGen = ref.hasTexCoordGen;
  t.refreshGeneration = ref.refreshGeneration;
  t.sourceNode = ref.sourceNode;
  if (ref.hasTexCoordGen) {
    t.texCoordGenMode = static_cast<x3d_tex_coord_gen_mode>(ref.texCoordGen.mode) + 1;
    t.texCoordGenParameter = ref.texCoordGen.parameter;
  }
  t.generatedTransform = runtime::extract::makeTextureTransform3x3(ref.generatedTransform);
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c) t.texture3DMatrix[r * 4 + c] = ref.texture3DMatrix.matrix[r][c];
  const auto copyStages = [&](const std::vector<Ref> &stages) {
    for (const auto &stage : stages) t.stages.push_back(copyTexture(stage));
  };
  switch (ref.source) {
  case Ref::Source::Url:
  case Ref::Source::Buffer: t.source = X3D_TEXTURE_URL; break;
  case Ref::Source::Inline: {
    t.source = X3D_TEXTURE_PIXELS;
    const auto &image = ref.inlinePixels;
    const int c = image.numComponents;
    if (image.width > 0 && image.height > 0 && c >= 1 && c <= 4 &&
        image.data.size() >= std::size_t(image.width) * image.height * c) {
      t.width = static_cast<uint32_t>(image.width);
      t.height = static_cast<uint32_t>(image.height);
      t.depth = 1;
      t.components = static_cast<uint32_t>(c);
      t.rgba.resize(std::size_t(t.width) * t.height * 4);
      for (std::size_t i = 0, n = std::size_t(t.width) * t.height; i < n; ++i) {
        const unsigned char *p = image.data.data() + i * c;
        uint8_t *q = t.rgba.data() + i * 4;
        q[0] = p[0];
        q[1] = c >= 3 ? p[1] : p[0];
        q[2] = c >= 3 ? p[2] : p[0];
        q[3] = c == 2 ? p[1] : c == 4 ? p[3] : 255;
      }
    }
    break;
  }
  case Ref::Source::Movie: t.source = X3D_TEXTURE_MOVIE; break;
  case Ref::Source::Multi: t.source = X3D_TEXTURE_MULTI; copyStages(ref.multiStages); break;
  case Ref::Source::Cube:
    if (ref.generatedCube.node) {
      t.source = X3D_TEXTURE_GENERATED_CUBE;
      t.width = t.height = static_cast<uint32_t>(std::max(0, ref.generatedCube.size));
      t.target = reinterpret_cast<std::uintptr_t>(ref.generatedCube.node);
    } else {
      t.source = X3D_TEXTURE_CUBE;
      copyStages(ref.cubeFaces);
    }
    break;
  case Ref::Source::Tex3D: {
    t.source = X3D_TEXTURE_3D;
    if (!ref.tex3dSlices.empty()) copyStages(ref.tex3dSlices);
    // A ComposedTexture3D also carries its composed volume once every slice is
    // decoded: x3d_volume_texture has no stage accessor.
    if (auto volume = runtime::extract::volumeOf(ref)) {
      t.width = volume->width;
      t.height = volume->height;
      t.depth = volume->depth;
      t.components = volume->components;
      t.rgba = std::move(volume->rgba);
    }
    break;
  }
  case Ref::Source::Rendered:
    t.source = X3D_TEXTURE_RENDERED;
    t.width = static_cast<uint32_t>(std::max(0, ref.rendered.width));
    t.height = static_cast<uint32_t>(std::max(0, ref.rendered.height));
    t.target = reinterpret_cast<std::uintptr_t>(ref.rendered.node);
    break;
  }
  if (ref.source != Ref::Source::Tex3D && t.rgba.empty() &&
      ref.resolvedPixels.ready() && ref.resolvedPixels.pixels) {
    const auto &px = *ref.resolvedPixels.pixels;
    const std::size_t layers = std::max<uint32_t>(1, px.layers);
    if (px.rgba.size() == std::size_t(px.width) * px.height * 4 * layers) {
      t.rgba = px.rgba;
      t.width = px.width;
      t.height = px.height;
      t.depth = static_cast<uint32_t>(layers);
      t.components = px.components;
    }
  }
  t.urlViews.reserve(t.urls.size());
  for (const auto &url : t.urls) t.urlViews.push_back({url.data(), url.size()});
  return t;
}

x3d_texture_data textureView(const x3d::c_api::TextureCopy &t) {
  x3d_texture_data out{};
  out.slot = t.slot;
  out.source = t.source;
  out.urls = t.urlViews.empty() ? nullptr : t.urlViews.data();
  out.url_count = t.urlViews.size();
  out.base_url = t.baseUrl.c_str();
  out.texcoord_set = t.texcoordSet;
  out.repeat_s = t.repeatS;
  out.repeat_t = t.repeatT;
  out.rgba = t.rgba.empty() ? nullptr : t.rgba.data();
  out.width = t.width;
  out.height = t.height;
  out.depth = t.depth;
  out.target = t.target;
  out.stage_count = t.stages.size();
  out.multi_mode = t.multiMode.c_str();
  const auto &sm = t.sampler;
  out.repeat_r = sm.repeatR;
  // The SDK enums are in header order, starting at 0.
  out.boundary_mode[0] = static_cast<x3d_boundary_mode>(sm.boundaryModeS) + 1;
  out.boundary_mode[1] = static_cast<x3d_boundary_mode>(sm.boundaryModeT) + 1;
  out.boundary_mode[2] = static_cast<x3d_boundary_mode>(sm.boundaryModeR) + 1;
  out.border_color[0] = sm.borderColor.r;
  out.border_color[1] = sm.borderColor.g;
  out.border_color[2] = sm.borderColor.b;
  out.border_color[3] = sm.borderColor.a;
  out.mag_filter = static_cast<x3d_mag_filter>(sm.magnificationFilter) + 1;
  out.min_filter = static_cast<x3d_min_filter>(sm.minificationFilter) + 1;
  out.generate_mipmaps = sm.generateMipmaps;
  out.anisotropic_degree = sm.anisotropicDegree;
  out.border_width = sm.borderWidth;
  out.texture_priority = sm.texturePriority;
  out.texture_compression = static_cast<x3d_texture_compression>(sm.textureCompression) + 1;
  out.multi_source = t.multiSource.c_str();
  out.multi_function = t.multiFunction.c_str();
  std::copy(t.multiColor.begin(), t.multiColor.end(), out.multi_color);
  out.multi_alpha = t.multiAlpha;
  out.components = t.components;
  out.has_tex_coord_gen = t.hasTexCoordGen;
  out.tex_coord_gen_mode = t.texCoordGenMode;
  out.tex_coord_gen_parameter =
      t.texCoordGenParameter.empty() ? nullptr : t.texCoordGenParameter.data();
  out.tex_coord_gen_parameter_count = t.texCoordGenParameter.size();
  std::copy(t.generatedTransform.begin(), t.generatedTransform.end(), out.generated_transform);
  std::copy(t.texture3DMatrix.begin(), t.texture3DMatrix.end(), out.texture3d_matrix);
  out.refresh_generation = t.refreshGeneration;
  return out;
}

// textureView maps the SDK sampler and generator enums by position.
namespace ex = runtime::extract;
static_assert(int(ex::BoundaryMode::MirroredRepeat) + 1 == X3D_BOUNDARY_MIRRORED_REPEAT);
static_assert(int(ex::MagFilter::Nicest) + 1 == X3D_MAG_NICEST);
static_assert(int(ex::MinFilter::Nicest) + 1 == X3D_MIN_NICEST);
static_assert(int(ex::TexCoordGenMode::SphereReflectLocal) + 1 == X3D_TEXGEN_SPHERE_REFLECT_LOCAL);
static_assert(int(ex::TextureCompression::Nicest) + 1 == X3D_TEXTURE_COMPRESSION_NICEST);

} // namespace x3d::c_api

namespace {

std::unique_ptr<x3d_material> copyMaterial(const runtime::extract::MaterialDesc &desc,
                                           bool volumeBoxDefault) {
  auto material = std::make_unique<x3d_material>();
  material->desc = desc;
  material->volumeBoxDefault = volumeBoxDefault;
  material->desc.backMaterial.reset();
  for (const auto &ref : desc.textures) material->textures.push_back(copyTexture(ref));
  if (desc.backMaterial) material->back = copyMaterial(*desc.backMaterial, volumeBoxDefault);
  return material;
}

} // namespace

extern "C" {

x3d_status x3d_session_item_material(const x3d_session *pointer, uint32_t id,
                                     x3d_material **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    auto desc = item.material;
    const auto &packed = item.geometry_ext.packed;
    runtime::extract::clampTextureChannels(
        desc, item.geometry_ext.is_packed() && packed ? runtime::extract::texcoordSetCount(*packed)
            : item.mesh                               ? runtime::extract::texcoordSetCount(*item.mesh)
                                                      : 0);
    result = copyMaterial(desc, runtime::extract::texture3DBoxDefault(desc.textures)).release();
  });
}

x3d_status x3d_material_view(const x3d_material *pointer, x3d_material_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &material = required(pointer);
    const auto &d = material.desc;
    using Model = runtime::extract::MaterialModel;
    using Alpha = runtime::extract::AlphaMode;
    result.model = d.model == Model::Phong ? X3D_MATERIAL_PHONG
                 : d.model == Model::Physical ? X3D_MATERIAL_PHYSICAL : X3D_MATERIAL_UNLIT;
    copy3(result.diffuse, d.phong.diffuse);
    copy3(result.specular, d.phong.specular);
    result.ambient_intensity = d.phong.ambientIntensity;
    result.shininess = d.phong.shininess;
    copy3(result.base_color, d.physical.baseColor);
    result.metallic = d.physical.metallic;
    result.roughness = d.physical.roughness;
    result.occlusion_strength = d.model == Model::Physical ? d.physical.occlusionStrength
                                                           : d.phong.occlusionStrength;
    copy3(result.emissive, d.emissive);
    result.normal_scale = d.normalScale;
    result.transparency = d.transparency;
    result.alpha_mode = d.alphaMode == Alpha::Mask ? X3D_ALPHA_MASK
                      : d.alphaMode == Alpha::Blend ? X3D_ALPHA_BLEND
                      : d.alphaMode == Alpha::Opaque ? X3D_ALPHA_OPAQUE : X3D_ALPHA_AUTO;
    result.alpha_cutoff = d.alphaCutoff;
    result.double_sided = d.doubleSided;
    result.has_back_material = material.back != nullptr;
    result.texture_count = material.textures.size();
    result.line_applied = d.line.applied;
    result.line_type = d.line.linetype;
    result.linewidth_scale = d.line.linewidthScaleFactor;
    copy3(result.point_attenuation, d.point.attenuation);
    result.point_size_scale = d.point.pointSizeScaleFactor;
    result.point_size_min = d.point.pointSizeMinValue;
    result.point_size_max = d.point.pointSizeMaxValue;
    result.filled = d.fill.filled;
    result.hatched = d.fill.hatched;
    copy3(result.hatch_color, d.fill.hatchColor);
    result.hatch_style = d.fill.hatchStyle;
    result.back_material_constraint_met = d.backMaterialConstraintMet;
    result.point_sprite = d.point.sprite;
  });
}

x3d_status x3d_material_volume_box_default(const x3d_material *pointer, uint8_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(pointer).volumeBoxDefault;
  });
}

x3d_status x3d_material_texture(const x3d_material *pointer, size_t index, x3d_texture_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &material = required(pointer);
    require(index < material.textures.size(), X3D_ERR_NOT_FOUND, "no such texture");
    result = textureView(material.textures[index]);
  });
}

x3d_status x3d_material_texture_stage(const x3d_material *pointer, size_t index, size_t stage,
                                      x3d_texture_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &material = required(pointer);
    require(index < material.textures.size(), X3D_ERR_NOT_FOUND, "no such texture");
    const auto &stages = material.textures[index].stages;
    require(stage < stages.size(), X3D_ERR_NOT_FOUND, "no such texture stage");
    result = textureView(stages[stage]);
  });
}

x3d_status x3d_material_texture_node(const x3d_material *pointer, const x3d_session *session,
                                     size_t index, size_t stage, const x3d_node **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &material = required(pointer);
    const auto &s = checkedSession(session);
    require(index < material.textures.size(), X3D_ERR_NOT_FOUND, "no such texture");
    const auto &texture = material.textures[index];
    require(stage == SIZE_MAX || stage < texture.stages.size(), X3D_ERR_NOT_FOUND,
            "no such texture stage");
    const auto &chosen = stage == SIZE_MAX ? texture : texture.stages[stage];
    const auto node = chosen.sourceNode.lock();
    require(node && s.runtime->context().sceneNodeRef(node.get()) == node, X3D_ERR_NOT_FOUND,
            "the texture has no node in this session's scene");
    result = handleFor(s, node);
  });
}

x3d_status x3d_session_report_movie(x3d_session *pointer, const x3d_node *handle,
                                    const x3d_movie_report *report) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    const auto &r = required(report);
    require(r.struct_size >= offsetof(x3d_movie_report, has_sound) + sizeof r.has_sound,
            X3D_ERR_ARGUMENT, "x3d_movie_report.struct_size is too small");
    auto *movie = dynamic_cast<x3d::nodes::MovieTexture *>(node.get());
    require(movie, X3D_ERR_TYPE, "the node is not a MovieTexture");
    require(r.components <= 4, X3D_ERR_ARGUMENT, "components must be 0 to 4");
    require(r.width <= INT32_MAX && r.height <= INT32_MAX, X3D_ERR_ARGUMENT,
            "frame size exceeds SFInt32");
    require(std::isfinite(r.duration) && (r.duration > 0 || r.duration == 0 || r.duration == -1),
            X3D_ERR_ARGUMENT, "duration must be positive, 0 or -1");
    auto &ctx = session.runtime->context();
    if (r.width && r.height)
      runtime::extract::reportTextureLoaded(
          ctx, *movie,
          {static_cast<int>(r.width), static_cast<int>(r.height),
           static_cast<int>(r.components ? r.components : 3), 0});
    if (r.duration > 0) runtime::reportMovieDuration(ctx, *movie, r.duration);
    runtime::extract::reportMovieHasSound(ctx, *movie, r.has_sound != 0);
  });
}

x3d_status x3d_material_back(const x3d_material *pointer, const x3d_material **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &material = required(pointer);
    require(material.back != nullptr, X3D_ERR_NOT_FOUND, "material has no back material");
    result = material.back.get();
  });
}

x3d_status x3d_material_acoustic(const x3d_material *pointer, x3d_acoustic_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &material = required(pointer);
    const auto &acoustic = material.desc.acoustic;
    require(acoustic.has_value(), X3D_ERR_NOT_FOUND, "material has no acoustic properties");
    result.enabled = acoustic->enabled;
    result.absorption = acoustic->absorption;
    result.diffuse = acoustic->diffuse;
    result.refraction = acoustic->refraction;
    result.specular = acoustic->specular;
    result.description = acoustic->description.c_str();
  });
}

void x3d_material_free(x3d_material *material) { delete material; }

} // extern "C"
