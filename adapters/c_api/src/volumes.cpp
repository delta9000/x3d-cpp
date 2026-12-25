#include "c_api_internal.hpp"

#include "../../../runtime/io/dds/DdsDecode.hpp"
#include "../../../runtime/io/dicom/DicomDecode.hpp"
#include "../../../runtime/io/nrrd/NrrdDecode.hpp"
#include "../../../runtime/io/vol/VolDecode.hpp"
#include "Volume.hpp"

using namespace x3d::c_api;

struct x3d_volume {
  x3d_volume_data data{};
  std::vector<float> surfaceValues;
  std::vector<uint8_t> segmentEnabled;
  std::vector<x3d::c_api::TextureCopy> textures;
  std::vector<x3d_volume_style_data> styles;
};

struct x3d_voxels {
  runtime::extract::TexturePixels pixels;
};

namespace {

x3d_volume_style_kind styleKind(runtime::extract::VolumeStyle::Kind kind) {
  using K = runtime::extract::VolumeStyle::Kind;
  switch (kind) {
  case K::OpacityMap: return X3D_VOLUME_STYLE_OPACITY_MAP;
  case K::BoundaryEnhancement: return X3D_VOLUME_STYLE_BOUNDARY_ENHANCEMENT;
  case K::Cartoon: return X3D_VOLUME_STYLE_CARTOON;
  case K::Composed: return X3D_VOLUME_STYLE_COMPOSED;
  case K::EdgeEnhancement: return X3D_VOLUME_STYLE_EDGE_ENHANCEMENT;
  case K::Projection: return X3D_VOLUME_STYLE_PROJECTION;
  case K::SilhouetteEnhancement: return X3D_VOLUME_STYLE_SILHOUETTE_ENHANCEMENT;
  case K::Shaded: return X3D_VOLUME_STYLE_SHADED;
  case K::ToneMapped: return X3D_VOLUME_STYLE_TONE_MAPPED;
  case K::Blended: return X3D_VOLUME_STYLE_BLENDED;
  }
  throw Error{X3D_ERR_INTERNAL, "unknown volume style"};
}

x3d_volume_weight weightOf(runtime::extract::VolumeStyle::WeightFunction w) {
  using W = runtime::extract::VolumeStyle::WeightFunction;
  switch (w) {
  case W::Constant: return X3D_WEIGHT_CONSTANT;
  case W::Alpha1: return X3D_WEIGHT_ALPHA1;
  case W::Alpha2: return X3D_WEIGHT_ALPHA2;
  case W::OneMinusAlpha1: return X3D_WEIGHT_ONE_MINUS_ALPHA1;
  case W::OneMinusAlpha2: return X3D_WEIGHT_ONE_MINUS_ALPHA2;
  case W::Table: return X3D_WEIGHT_TABLE;
  }
  throw Error{X3D_ERR_INTERNAL, "unknown weight function"};
}

void copy4(float out[4], const x3d::core::SFColorRGBA &c) {
  out[0] = c.r;
  out[1] = c.g;
  out[2] = c.b;
  out[3] = c.a;
}

// Appends `styles` as one contiguous run of the flat table, then each one's
// children after it; returns the run's first index.
std::size_t flattenStyles(const std::vector<runtime::extract::VolumeStyle> &styles,
                          std::vector<x3d_volume_style_data> &flat) {
  using S = runtime::extract::VolumeStyle;
  const std::size_t first = flat.size();
  flat.resize(first + styles.size());
  for (std::size_t i = 0; i < styles.size(); ++i) {
    const S &s = styles[i];
    x3d_volume_style_data d{};
    d.kind = styleKind(s.kind);
    d.enabled = s.enabled;
    d.surface_normals = s.surfaceNormals;
    d.transfer_function = s.transferFunction;
    d.retained_opacity = s.retainedOpacity;
    d.boundary_opacity = s.boundaryOpacity;
    d.opacity_factor = s.opacityFactor;
    d.color_steps = s.colorSteps;
    copy4(d.orthogonal_color, s.orthogonalColor);
    copy4(d.parallel_color, s.parallelColor);
    copy4(d.edge_color, s.edgeColor);
    d.gradient_threshold = s.gradientThreshold;
    d.projection_type = s.projectionType == S::ProjectionType::Min       ? X3D_PROJECTION_MIN
                        : s.projectionType == S::ProjectionType::Average ? X3D_PROJECTION_AVERAGE
                                                                         : X3D_PROJECTION_MAX;
    d.intensity_threshold = s.intensityThreshold;
    d.silhouette_boundary_opacity = s.silhouetteBoundaryOpacity;
    d.silhouette_retained_opacity = s.silhouetteRetainedOpacity;
    d.silhouette_sharpness = s.silhouetteSharpness;
    d.lighting = s.lighting;
    d.shadows = s.shadows;
    d.henyey_greenstein = s.henyeyGreenstein;
    const runtime::extract::VolumeMaterial material = s.material.value_or(
        runtime::extract::VolumeMaterial{});
    d.has_material = s.material.has_value();
    copy3(d.diffuse, material.diffuseColor);
    copy3(d.specular, material.specularColor);
    copy3(d.emissive, material.emissiveColor);
    d.ambient_intensity = material.ambientIntensity;
    d.shininess = material.shininess;
    d.transparency = material.transparency;
    copy4(d.cool_color, s.coolColor);
    copy4(d.warm_color, s.warmColor);
    d.voxels = s.voxels;
    d.weight_constant1 = s.weightConstant1;
    d.weight_constant2 = s.weightConstant2;
    d.weight_function1 = weightOf(s.weightFunction1);
    d.weight_function2 = weightOf(s.weightFunction2);
    d.weight_transfer_function1 = s.weightTransferFunction1;
    d.weight_transfer_function2 = s.weightTransferFunction2;
    d.child_count = s.styles.size();
    flat[first + i] = d;
  }
  for (std::size_t i = 0; i < styles.size(); ++i)
    if (!styles[i].styles.empty()) {
      const std::size_t children = flattenStyles(styles[i].styles, flat);
      flat[first + i].first_child = children;
    }
  return first;
}

std::optional<runtime::extract::TexturePixels> decodeVoxels(const std::uint8_t *data, std::size_t size) {
  namespace io = runtime::io;
  if (io::nrrd::isNrrd(data, size)) return io::nrrd::decodeNrrd(data, size);
  if (io::dds::isDds(data, size)) return io::dds::decodeDds(data, size);
  if (io::dicom::isDicom(data, size)) return io::dicom::decodeDicom(data, size);
  // This one has no magic number, so it comes last.
  if (io::vol::isVol(data, size)) return io::vol::decodeVol(data, size);
  return std::nullopt;
}

} // namespace

extern "C" {

x3d_status x3d_session_item_volume(const x3d_session *pointer, uint32_t id, x3d_volume **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    require(item.volume != nullptr, X3D_ERR_ARGUMENT, "not a volume item");
    const auto &v = *item.volume;
    auto volume = std::make_unique<x3d_volume>();
    using K = runtime::extract::VolumeDesc::Kind;
    auto &d = volume->data;
    d.kind = v.kind == K::IsoSurface ? X3D_VOLUME_KIND_ISO_SURFACE
             : v.kind == K::Segmented ? X3D_VOLUME_KIND_SEGMENTED : X3D_VOLUME_KIND_DATA;
    copy3(d.dimensions, v.dimensions);
    d.voxels = v.voxels;
    d.gradients = v.gradients;
    d.segment_identifiers = v.segmentIdentifiers;
    for (const auto &ref : v.textures) volume->textures.push_back(copyTexture(ref));
    d.texture_count = volume->textures.size();
    flattenStyles(v.styles, volume->styles);
    d.style_count = v.styles.size();
    d.total_style_count = volume->styles.size();
    d.contour_step_size = v.contourStepSize;
    d.surface_tolerance = v.surfaceTolerance;
    volume->surfaceValues = v.surfaceValues;
    volume->segmentEnabled.assign(v.segmentEnabled.begin(), v.segmentEnabled.end());
    d.surface_values = volume->surfaceValues.empty() ? nullptr : volume->surfaceValues.data();
    d.surface_value_count = volume->surfaceValues.size();
    d.segment_enabled = volume->segmentEnabled.empty() ? nullptr : volume->segmentEnabled.data();
    d.segment_enabled_count = volume->segmentEnabled.size();
    result = volume.release();
  });
}

x3d_status x3d_volume_view(const x3d_volume *volume, x3d_volume_data *out, size_t size) {
  return fill(out, size, [&](auto &result) { result = required(volume).data; });
}

x3d_status x3d_volume_texture_at(const x3d_volume *pointer, size_t index, x3d_texture_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &volume = required(pointer);
    require(index < volume.textures.size(), X3D_ERR_NOT_FOUND, "no such volume texture");
    result = textureView(volume.textures[index]);
  });
}

x3d_status x3d_volume_style_at(const x3d_volume *pointer, size_t index, x3d_volume_style_data *out,
                               size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &volume = required(pointer);
    require(index < volume.styles.size(), X3D_ERR_NOT_FOUND, "no such volume style");
    result = volume.styles[index];
  });
}

void x3d_volume_free(x3d_volume *volume) { delete volume; }

x3d_status x3d_voxels_decode(const uint8_t *data, size_t size, x3d_voxels **out) {
  return boundary([&] {
    auto &result = output(out);
    require(data || size == 0, X3D_ERR_ARGUMENT, "data is null");
    auto pixels = decodeVoxels(data, size);
    require(pixels && pixels->layers == 1, X3D_ERR_PARSE, "not a volume file that can be read");
    result = new x3d_voxels{std::move(*pixels)};
  });
}

x3d_status x3d_voxels_view(const x3d_voxels *voxels, x3d_voxel_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &pixels = required(voxels).pixels;
    result.width = pixels.width;
    result.height = pixels.height;
    result.depth = pixels.depth;
    result.components = pixels.components ? pixels.components : 4;
    result.rgba = pixels.rgba.data();
  });
}

void x3d_voxels_free(x3d_voxels *voxels) { delete voxels; }

} // extern "C"
