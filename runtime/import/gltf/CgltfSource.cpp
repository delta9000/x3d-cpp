// CgltfSource.cpp — glTF 2.0 -> ImportScene.
//
// Read: every scene root, node TRS / matrices, EXT_mesh_gpu_instancing,
// triangle / strip / fan / line / point primitives, POSITION, NORMAL, TANGENT, every
// TEXCOORD_n (flipped to X3D's bottom-left origin), COLOR_0, JOINTS_n /
// WEIGHTS_n, morph targets, metallic-roughness and unlit materials with their
// extension values, samplers, KHR_texture_transform (baked into texture
// coordinates), perspective and orthographic cameras, KHR_lights_punctual,
// skins, X3D environment extras, and animations including KHR_animation_pointer channels.
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#define CGLTF_IMPLEMENTATION
#include "cgltf/cgltf.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#ifdef X3D_HAVE_DRACO
#include "../../ResourceBudget.hpp"
#include "draco/compression/mesh/mesh_edgebreaker_decoder.h"
#include "draco/compression/mesh/mesh_sequential_decoder.h"
#include "draco/compression/point_cloud/point_cloud_kd_tree_decoder.h"
#include "draco/compression/point_cloud/point_cloud_sequential_decoder.h"
#include "draco/core/varint_decoding.h"
#include <array>
#include <deque>
#include <type_traits>
#endif

#undef CGLTF_IMPLEMENTATION
#include "CgltfSource.hpp"
#include "FeatureMetadata.hpp"
#include "../SidecarFile.hpp"
#include "../splats/SplatSource.hpp"
#ifdef X3D_CPP_BUILD_KTX2
#include "../../io/ktx2/Ktx2Input.hpp"
#endif
#include "FilePath.hpp"
#include "FromChars.hpp"
#include "GltfExtras.hpp"
#include "JsonLite.hpp"
#include "RecursionLimits.hpp"
#include "vendor/meshoptimizer/meshoptimizer.h"
#include "x3d/core/X3Denums.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace x3d::runtime::importer {
namespace {
using Content = ImportWarning::Content;
using Effect = ImportWarning::Effect;

std::string str(const char *s) { return s ? s : ""; }

std::optional<json::Document> parseExtras(const cgltf_extras &extras) {
  if (!extras.data) return {};
  try {
    return json::parseComplete(extras.data);
  } catch (const std::runtime_error &) {
    return {};
  }
}

std::optional<float> numberOf(const json::Value *value) {
  if (!value || !value->isNumber()) return std::nullopt;
  const auto &token = value->numberLexeme();
  float number;
  const auto result = codec::fromChars(token.data(), token.data() + token.size(), number);
  if (result.ec != std::errc{} || !std::isfinite(number)) return std::nullopt;
  return number;
}

std::optional<Vec3> colorOf(const json::Value *value) {
  if (!value || !value->isArray() || value->array().size() != 3) return std::nullopt;
  const auto r = numberOf(&value->array()[0]);
  const auto g = numberOf(&value->array()[1]);
  const auto b = numberOf(&value->array()[2]);
  if (!r || !g || !b) return std::nullopt;
  return Vec3{*r, *g, *b};
}

template <class T>
bool readArray(const json::Value *value, std::vector<T> &out,
               std::optional<T> (*read)(const json::Value *)) {
  if (!value) return true;
  if (!value->isArray()) return false;
  out.clear();
  for (const auto &entry : value->array()) {
    const auto v = read(&entry);
    if (!v) return false;
    out.push_back(*v);
  }
  return true;
}

ImportFog readFog(const json::Value &entry) {
  ImportFog fog;
  if (const auto *type = entry.member("fogType"); type && type->isString())
    fog.exponential = type->str() == "EXPONENTIAL";
  fog.color = colorOf(entry.member("color")).value_or(fog.color);
  fog.visibilityRange = numberOf(entry.member("visibilityRange")).value_or(0);
  return fog;
}

void readLocalFogs(const json::Value &x3d, std::vector<ImportFog> &out) {
  const auto *fogs = x3d.member("localFogs");
  if (!fogs || !fogs->isArray()) return;
  for (const auto &entry : fogs->array())
    if (entry.isObject()) out.push_back(readFog(entry));
}

/// glTF extensions this backend implements; a file that requires any other
/// is refused, as the glTF specification asks.
bool supportedRequired(const std::string &ext) {
  static const std::set<std::string> kSupported = {
#ifdef X3D_HAVE_DRACO
      "KHR_draco_mesh_compression",
#endif
#ifdef X3D_CPP_BUILD_KTX2
      "KHR_texture_basisu",
#endif
      "KHR_lights_punctual",       "KHR_materials_unlit",
      "KHR_texture_transform",     "KHR_materials_emissive_strength",
      "EXT_texture_webp",
      "KHR_mesh_quantization",     "KHR_animation_pointer",
      "KHR_materials_ior",         "KHR_materials_clearcoat",
      "KHR_materials_specular",
      "KHR_materials_pbrSpecularGlossiness",
      "EXT_mesh_features",         "EXT_structural_metadata",
      "KHR_gaussian_splatting",    "KHR_gaussian_splatting_compression_spz_2",
      "EXT_mesh_gpu_instancing",   "KHR_gaussian_splatting_compression_spz",
      "EXT_meshopt_compression",   "KHR_meshopt_compression",
      "KHR_materials_transmission", "KHR_node_visibility"};
  return kSupported.count(ext) > 0;
}

/// The other material extensions change how a surface shades, not what the
/// file holds: the model imports without that effect, with a warning, even
/// when the file requires the extension.
bool materialExtension(const std::string &ext) { return ext.starts_with("KHR_materials_"); }

/// KHR_node_visibility of a node; TRUE when absent or malformed.
bool nodeVisible(const cgltf_node &node) {
  for (cgltf_size e = 0; e < node.extensions_count; ++e) {
    if (str(node.extensions[e].name) != "KHR_node_visibility" || !node.extensions[e].data) continue;
    try {
      const auto doc = json::parseComplete(node.extensions[e].data);
      const auto *visible = doc.root().member("visible");
      return !visible || !visible->isBool() || visible->boolean;
    } catch (const std::runtime_error &) {
      return true;
    }
  }
  return true;
}

const cgltf_extension *splatExtension(const cgltf_primitive &prim) {
  for (cgltf_size e = 0; e < prim.extensions_count; ++e)
    if (str(prim.extensions[e].name) == "KHR_gaussian_splatting") return &prim.extensions[e];
  return nullptr;
}
bool linearSplats(const cgltf_extension &ext) {
  return str(ext.data).find("lin_rec709_display") != std::string::npos;
}

/// Meshes of the primitives whose splats are an SPZ payload.
using SpzMeshes = std::unordered_map<const cgltf_primitive *, ImportMesh>;

/// KHR_gaussian_splatting_compression_spz_2 (a draft; its first form had no
/// suffix): the primitive's splats are one .spz file in a buffer view. Values
/// are used as stored, like CesiumJS does for 3D Tiles. A writer that kept .spz
/// axes shows in the POSITION bounds: when they are the payload's only with X
/// and Z negated, it is turned. Cesium ion writes placeholder bounds of -1 to 1.
SpzMeshes decodeSpzPrimitives(const cgltf_data &data, std::size_t budget,
                              ImportWarnings &warnings, std::size_t &splats) {
  SpzMeshes out;
  for (cgltf_size m = 0; m < data.meshes_count; ++m)
    for (cgltf_size p = 0; p < data.meshes[m].primitives_count; ++p) {
      const cgltf_primitive &prim = data.meshes[m].primitives[p];
      const cgltf_extension *ext = splatExtension(prim);
      if (!ext || str(ext->data).find("KHR_gaussian_splatting_compression_spz") == std::string::npos) continue;
      const auto fail = [&](const std::string &why) {
        throw std::runtime_error("glTF: SPZ splats of mesh " + std::to_string(m) + ": " + why);
      };
      const auto doc = json::parseComplete(ext->data);
      const auto *nested = doc.root().member("extensions");
      const auto *spz = nested ? nested->member("KHR_gaussian_splatting_compression_spz_2") : nullptr;
      if (nested && !spz) spz = nested->member("KHR_gaussian_splatting_compression_spz");
      if (!spz) continue;
      const auto *field = spz->member("bufferView");
      cgltf_size index = data.buffer_views_count;
      if (field && field->isNumber()) {
        const auto token = field->numberLexeme();
        std::from_chars(token.data(), token.data() + token.size(), index);
      }
      if (index >= data.buffer_views_count) fail("invalid bufferView");
      const cgltf_buffer_view &view = data.buffer_views[index];
      const std::uint8_t *bytes = cgltf_buffer_view_data(&view);
      if (!bytes) fail("bufferView has no data");
      ImportMesh mesh;
      unsigned axes = 0;
      try {
        mesh = decodeSpz({bytes, view.size}, budget, warnings, axes);
      } catch (const ::x3d::ParseResourceLimitError &) {
        throw;
      } catch (const std::runtime_error &e) {
        fail(e.what());
      }
      mesh.splats->linearColor = linearSplats(*ext);
      splats += mesh.positions.size();
      const cgltf_accessor *a = nullptr;
      for (cgltf_size i = 0; i < prim.attributes_count; ++i)
        if (prim.attributes[i].type == cgltf_attribute_type_position) a = prim.attributes[i].data;
      if (a) {
        if (a->count != mesh.positions.size()) fail("the payload does not have POSITION's count");
        if (a->type == cgltf_type_vec3 && a->has_min && a->has_max) {
          Vec3 lo = mesh.positions[0], hi = lo;
          for (const Vec3 &v : mesh.positions) {
            lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
            hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
          }
          const auto fits = [&](float x0, float x1, float z0, float z1) {
            return std::abs(x0 - a->min[0]) + std::abs(x1 - a->max[0]) + std::abs(z0 - a->min[2]) +
                       std::abs(z1 - a->max[2]) <= 0.01f * (x1 - x0 + z1 - z0);
          };
          if (fits(-hi.x, -lo.x, -hi.z, -lo.z) && !fits(lo.x, hi.x, lo.z, hi.z)) mirrorSplats(mesh, 5);
        }
      }
      out.emplace(&prim, std::move(mesh));
    }
  return out;
}

struct MeshoptView {
  cgltf_size index;
  cgltf_meshopt_compression stream;
  bool color = false;
  cgltf_buffer decoded{};
};

std::runtime_error meshoptError(cgltf_size view, const char *why, const std::string &path) {
  return std::runtime_error("glTF: meshopt buffer view " + std::to_string(view) + ": " + why + " in " + path);
}

// cgltf 1.14 parses EXT directly and keeps KHR as an unprocessed extension.
MeshoptView readKhrMeshopt(cgltf_data &data, cgltf_size index, const char *raw, const std::string &path) {
  MeshoptView entry{index, {}};
  auto &stream = entry.stream;
  const auto doc = [&] {
    try {
      return json::parseComplete(raw);
    } catch (const std::runtime_error &) {
      throw meshoptError(index, "invalid extension JSON", path);
    }
  }();
  const auto &root = doc.root();
  const auto size = [&](std::string_view key, bool required = true) {
    const auto *field = root.member(key);
    if (!field && !required) return cgltf_size{0};
    if (field && field->isNumber()) {
      const auto token = field->numberLexeme();
      cgltf_size result = 0;
      const auto parsed = std::from_chars(token.data(), token.data() + token.size(), result);
      if (parsed.ec == std::errc{} && parsed.ptr == token.data() + token.size()) return result;
    }
    throw meshoptError(index, "invalid integer field", path);
  };
  const cgltf_size buffer = size("buffer");
  if (buffer >= data.buffers_count) throw meshoptError(index, "invalid source buffer", path);
  stream.buffer = &data.buffers[buffer];
  stream.offset = size("byteOffset", false);
  stream.size = size("byteLength");
  stream.count = size("count");
  stream.stride = size("byteStride");
  const auto *mode = root.member("mode");
  if (mode && mode->str() == "ATTRIBUTES") stream.mode = cgltf_meshopt_compression_mode_attributes;
  else if (mode && mode->str() == "TRIANGLES") stream.mode = cgltf_meshopt_compression_mode_triangles;
  else if (mode && mode->str() == "INDICES") stream.mode = cgltf_meshopt_compression_mode_indices;
  else throw meshoptError(index, "invalid mode", path);
  const auto *filter = root.member("filter");
  if (!filter || filter->str() == "NONE") stream.filter = cgltf_meshopt_compression_filter_none;
  else if (filter->str() == "OCTAHEDRAL") stream.filter = cgltf_meshopt_compression_filter_octahedral;
  else if (filter->str() == "QUATERNION") stream.filter = cgltf_meshopt_compression_filter_quaternion;
  else if (filter->str() == "EXPONENTIAL") stream.filter = cgltf_meshopt_compression_filter_exponential;
  else if (filter->str() == "COLOR") entry.color = true;
  else throw meshoptError(index, "invalid filter", path);
  return entry;
}

std::vector<MeshoptView> meshoptViews(cgltf_data &data, const std::string &path) {
  std::vector<MeshoptView> result;
  for (cgltf_size i = 0; i < data.buffer_views_count; ++i) {
    const auto &view = data.buffer_views[i];
    if (view.has_meshopt_compression) result.push_back({i, view.meshopt_compression});
    for (cgltf_size e = 0; e < view.extensions_count; ++e) {
      const auto &ext = view.extensions[e];
      if (std::string_view(ext.name) != "KHR_meshopt_compression") continue;
      if (!result.empty() && result.back().index == i)
        throw meshoptError(i, "multiple compression extensions", path);
      result.push_back(readKhrMeshopt(data, i, ext.data, path));
    }
  }
  return result;
}

cgltf_result loadBufferUris(const cgltf_options &options, cgltf_data &data, const std::string &path) {
  // byteLength is a claim: cgltf allocates that much before it decodes a data URI.
  for (cgltf_size i = 0; i < data.buffers_count; ++i) {
    const std::string_view uri = data.buffers[i].uri ? data.buffers[i].uri : "";
    const auto comma = uri.find(',');
    if (uri.starts_with("data:") && comma != uri.npos &&
        data.buffers[i].size > (uri.size() - comma) / 4 * 3 + 3)
      return cgltf_result_data_too_short;
  }
  return cgltf_load_buffers(&options, &data, path.c_str());
}

cgltf_result loadBuffers(const cgltf_options &options, cgltf_data &data, const std::string &path,
                         const std::vector<MeshoptView> &compressed) {
  if (compressed.empty()) return loadBufferUris(options, data, path);

  // A fallback may share a buffer with data we need. Skip I/O only for
  // buffers whose only consumers are the fallback sides of compressed views.
  enum Use { Unused, Fallback, Needed };
  std::vector<Use> uses(data.buffers_count, Unused);
  std::vector<char *> uris(data.buffers_count);
  auto next = compressed.begin();
  for (cgltf_size i = 0; i < data.buffer_views_count; ++i) {
    const auto *buffer = data.buffer_views[i].buffer;
    if (next != compressed.end() && next->index == i) {
      if (buffer && uses[buffer - data.buffers] == Unused) uses[buffer - data.buffers] = Fallback;
      if (next->stream.buffer) uses[next->stream.buffer - data.buffers] = Needed;
      ++next;
    } else if (buffer) {
      uses[buffer - data.buffers] = Needed;
    }
  }
  for (cgltf_size i = 0; i < data.buffers_count; ++i)
    if (uses[i] == Fallback) {
      uris[i] = data.buffers[i].uri;
      data.buffers[i].uri = nullptr;
    }
  const void *bin = data.bin;
  if (!uses.empty() && uses.front() == Fallback) data.bin = nullptr;
  const auto result = loadBufferUris(options, data, path);
  data.bin = bin;
  for (cgltf_size i = 0; i < data.buffers_count; ++i)
    if (uses[i] == Fallback) data.buffers[i].uri = uris[i];
  return result;
}

void decodeMeshoptViews(cgltf_data &data, std::vector<MeshoptView> &compressed,
                        cgltf_size viewBudget, const std::string &path) {
  // Fallback lengths are claims. Bound the actual allocations across views.
  cgltf_size remainingBytes = cgltf_size{512} << 20;
  for (auto &entry : compressed) {
    auto &view = data.buffer_views[entry.index];
    const auto &stream = entry.stream;
    const auto fail = [&](const char *why) { return meshoptError(entry.index, why, path); };
    if (!stream.buffer || !stream.buffer->data || stream.size == 0 ||
        stream.offset > stream.buffer->size || stream.size > stream.buffer->size - stream.offset)
      throw fail("missing or out-of-range compressed payload");

    const cgltf_size stride = stream.stride;
    const cgltf_size count = stream.count;
    if (stride == 0 || count == 0 || count > std::min(viewBudget, remainingBytes) / stride)
      throw fail("decoded size exceeds the import budget or is zero");
    const cgltf_size size = count * stride;
    if (size != view.size || (view.stride && stride != view.stride))
      throw fail("decoded size or stride does not match the buffer view");

    using Decoder = int (*)(void *, size_t, size_t, const unsigned char *, size_t);
    Decoder decode = nullptr;
    switch (stream.mode) {
      case cgltf_meshopt_compression_mode_attributes:
        if (stride % 4 != 0 || stride > 256) throw fail("invalid attribute stride");
        decode = meshopt_decodeVertexBuffer;
        break;
      case cgltf_meshopt_compression_mode_triangles:
        if (count % 3 != 0) throw fail("invalid triangle count");
        decode = meshopt_decodeIndexBuffer;
        break;
      case cgltf_meshopt_compression_mode_indices: decode = meshopt_decodeIndexSequence; break;
      default: throw fail("invalid compression mode");
    }
    if (stream.mode != cgltf_meshopt_compression_mode_attributes &&
        ((stride != 2 && stride != 4) || stream.filter != cgltf_meshopt_compression_filter_none || entry.color))
      throw fail("invalid stride or filter for index data");

    void (*filter)(void *, size_t, size_t) = nullptr;
    switch (stream.filter) {
      case cgltf_meshopt_compression_filter_none:
        if (entry.color) {
          if (stride != 4 && stride != 8) throw fail("invalid color filter stride");
          filter = meshopt_decodeFilterColor;
        }
        break;
      case cgltf_meshopt_compression_filter_octahedral:
        if (stride != 4 && stride != 8) throw fail("invalid octahedral filter stride");
        filter = meshopt_decodeFilterOct;
        break;
      case cgltf_meshopt_compression_filter_quaternion:
        if (stride != 8) throw fail("invalid quaternion filter stride");
        filter = meshopt_decodeFilterQuat;
        break;
      case cgltf_meshopt_compression_filter_exponential: filter = meshopt_decodeFilterExp; break;
      default: throw fail("invalid compression filter");
    }

    // cgltf_free owns buffer_view.data and releases it on success or failure.
    view.data = data.memory.alloc_func(data.memory.user_data, size);
    if (!view.data) throw std::bad_alloc();
    const auto *payload = static_cast<const unsigned char *>(stream.buffer->data) + stream.offset;
    if (decode(view.data, count, stride, payload, stream.size) != 0)
      throw fail("invalid compressed payload");
    if (filter == meshopt_decodeFilterOct || filter == meshopt_decodeFilterColor) {
      // The scalar filters divide by a scale encoded in Z or alpha.
      const cgltf_size width = stride / 4;
      const cgltf_size scale = (entry.color ? 3 : 2) * width;
      const auto *attributes = static_cast<const unsigned char *>(view.data);
      for (cgltf_size i = scale; i < size; i += stride)
        if (attributes[i] == 0 && (width == 1 || attributes[i + 1] == 0))
          throw fail("zero scale in filtered attributes");
    }
    if (filter) filter(view.data, count, stride);
    remainingBytes -= size;

    // cgltf 1.14's index validation reads the backing buffer directly.
    entry.decoded.data = view.data;
    entry.decoded.size = size;
    view.buffer = &entry.decoded;
    view.offset = 0;
  }
}

// Check decoded accessor ranges before cgltf's unchecked size arithmetic and
// sparse index scan. Sparse unpacking in this cgltf uses the accessor stride.
bool meshoptAccessorInBounds(const cgltf_accessor &a) {
  const auto fits = [](const cgltf_buffer_view *view, cgltf_size offset, cgltf_size count,
                       cgltf_size stride, cgltf_size element) {
    return !view || !view->data ||
           (count > 0 && stride > 0 && element > 0 && offset <= view->size &&
            element <= view->size - offset && count - 1 <= (view->size - offset - element) / stride);
  };
  const cgltf_size element = cgltf_calc_size(a.type, a.component_type);
  if (!fits(a.buffer_view, a.offset, a.count, a.stride, element)) return false;
  if (!a.is_sparse) return true;
  const auto &sparse = a.sparse;
  const cgltf_size indexSize = cgltf_component_size(sparse.indices_component_type);
  return fits(sparse.indices_buffer_view, sparse.indices_byte_offset, sparse.count, indexSize, indexSize) &&
         fits(sparse.values_buffer_view, sparse.values_byte_offset, sparse.count,
              std::max(a.stride, element), element);
}

#ifdef X3D_HAVE_DRACO
constexpr cgltf_size kMaxDracoAttributes = 32;

void dracoCheck(bool ok, const char *why) {
  if (!ok) throw std::runtime_error(std::string("glTF: Draco ") + why);
}

// Metadata precedes connectivity. Validate the entire tree without allocations
// before Draco reserves child lists or constructs metadata objects.
bool dracoMetadata(draco::DecoderBuffer &in, unsigned depth, unsigned &items) {
  const auto skip = [&](uint32_t n) {
    if (n > in.remaining_size()) return false;
    in.Advance(n);
    return true;
  };
  uint32_t count;
  if (depth > 64 || !draco::DecodeVarint(&count, &in) || count > items) return false;
  items -= count;
  for (uint32_t i = 0; i < count; ++i) {
    uint8_t name;
    uint32_t bytes;
    if (!in.Decode(&name) || !skip(name) || !draco::DecodeVarint(&bytes, &in) || !skip(bytes))
      return false;
  }
  if (!draco::DecodeVarint(&count, &in) || count > items) return false;
  items -= count;
  for (uint32_t i = 0; i < count; ++i) {
    uint8_t name;
    if (!in.Decode(&name) || !skip(name) || !dracoMetadata(in, depth + 1, items)) return false;
  }
  return true;
}

struct DracoLayout {
  cgltf_size points;
  cgltf_size faces;
  cgltf_size attributes;
};

// Connectivity and attribute data are separate stages in Draco. Attribute
// descriptors follow compressed connectivity, so inspect them at the decoder
// boundary, before it sizes its mappings, attribute buffers and transforms.
template<class Base>
class GltfDracoDecoder final : public Base {
public:
  explicit GltfDracoDecoder(DracoLayout layout) : layout_(layout) {}

private:
  DracoLayout layout_;

  bool DecodePointAttributes() override {
    if (this->point_cloud()->num_points() != layout_.points) return false;
    draco::DecoderBuffer in = *this->buffer();
    uint8_t groups;
    if (!in.Decode(&groups) || !groups || groups > kMaxDracoAttributes) return false;
    if constexpr (std::is_same_v<Base, draco::MeshEdgebreakerDecoder>) {
      // data id, element type and traversal method for each decoder
      if (3 * groups > in.remaining_size()) return false;
      in.Advance(3 * groups);
    }
    uint32_t attributes = 0;
    for (unsigned i = 0; i < groups; ++i) {
      uint32_t count;
      if (!draco::DecodeVarint(&count, &in) || !count || count > kMaxDracoAttributes - attributes)
        return false;
      attributes += count;
      std::array<uint8_t, kMaxDracoAttributes> widths{};
      for (unsigned j = 0; j < count; ++j) {
        uint8_t kind, type, normalized;
        uint32_t id;
        if (!in.Decode(&kind) || !in.Decode(&type) || !in.Decode(&widths[j]) ||
            !in.Decode(&normalized) || !draco::DecodeVarint(&id, &in) ||
            widths[j] == 0 || widths[j] > 4 || type < draco::DT_INT8 || type > draco::DT_FLOAT32 ||
            type == draco::DT_INT64 || type == draco::DT_UINT64 || normalized > 1 ||
            (kind == draco::GeometryAttribute::POSITION && widths[j] != 3) ||
            (kind == draco::GeometryAttribute::NORMAL && widths[j] != 3))
          return false;
      }
      if constexpr (!std::is_same_v<Base, draco::PointCloudKdTreeDecoder>) {
        for (unsigned j = 0; j < count; ++j) {
          uint8_t codec;
          if (!in.Decode(&codec) || codec > draco::SEQUENTIAL_ATTRIBUTE_ENCODER_NORMALS ||
              (codec == draco::SEQUENTIAL_ATTRIBUTE_ENCODER_NORMALS && widths[j] != 3))
            return false;
        }
      }
    }
    if (attributes < layout_.attributes ||
        layout_.points > kMaxDecompressedBytes / (64 * attributes)) return false;
    return Base::DecodePointAttributes();
  }
};

std::unique_ptr<draco::PointCloud> readDracoGeometry(const cgltf_buffer_view &view, DracoLayout &layout,
                                                     bool triangles) {
  const auto *bytes = cgltf_buffer_view_data(&view);
  dracoCheck(bytes && view.size <= kMaxDecompressedBytes, "payload exceeds import budget or is missing");
  draco::DecoderBuffer payload;
  payload.Init(reinterpret_cast<const char *>(bytes), view.size);
  draco::DecoderBuffer in = payload;
  draco::DracoHeader header;
  dracoCheck(draco::PointCloudDecoder::DecodeHeader(&in, &header).ok() &&
             header.encoder_type == (triangles ? draco::TRIANGULAR_MESH : draco::POINT_CLOUD) &&
             header.version_major == 2 && header.version_minor == (triangles ? 2 : 3) &&
             header.encoder_method <= 1 && !(header.flags & ~METADATA_FLAG_MASK), "invalid geometry header");
  if (header.flags & METADATA_FLAG_MASK) {
    uint32_t count, id;
    unsigned items = 4096;
    dracoCheck(draco::DecodeVarint(&count, &in) && count <= kMaxDracoAttributes, "invalid metadata");
    for (uint32_t i = 0; i < count; ++i)
      dracoCheck(draco::DecodeVarint(&id, &in) && dracoMetadata(in, 0, items), "invalid attribute metadata");
    dracoCheck(dracoMetadata(in, 0, items), "invalid geometry metadata");
  }

  uint32_t vertices = 0, faces = 0;
  if (!triangles) {
    dracoCheck(in.Decode(&vertices) && vertices == layout.points, "point count mismatch");
  } else {
    uint8_t seamSets = 0;
    if (header.encoder_method == draco::MESH_EDGEBREAKER_ENCODING) {
      uint8_t traversal;
      dracoCheck(in.Decode(&traversal) && draco::DecodeVarint(&vertices, &in) &&
                 draco::DecodeVarint(&faces, &in) && in.Decode(&seamSets) &&
                 vertices <= layout.points && seamSets <= kMaxDracoAttributes, "invalid connectivity");
    } else {
      dracoCheck(draco::DecodeVarint(&faces, &in) && draco::DecodeVarint(&vertices, &in) &&
                 vertices == layout.points, "invalid sequential connectivity");
    }
    dracoCheck(vertices && faces && faces <= kMaxDecompressedBytes / (128u + 48u * seamSets) &&
               (!layout.faces || layout.faces == faces), "face count exceeds budget or mismatches indices");
    layout.faces = faces;
    parse_meter::checkFieldElements(3u * faces);
  }
  const draco::DecoderOptions options;
  if (triangles) {
    auto mesh = std::make_unique<draco::Mesh>();
    auto status = header.encoder_method == draco::MESH_EDGEBREAKER_ENCODING
        ? GltfDracoDecoder<draco::MeshEdgebreakerDecoder>(layout).Decode(options, &payload, mesh.get())
        : GltfDracoDecoder<draco::MeshSequentialDecoder>(layout).Decode(options, &payload, mesh.get());
    dracoCheck(status.ok() && mesh->num_faces() == layout.faces, "invalid mesh payload");
    return mesh;
  }
  auto cloud = std::make_unique<draco::PointCloud>();
  auto status = header.encoder_method == draco::POINT_CLOUD_KD_TREE_ENCODING
      ? GltfDracoDecoder<draco::PointCloudKdTreeDecoder>(layout).Decode(options, &payload, cloud.get())
      : GltfDracoDecoder<draco::PointCloudSequentialDecoder>(layout).Decode(options, &payload, cloud.get());
  dracoCheck(status.ok(), "invalid point payload");
  return cloud;
}

// Each compressed primitive owns its decoded accessors. glTF permits sharing
// an accessor descriptor with another primitive that has different data.
struct DracoAccessor {
  cgltf_accessor accessor;
  cgltf_buffer_view view{};
  cgltf_buffer buffer{};
  std::vector<uint8_t> bytes;

  explicit DracoAccessor(const cgltf_accessor &description) : accessor(description) {
    accessor.stride = cgltf_calc_size(accessor.type, accessor.component_type);
    accessor.buffer_view = &view;
    accessor.offset = 0;
    accessor.is_sparse = false;
    bytes.resize(accessor.count * accessor.stride);
    buffer.size = view.size = bytes.size();
    buffer.data = bytes.data();
    view.buffer = &buffer;
  }
};

template<class T>
void copyDracoAttribute(const draco::PointAttribute &attr, DracoAccessor &out) {
  const auto components = static_cast<int8_t>(attr.num_components());
  for (uint32_t i = 0; i < out.accessor.count; ++i) {
    const auto index = attr.mapped_index(draco::PointIndex(i));
    std::array<T, 4> value{};
    dracoCheck(index.value() < attr.size() && attr.ConvertValue(index, components, value.data()),
               "invalid attribute value");
    std::memcpy(out.bytes.data() + i * out.accessor.stride, value.data(), out.accessor.stride);
  }
}

void decodeDraco(cgltf_primitive &prim, std::deque<DracoAccessor> &storage, cgltf_size &remaining) {
  const auto &ext = prim.draco_mesh_compression;
  const bool triangles = prim.type == cgltf_primitive_type_triangles;
  dracoCheck(triangles || prim.type == cgltf_primitive_type_points, "unsupported primitive mode");
  dracoCheck(ext.buffer_view && ext.attributes_count && ext.attributes_count <= kMaxDracoAttributes &&
             prim.attributes_count && prim.attributes_count <= kMaxDracoAttributes, "invalid attributes");
  if (auto *meter = parse_meter::active()) meter->limits.budget.check("Draco");
  DracoLayout layout{prim.attributes[0].data->count, 0, ext.attributes_count};
  dracoCheck(layout.points && layout.points <= kMaxDecompressedBytes / 64, "vertex count exceeds budget");
  parse_meter::checkFieldElements(layout.points);

  std::array<cgltf_attribute *, kMaxDracoAttributes> attributes{};
  const auto charge = [&](cgltf_size count, cgltf_size size) {
    dracoCheck(size && count <= remaining / size, "decoded size exceeds import budget");
    remaining -= count * size;
  };
  for (cgltf_size i = 0; i < ext.attributes_count; ++i) {
    const auto &mapping = ext.attributes[i];
    for (cgltf_size j = 0; j < prim.attributes_count; ++j)
      if (std::strcmp(prim.attributes[j].name, mapping.name) == 0) attributes[i] = &prim.attributes[j];
    dracoCheck(attributes[i], "semantic has no primitive accessor");
    for (cgltf_size j = 0; j < i; ++j)
      dracoCheck(attributes[j] != attributes[i] && ext.attributes[j].draco_id != mapping.draco_id,
                 "duplicate attribute mapping");
    const auto &a = *attributes[i]->data;
    dracoCheck(a.count == layout.points && a.type >= cgltf_type_scalar && a.type <= cgltf_type_vec4,
               "accessor shape mismatch");
    charge(a.count, cgltf_calc_size(a.type, a.component_type));
  }
  if (triangles && prim.indices) {
    dracoCheck(prim.indices->type == cgltf_type_scalar && prim.indices->count && prim.indices->count % 3 == 0 &&
               (prim.indices->component_type == cgltf_component_type_r_8u ||
                prim.indices->component_type == cgltf_component_type_r_16u ||
                prim.indices->component_type == cgltf_component_type_r_32u), "invalid index accessor");
    layout.faces = prim.indices->count / 3;
    charge(prim.indices->count, sizeof(uint32_t));
  }
  auto cloud = readDracoGeometry(*ext.buffer_view, layout, triangles);
  for (cgltf_size i = 0; i < ext.attributes_count; ++i) {
    const auto *attr = cloud->GetAttributeByUniqueId(ext.attributes[i].draco_id);
    auto &target = *attributes[i];
    dracoCheck(attr && attr->num_components() == cgltf_num_components(target.data->type) &&
               (attr->is_mapping_identity() || attr->indices_map_size() == layout.points),
               "attribute ID or dimensions mismatch");
    auto &out = storage.emplace_back(*target.data);
    switch (out.accessor.component_type) {
      case cgltf_component_type_r_8: copyDracoAttribute<int8_t>(*attr, out); break;
      case cgltf_component_type_r_8u: copyDracoAttribute<uint8_t>(*attr, out); break;
      case cgltf_component_type_r_16: copyDracoAttribute<int16_t>(*attr, out); break;
      case cgltf_component_type_r_16u: copyDracoAttribute<uint16_t>(*attr, out); break;
      case cgltf_component_type_r_32u: copyDracoAttribute<uint32_t>(*attr, out); break;
      case cgltf_component_type_r_32f: copyDracoAttribute<float>(*attr, out); break;
      default: dracoCheck(false, "invalid component type");
    }
    target.data = &out.accessor;
  }
  if (triangles) {
    const auto &mesh = static_cast<const draco::Mesh &>(*cloud);
    cgltf_accessor index{};
    index.count = 3 * layout.faces;
    index.type = cgltf_type_scalar;
    index.component_type = cgltf_component_type_r_32u;
    if (!prim.indices) charge(index.count, sizeof(uint32_t));
    auto &out = storage.emplace_back(index);
    for (uint32_t f = 0; f < layout.faces; ++f) {
      const auto &face = mesh.face(draco::FaceIndex(f));
      for (unsigned j = 0; j < 3; ++j) {
        const uint32_t vertex = face[j].value();
        dracoCheck(vertex < layout.points, "face index out of range");
        std::memcpy(out.bytes.data() + (f * 3 + j) * sizeof(vertex), &vertex, sizeof(vertex));
      }
    }
    prim.indices = &out.accessor;
  }
}
#endif

/// Base64 decode for data: URIs (RFC 4648 §4, and the §5 URL-safe alphabet).
/// Whitespace is skipped; any other character outside the alphabet, data after
/// the '=' padding, or a dangling 6-bit group fails with an empty result.
std::vector<std::uint8_t> b64decode(const char *s, std::size_t maxBytes) {
  auto digit = [](char c) -> int {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
  };
  std::vector<std::uint8_t> out;
  std::uint32_t val = 0;
  int bits = 0, groups = 0;
  bool padded = false;
  for (; *s; ++s) {
    if (std::isspace(static_cast<unsigned char>(*s))) continue;
    if (*s == '=') {
      padded = true;
      continue;
    }
    const int d = digit(*s);
    if (d < 0 || padded) return {};
    val = ((val << 6) | static_cast<std::uint32_t>(d)) & 0xFFFFFFu;
    bits += 6;
    ++groups;
    if (bits >= 8) {
      bits -= 8;
      if (out.size() == maxBytes) throw std::runtime_error("glTF image exceeds the input limit");
      out.push_back(static_cast<std::uint8_t>((val >> bits) & 0xFF));
    }
  }
  if (groups % 4 == 1) return {}; // 6 bits cannot end a byte
  return out;
}

TextureWrap wrapOf(cgltf_int w) {
  switch (w) {
    case 33071: return TextureWrap::ClampToEdge;
    case 33648: return TextureWrap::MirroredRepeat;
    default: return TextureWrap::Repeat;
  }
}

TextureFilter filterOf(cgltf_int f) {
  switch (f) {
    case 9728: return TextureFilter::Nearest;
    case 9729: return TextureFilter::Linear;
    case 9984: return TextureFilter::NearestMipmapNearest;
    case 9985: return TextureFilter::LinearMipmapNearest;
    case 9986: return TextureFilter::NearestMipmapLinear;
    case 9987: return TextureFilter::LinearMipmapLinear;
    default: return TextureFilter::Default;
  }
}

/// TEXCOORD_n sets read per primitive. glTF sets no limit; a file's n (a
/// header-driven int, possibly negative) sizes vectors, so it is bounded.
constexpr int kMaxTexcoordSets = 32;

/// A texture coordinate source: TEXCOORD_n, optionally transformed.
struct UvSpec {
  int texcoord = 0;
  bool transformed = false;
  float offset[2] = {0, 0};
  float rotation = 0;
  float scale[2] = {1, 1};
  bool operator<(const UvSpec &o) const {
    return std::tie(texcoord, transformed, offset[0], offset[1], rotation, scale[0], scale[1]) <
           std::tie(o.texcoord, o.transformed, o.offset[0], o.offset[1], o.rotation, o.scale[0],
                    o.scale[1]);
  }
};

class Reader {
public:
  Reader(const cgltf_data *d, ImportScene &s, SpzMeshes spz, std::size_t budget)
      : d_(d), s_(s), left_(budget), spz_(std::move(spz)) {}

  void run(const std::string &path, const GltfReader *read) {
    for (cgltf_size i = 0; i < d_->extensions_required_count; ++i) {
      const std::string ext = str(d_->extensions_required[i]);
      if (!supportedRequired(ext) && !materialExtension(ext))
        throw std::runtime_error("glTF: required extension " + ext + " is not supported");
    }
    // Extensions used (not required) that this backend does not read: the
    // file still loads, without the data only they hold.
    std::set<std::string> used;
    for (cgltf_size i = 0; i < d_->extensions_used_count; ++i) {
      const std::string ext = str(d_->extensions_used[i]);
      if (!used.insert(ext).second) continue;
      if (ext == "KHR_materials_volume")
        approximated(Content::Material, "glTF extension KHR_materials_volume is read as a tint of transmissive materials only");
      else if (ext == "KHR_materials_variants")
        warnVariants();
      else if (!supportedRequired(ext))
        dropped(materialExtension(ext) ? Content::Material : Content::Extension, "glTF extension " + ext + " is not read; data that only it holds is lost");
    }
    if (d_->asset.copyright) {
      std::string text = d_->asset.copyright;
      text.resize(cgltf_decode_string(text.data()));
      charge(1, text.size());
      s_.copyright = std::move(text);
    }
    // An explicitly empty scene may consist solely of environment extras.
    // The emitter infers roots for backends that supply a node forest.
    readRoots();
    if (d_->scenes_count && s_.roots.empty()) return;
    for (cgltf_size m = 0; m < d_->meshes_count; ++m)
      for (cgltf_size p = 0; p < d_->meshes[m].primitives_count; ++p)
        for (cgltf_size a = 0; a < d_->meshes[m].primitives[p].attributes_count; ++a) {
          const auto &at = d_->meshes[m].primitives[p].attributes[a];
          if (at.type == cgltf_attribute_type_texcoord && at.index >= 0 && at.index < kMaxTexcoordSets)
            texcoordSets_ = std::max(texcoordSets_, static_cast<int>(at.index) + 1);
        }
    readMaterials();
    features_.readDeclarations(*d_, path, read);
    readMeshes();
    readCameras();
    readLights();
    readNodes();
    readSkins();
    readAnimations();
  }

private:
  const cgltf_data *d_;
  ImportScene &s_;
  FeatureMetadata features_;
  bool otherExtrasFormat_ = false; ///< x3dExtras() has warned
  int texcoordSets_ = 1;
  std::size_t left_; ///< bytes the scene may still grow by; see finish()
  std::unordered_map<const cgltf_image *, int> images_;
  /// Per material: the distinct uv specs its textures use, in set order.
  std::vector<std::vector<std::pair<UvSpec, int>>> materialUvs_;
  int defaultMaterial_ = -1; ///< for primitives that name no material
  std::unordered_map<const cgltf_mesh *, std::vector<int>> meshPrims_;
  SpzMeshes spz_;

  /// What one mesh placed by one node costs in the scene and the document.
  static constexpr std::size_t kPlacementBytes = 64;

  template <class T> int indexOf(const T *base, const T *p) const {
    return p ? static_cast<int>(p - base) : -1;
  }

  /// Accessors, images and names can be shared, so a small file can ask for
  /// any number of copies. Call this before making `n` copies of `bytes`.
  void charge(std::size_t n, std::size_t bytes) {
    if (bytes && n > left_ / bytes)
      throw std::runtime_error("glTF: the decoded model exceeds the import budget");
    left_ -= n * bytes;
  }
  void warn(Content content, Effect effect, std::string text) {
    charge(1, sizeof(ImportWarning) + text.size());
    s_.warnings.push_back({content, effect, std::move(text)});
  }
  void dropped(Content content, std::string w) { warn(content, Effect::Dropped, std::move(w)); }
  void approximated(Content content, std::string w) { warn(content, Effect::Approximated, std::move(w)); }

  /// The model imports with each primitive's default material. Name the
  /// variants and the materials that only they use.
  void warnVariants() {
    std::set<const cgltf_material *> used;
    std::set<const cgltf_material *> mapped;
    for (cgltf_size m = 0; m < d_->meshes_count; ++m)
      for (cgltf_size p = 0; p < d_->meshes[m].primitives_count; ++p) {
        const cgltf_primitive &prim = d_->meshes[m].primitives[p];
        used.insert(prim.material);
        for (cgltf_size k = 0; k < prim.mappings_count; ++k) mapped.insert(prim.mappings[k].material);
      }
    std::erase_if(mapped, [&](const cgltf_material *material) { return used.contains(material); });
    std::string text = "glTF material variants are not read; the default materials are used";
    const auto list = [&](const char *label, std::size_t total, auto &&name) {
      constexpr std::size_t kNamed = 8;
      if (!total) return;
      text += std::string("; ") + label + ": ";
      for (std::size_t i = 0; i < std::min(total, kNamed); ++i) text += (i ? ", " : "") + name(i);
      if (total > kNamed) text += " and " + std::to_string(total - kNamed) + " more";
    };
    list("variants", d_->variants_count, [&](std::size_t i) { return str(d_->variants[i].name); });
    std::vector<std::string> names;
    for (cgltf_size i = 0; i < d_->materials_count; ++i)
      if (mapped.contains(&d_->materials[i]))
        names.push_back(d_->materials[i].name ? d_->materials[i].name : "material" + std::to_string(i));
    list("materials left out", names.size(), [&](std::size_t i) { return names[i]; });
    dropped(Content::Material, std::move(text));
  }

  std::vector<float> floats(const cgltf_accessor *a) {
    if (!a) return {};
    const cgltf_size n = cgltf_accessor_unpack_floats(a, nullptr, 0);
    charge(n, sizeof(float));
    std::vector<float> out(n);
    if (n) cgltf_accessor_unpack_floats(a, out.data(), n);
    return out;
  }

  std::optional<int> embedImage(const cgltf_image *img) {
    if (auto it = images_.find(img); it != images_.end()) return it->second;
    std::vector<std::uint8_t> bytes;
    std::string ext;
    const std::string mime = str(img->mime_type);
    if (img->uri && std::strncmp(img->uri, "data:", 5) == 0) {
      const std::string_view uri = img->uri;
      if (const auto comma = uri.find(','); comma != std::string::npos) {
        if (uri.find(";base64") < comma) {
          auto limit = std::numeric_limits<std::size_t>::max();
#ifdef X3D_CPP_BUILD_KTX2
          if (uri.starts_with("data:image/ktx2;")) limit = io::ktx2::maxInputBytes;
#endif
          charge(uri.size() - comma, 1);
          bytes = b64decode(uri.data() + comma + 1, limit);
          if (bytes.empty())
            dropped(Content::Texture, "glTF image " + std::to_string(indexOf(d_->images, img)) +
                                  ": data URI is not valid base64; image dropped");
        }
        const auto head = uri.substr(5, comma - 5);
        ext = head.find("jpeg") != std::string::npos ? "jpg"
              : head.find("png") != std::string::npos ? "png"
              : head.find("webp") != std::string::npos ? "webp"
              : head.find("ktx2") != std::string::npos ? "ktx2" : "";
      }
    } else if (img->buffer_view && img->buffer_view->buffer && img->buffer_view->buffer->data) {
      const cgltf_buffer_view *bv = img->buffer_view;
#ifdef X3D_CPP_BUILD_KTX2
      if (mime == "image/ktx2" && bv->size > io::ktx2::maxInputBytes)
        throw std::runtime_error("glTF KTX2 buffer view exceeds the input limit");
#endif
      const auto *base = static_cast<const std::uint8_t *>(bv->buffer->data) + bv->offset;
      charge(bv->size, 1);
      bytes.assign(base, base + bv->size);
      ext = mime.find("jpeg") != std::string::npos ? "jpg"
            : mime.find("png") != std::string::npos ? "png"
            : mime.find("webp") != std::string::npos ? "webp"
            : mime.find("ktx2") != std::string::npos ? "ktx2" : "";
    } else {
      return std::nullopt;
    }
    if (bytes.empty()) return std::nullopt;
    const int idx = static_cast<int>(s_.embedded.size());
    EmbeddedTexture e;
    e.key = img->name ? img->name : "image" + std::to_string(indexOf(d_->images, img));
    e.hintExt = ext;
    e.bytes = std::move(bytes);
    s_.embedded.push_back(std::move(e));
    images_[img] = idx;
    return idx;
  }

  /// The image of EXT_texture_webp, which cgltf leaves as JSON.
  const cgltf_image *webpImage(const cgltf_texture &texture) const {
    for (cgltf_size e = 0; e < texture.extensions_count; ++e) {
      if (str(texture.extensions[e].name) != "EXT_texture_webp") continue;
      cgltf_extras json{};
      json.data = texture.extensions[e].data;
      const auto source = parseExtras(json);
      const auto index = source ? numberOf((*source)->member("source")) : std::nullopt;
      if (index && *index >= 0 && *index < static_cast<double>(d_->images_count))
        return &d_->images[static_cast<std::size_t>(*index)];
    }
    return nullptr;
  }

  /// The image to read: KTX2 where this build decodes it, then the PNG or JPEG
  /// that every X3D browser reads (§18.4.2), then WebP.
  const cgltf_image *imageOf(const cgltf_texture &texture) const {
#ifdef X3D_CPP_BUILD_KTX2
    if (texture.has_basisu) return texture.basisu_image;
#endif
    return texture.image ? texture.image : webpImage(texture);
  }

  std::optional<TextureRef> textureRef(const cgltf_texture_view &view, std::size_t materialIndex) {
    const cgltf_texture *t = view.texture;
    if (!t) return std::nullopt;
    const cgltf_image *img = imageOf(*t);
    if (!img) {
      dropped(Content::Texture, "glTF texture " + std::to_string(indexOf(d_->textures, t)) +
                            " has no image this backend reads");
      return std::nullopt;
    }
    auto ref = imageRef(*img);
    if (!ref) return std::nullopt;
    TextureRef &r = *ref;
    if (t->sampler) {
      r.wrapS = wrapOf(t->sampler->wrap_s);
      r.wrapT = wrapOf(t->sampler->wrap_t);
      r.minFilter = filterOf(t->sampler->min_filter);
      r.magFilter = filterOf(t->sampler->mag_filter);
    }
    UvSpec spec;
    spec.texcoord = view.texcoord;
    if (view.has_transform) {
      const auto &tt = view.transform;
      if (tt.has_texcoord) spec.texcoord = tt.texcoord;
      spec.transformed = true;
      spec.offset[0] = tt.offset[0];
      spec.offset[1] = tt.offset[1];
      spec.rotation = tt.rotation;
      spec.scale[0] = tt.scale[0];
      spec.scale[1] = tt.scale[1];
    }
    if (spec.texcoord < 0 || spec.texcoord >= kMaxTexcoordSets) {
      approximated(Content::Texture, "glTF material " + std::to_string(materialIndex) + ": texCoord " +
                            std::to_string(spec.texcoord) + " is out of range; TEXCOORD_0 is used");
      spec.texcoord = 0;
    }
    auto &list = materialUvs_[materialIndex];
    int set = -1;
    for (const auto &[sp, idx] : list)
      if (!(sp < spec) && !(spec < sp)) set = idx;
    if (set < 0) {
      if (!spec.transformed) {
        set = spec.texcoord;
      } else {
        // Transformed coordinates get a set of their own past the file's sets.
        int extra = 0;
        for (const auto &[sp, idx] : list)
          if (sp.transformed) ++extra;
        set = texcoordSets_ + extra;
      }
      list.emplace_back(spec, set);
    }
    r.uvSet = set;
    return ref;
  }

  /// The names of the images of a part that emitDocument() drops.
  std::vector<std::string> imageNames(std::initializer_list<const cgltf_texture_view *> views) {
    std::vector<std::string> names;
    for (const auto *view : views) {
      const cgltf_texture *t = view->texture;
      if (!t) continue;
      const cgltf_image *image = imageOf(*t);
      if (!image) image = t->basisu_image;
      std::string name = "of texture " + std::to_string(indexOf(d_->textures, t));
      if (image && image->uri && *image->uri && std::strncmp(image->uri, "data:", 5) != 0)
        name = "'" + std::string(image->uri) + "'";
      else if (image && image->name && *image->name)
        name = "'" + std::string(image->name) + "'";
      if (std::find(names.begin(), names.end(), name) == names.end()) names.push_back(std::move(name));
    }
    return names;
  }

  std::optional<TextureRef> imageRef(const cgltf_image &image) {
    TextureRef ref;
    if (image.uri ? !*image.uri : !image.buffer_view) {
      dropped(Content::Texture, "glTF image " + std::to_string(indexOf(d_->images, &image)) + " names no file");
      return std::nullopt;
    }
    if (image.uri && std::strncmp(image.uri, "data:", 5) != 0)
      ref.externalPath = image.uri;
    else if (auto index = embedImage(&image))
      ref.embeddedIndex = *index;
    else
      return std::nullopt;
    return ref;
  }

  /// The extras.x3d object of a scene or node. One in a format that this reader
  /// does not know counts as absent; the first is named in a warning. An object
  /// without `format` is from a writer older than the number: format 1.
  const json::Value *x3dExtras(const json::Value &extras) {
    const auto *x3d = extras.member("x3d");
    if (!x3d || !x3d->isObject()) return nullptr;
    const auto *format = x3d->member("format");
    if (!format || (format->isNumber() && format->number == extract::kGltfExtrasFormat)) return x3d;
    if (!std::exchange(otherExtrasFormat_, true))
      dropped(Content::Extension,
              "glTF extras.x3d declare a format other than " + std::to_string(extract::kGltfExtrasFormat) +
                  ", which this importer reads; the background, fog and humanoid names in them are dropped");
    return nullptr;
  }

  void readEnvironment(const cgltf_scene &scene) {
    const auto extras = parseExtras(scene.extras);
    const auto *x3d = extras ? x3dExtras(**extras) : nullptr;
    if (!x3d) return;
    if (const auto *fog = x3d->member("fog"); fog && fog->isObject())
      s_.fog = readFog(*fog);
    readLocalFogs(*x3d, s_.localFogs);

    const auto *background = x3d->member("background");
    if (!background || !background->isObject()) return;
    auto &bg = s_.background.emplace();
    if (const auto *type = background->member("type"); type && type->isString())
      bg.textureBackground = type->str() == "TextureBackground";
    auto gradient = [&](const char *colorKey, const char *angleKey,
                        std::vector<Vec3> &colors, std::vector<float> &angles) {
      auto stops = colors;
      std::vector<float> radians;
      if (readArray(background->member(colorKey), stops, colorOf) &&
          readArray(background->member(angleKey), radians, numberOf)) {
        colors = std::move(stops);
        angles = std::move(radians);
      } else {
        approximated(Content::Environment, std::string("invalid background gradient: ") + colorKey + "/" + angleKey);
      }
    };
    gradient("skyColor", "skyAngle", bg.skyColor, bg.skyAngle);
    gradient("groundColor", "groundAngle", bg.groundColor, bg.groundAngle);
    if (const auto *r = background->member("rotation"); r && r->array().size() == 4) {
      const auto x = numberOf(&r->array()[0]), y = numberOf(&r->array()[1]);
      const auto z = numberOf(&r->array()[2]), w = numberOf(&r->array()[3]);
      if (x && y && z && w &&
          std::abs(std::hypot(std::hypot(double(*x), *y), std::hypot(double(*z), *w)) - 1) < 1e-5)
        bg.rotation = {*x, *y, *z, *w};
    }
    bg.transparency = numberOf(background->member("transparency")).value_or(0);
    const auto *faces = background->member("faces");
    if (!faces) return;
    const char *names[] = {"front", "back", "left", "right", "top", "bottom"};
    for (std::size_t i = 0; i < bg.faces.size(); ++i) {
      const auto *face = faces->member(names[i]);
      if (!face || !face->isNumber()) continue;
      const double index = face->number;
      if (index >= 0 && index < static_cast<double>(d_->images_count) &&
          std::floor(index) == index)
        bg.faces[i] = imageRef(d_->images[static_cast<std::size_t>(index)]);
    }
  }

  /// The scale that takes a material's thickness (mesh units) to world metres,
  /// from the first node that shows the material.
  float placedScale(const cgltf_material &material) const {
    for (cgltf_size n = 0; n < d_->nodes_count; ++n) {
      const cgltf_mesh *mesh = d_->nodes[n].mesh;
      if (!mesh || std::none_of(mesh->primitives, mesh->primitives + mesh->primitives_count,
                                [&](const cgltf_primitive &p) { return p.material == &material; }))
        continue;
      float m[16];
      cgltf_node_transform_world(&d_->nodes[n], m);
      const float det = m[0] * (m[5] * m[10] - m[6] * m[9]) - m[4] * (m[1] * m[10] - m[2] * m[9]) +
                        m[8] * (m[1] * m[6] - m[2] * m[5]);
      const float scale = std::cbrt(std::abs(det));
      return std::isfinite(scale) ? scale : 1.0f;
    }
    return 1.0f;
  }

  void readMaterials() {
    materialUvs_.resize(d_->materials_count);
    for (cgltf_size i = 0; i < d_->materials_count; ++i) {
      const cgltf_material &gm = d_->materials[i];
      ImportMaterial m;
      m.name = gm.name ? gm.name : "material" + std::to_string(i);
      PbrParams p; // glTF defaults when pbrMetallicRoughness is absent
      if (gm.has_pbr_metallic_roughness) {
        const auto &pm = gm.pbr_metallic_roughness;
        p.baseColor = {pm.base_color_factor[0], pm.base_color_factor[1], pm.base_color_factor[2],
                       pm.base_color_factor[3]};
        p.metallic = pm.metallic_factor;
        p.roughness = pm.roughness_factor;
        m.textures.baseColor = textureRef(pm.base_color_texture, i);
        m.textures.metallicRoughness = textureRef(pm.metallic_roughness_texture, i);
      } else if (gm.has_pbr_specular_glossiness) {
        const auto &sg = gm.pbr_specular_glossiness;
        p.baseColor = {sg.diffuse_factor[0], sg.diffuse_factor[1], sg.diffuse_factor[2],
                       sg.diffuse_factor[3]};
        p.metallic = 0;
        p.roughness = 1.0f - sg.glossiness_factor;
        m.textures.baseColor = textureRef(sg.diffuse_texture, i);
        approximated(Content::Material, "material " + m.name +
                              ": specular-glossiness approximated as metallic-roughness");
      }
      m.pbr = p;
      m.diffuse = {p.baseColor.x, p.baseColor.y, p.baseColor.z};
      m.opacity = p.baseColor.w;
      m.unlit = gm.unlit != 0;
      float strength = gm.has_emissive_strength ? gm.emissive_strength.emissive_strength : 1.0f;
      m.emissive = {gm.emissive_factor[0] * strength, gm.emissive_factor[1] * strength,
                    gm.emissive_factor[2] * strength};
      m.textures.normal = textureRef(gm.normal_texture, i);
      if (gm.normal_texture.texture) m.normalScale = gm.normal_texture.scale;
      m.textures.emissive = textureRef(gm.emissive_texture, i);
      m.textures.occlusion = textureRef(gm.occlusion_texture, i);
      if (gm.occlusion_texture.texture) m.occlusionStrength = gm.occlusion_texture.scale;
      m.alphaCutoff = gm.alpha_cutoff;
      if (gm.alpha_mode == cgltf_alpha_mode_mask) {
        m.alpha = AlphaMode::Mask;
        m.opacityThreshold = gm.alpha_cutoff;
      } else if (gm.alpha_mode == cgltf_alpha_mode_blend) {
        m.alpha = AlphaMode::Blend;
        m.opacityMode = OpacityMode::Presence;
      }
      m.doubleSided = gm.double_sided != 0;
      if (gm.has_ior) m.ior = gm.ior.ior;
      if (gm.has_clearcoat) {
        m.clearcoat = gm.clearcoat.clearcoat_factor;
        m.clearcoatRoughness = gm.clearcoat.clearcoat_roughness_factor;
        m.clearcoatImages = imageNames({&gm.clearcoat.clearcoat_texture, &gm.clearcoat.clearcoat_roughness_texture,
                                         &gm.clearcoat.clearcoat_normal_texture});
      }
      if (gm.has_specular) {
        const auto &specular = gm.specular;
        m.specularWeight = specular.specular_factor;
        m.specularTint = {specular.specular_color_factor[0], specular.specular_color_factor[1],
                          specular.specular_color_factor[2]};
        m.specularImages = imageNames({&specular.specular_texture, &specular.specular_color_texture});
      }
      if (gm.has_transmission) {
        // The texture says where the surface transmits. Without it the factor
        // would make all of it glass, so the material stays opaque instead.
        if (gm.transmission.transmission_texture.texture)
          dropped(Content::Material, "glTF material " + std::to_string(i) +
               ": transmission texture not read; the material is imported as opaque");
        else
          m.transmission = gm.transmission.transmission_factor;
      }
      if (gm.has_volume) {
        const auto &v = gm.volume;
        m.attenuationColor = {v.attenuation_color[0], v.attenuation_color[1], v.attenuation_color[2]};
        if (v.attenuation_distance < std::numeric_limits<float>::max())
          m.attenuationDistance = v.attenuation_distance;
        // The factor is the largest value of a thickness texture, which is not
        // read; half of it stands for the average.
        m.thickness = v.thickness_factor * placedScale(gm) * (v.thickness_texture.texture ? 0.5f : 1.0f);
      }
      s_.materials.push_back(std::move(m));
    }
    // glTF §3.7.2.1: a primitive without a material uses the default one, a
    // white metallic-roughness material with every property at its default.
    for (cgltf_size m = 0; m < d_->meshes_count && defaultMaterial_ < 0; ++m)
      for (cgltf_size p = 0; p < d_->meshes[m].primitives_count; ++p)
        if (!d_->meshes[m].primitives[p].material && !splatExtension(d_->meshes[m].primitives[p])) {
          defaultMaterial_ = static_cast<int>(s_.materials.size());
          ImportMaterial def;
          def.name = "DefaultMaterial";
          def.pbr = PbrParams{};
          def.diffuse = {1, 1, 1};
          s_.materials.push_back(std::move(def));
          materialUvs_.emplace_back();
          break;
        }
  }

  /// Derived uv set for one spec from the raw TEXCOORD_n sets (X3D origin).
  std::vector<Vec2> deriveUv(const UvSpec &spec, const std::vector<std::vector<Vec2>> &raw) {
    if (spec.texcoord < 0 || static_cast<std::size_t>(spec.texcoord) >= raw.size()) return {};
    charge(raw[static_cast<std::size_t>(spec.texcoord)].size(), sizeof(Vec2));
    std::vector<Vec2> out = raw[static_cast<std::size_t>(spec.texcoord)];
    if (!spec.transformed) return out;
    const float c = std::cos(spec.rotation), s = std::sin(spec.rotation);
    for (auto &uv : out) {
      // Back to glTF's top-left space, apply T * R * S, then flip again.
      const float u = uv.x, v = 1.0f - uv.y;
      const float su = u * spec.scale[0], sv = v * spec.scale[1];
      const float ru = c * su + s * sv, rv = -s * su + c * sv;
      uv = {ru + spec.offset[0], 1.0f - (rv + spec.offset[1])};
    }
    return out;
  }

  void readVec3(const cgltf_accessor *a, std::vector<Vec3> &out) {
    const auto f = floats(a);
    const cgltf_size comp = cgltf_num_components(a->type);
    if (comp < 3) return;
    out.resize(f.size() / comp);
    for (std::size_t k = 0; k < out.size(); ++k)
      out[k] = {f[k * comp], f[k * comp + 1], f[k * comp + 2]};
  }

  // Attribute order is arbitrary. Check the topology and the NORMAL
  // stream before decoding TANGENT (glTF §3.7.2.1).
  void readTangents(const cgltf_accessor &a, ImportMesh &mesh) {
    const auto skip = [&](const char *why) { dropped(Content::Geometry, "glTF mesh " + mesh.name + ": TANGENT " + why); };
    if (mesh.topology != ImportMesh::Topology::Triangles) return skip("on lines or points is not read");
    if (a.type != cgltf_type_vec4 || a.count != mesh.positions.size()) return skip("requires one VEC4 per position");
    if (mesh.flatNormals) return skip("without NORMAL is not read");
    const bool snorm = a.normalized && (a.component_type == cgltf_component_type_r_8 ||
                                        a.component_type == cgltf_component_type_r_16);
    if (!snorm && (a.component_type != cgltf_component_type_r_32f || a.normalized))
      return skip("requires floats or normalized signed bytes or shorts");
    auto f = floats(&a);
    // cgltf divides by 127 or 32767. The most negative signed value also
    // decodes to -1 in KHR_mesh_quantization.
    if (snorm)
      for (float &v : f) v = std::max(v, -1.0f);
    charge(a.count, sizeof(Vec4));
    mesh.tangents.reserve(a.count);
    for (std::size_t k = 0; k + 3 < f.size(); k += 4)
      mesh.tangents.push_back({f[k], f[k + 1], f[k + 2], f[k + 3]});
  }

  // KHR_gaussian_splatting on a point primitive: SCALE, ROTATION, OPACITY
  // and the spherical-harmonic coefficients of every complete degree. None
  // when the extension is absent or a required attribute is missing or short.
  std::optional<ImportSplats> readSplats(const cgltf_primitive &prim, std::size_t nv) {
    const cgltf_extension *ext = splatExtension(prim);
    if (!ext || nv == 0) return std::nullopt;
    const std::string prefix = "KHR_gaussian_splatting:";
    auto find = [&](const std::string &semantic) -> const cgltf_accessor * {
      for (cgltf_size a = 0; a < prim.attributes_count; ++a)
        if (prim.attributes[a].name && prefix + semantic == prim.attributes[a].name)
          return prim.attributes[a].data;
      return nullptr;
    };
    ImportSplats out;
    out.linearColor = linearSplats(*ext);
    const cgltf_accessor *scale = find("SCALE"), *rotation = find("ROTATION"),
                         *opacity = find("OPACITY");
    if (!scale || !rotation || !opacity) return std::nullopt;
    readVec3(scale, out.scales);
    const auto r = floats(rotation);
    if (cgltf_num_components(rotation->type) != 4) return std::nullopt;
    for (std::size_t k = 0; k + 3 < r.size(); k += 4)
      out.rotations.push_back({r[k], r[k + 1], r[k + 2], r[k + 3]});
    out.opacities = floats(opacity);
    if (out.scales.size() < nv || out.rotations.size() < nv || out.opacities.size() < nv)
      return std::nullopt;
    for (int l = 0; l <= 3; ++l) {
      std::vector<std::vector<Vec3>> degree;
      for (int n = 0; n <= 2 * l; ++n) {
        const cgltf_accessor *a =
            find("SH_DEGREE_" + std::to_string(l) + "_COEF_" + std::to_string(n));
        std::vector<Vec3> c;
        if (a) readVec3(a, c);
        if (c.size() < nv) break;
        degree.push_back(std::move(c));
      }
      if (degree.size() != static_cast<std::size_t>(2 * l + 1)) break;
      for (auto &c : degree) out.sh.push_back(std::move(c));
    }
    if (out.sh.empty()) return std::nullopt; // degree 0 is required
    return out;
  }

  void readMeshes() {
    for (cgltf_size i = 0; i < d_->meshes_count; ++i) {
      const cgltf_mesh &gmesh = d_->meshes[i];
      for (cgltf_size pi = 0; pi < gmesh.primitives_count; ++pi) {
        const cgltf_primitive &prim = gmesh.primitives[pi];
        charge(1, sizeof(ImportMesh) + (gmesh.name ? std::strlen(gmesh.name) : 0));
        const std::string meshName = (gmesh.name ? std::string(gmesh.name) : "mesh" + std::to_string(i)) +
                                     (gmesh.primitives_count > 1 ? "_" + std::to_string(pi) : "");
#ifndef X3D_HAVE_DRACO
        if (prim.has_draco_mesh_compression)
          throw std::runtime_error("glTF: mesh " + meshName +
                                   " is Draco-compressed (KHR_draco_mesh_compression), which is not supported");
#endif
        ImportMesh mesh;
        if (const auto spz = spz_.find(&prim); spz != spz_.end()) {
          mesh = std::move(spz->second);
          mesh.name = meshName;
          mesh.materialIndex = indexOf(d_->materials, prim.material);
          mesh.featureMetadata = features_.primitive(*d_, prim, mesh.positions.size());
          meshPrims_[&gmesh].push_back(static_cast<int>(s_.meshes.size()));
          s_.meshes.push_back(std::move(mesh));
          continue;
        }
        mesh.name = meshName;
        mesh.materialIndex = prim.material ? indexOf(d_->materials, prim.material)
                             : splatExtension(prim) ? -1 : defaultMaterial_;
        std::vector<std::vector<Vec2>> raw;
        const cgltf_accessor *tangent = nullptr;
        std::vector<std::pair<int, std::vector<cgltf_uint>>> joints; // by set
        std::vector<std::pair<int, std::vector<float>>> weights;
        for (cgltf_size a = 0; a < prim.attributes_count; ++a) {
          const cgltf_attribute &at = prim.attributes[a];
          if (!at.data) continue;
          const cgltf_size comp = cgltf_num_components(at.data->type);
          switch (at.type) {
            case cgltf_attribute_type_position: readVec3(at.data, mesh.positions); break;
            case cgltf_attribute_type_normal: readVec3(at.data, mesh.normals); break;
            case cgltf_attribute_type_tangent: tangent = at.data; break;
            case cgltf_attribute_type_texcoord: {
              if (at.index < 0 || at.index >= kMaxTexcoordSets) {
                dropped(Content::Texture, "glTF mesh " + meshName + ": " + (at.name ? at.name : "TEXCOORD") +
                                      " is past TEXCOORD_" + std::to_string(kMaxTexcoordSets - 1) +
                                      " and is not read");
                break;
              }
              if (comp != 2) {
                dropped(Content::Texture, "glTF mesh " + meshName + ": " + (at.name ? at.name : "TEXCOORD") +
                                      " is not VEC2 and is not read");
                break;
              }
              const auto f = floats(at.data);
              if (static_cast<int>(raw.size()) <= at.index) raw.resize(static_cast<std::size_t>(at.index) + 1);
              auto &uv = raw[static_cast<std::size_t>(at.index)];
              for (std::size_t k = 0; k + 1 < f.size(); k += comp) uv.push_back({f[k], 1.0f - f[k + 1]});
              break;
            }
            case cgltf_attribute_type_color:
              if (at.index == 0 && comp != 3 && comp != 4) {
                // §3.7.2.1: COLOR_0 is VEC3 or VEC4.
                dropped(Content::Geometry, "glTF mesh " + meshName + ": COLOR_0 has " + std::to_string(comp) +
                                      " components (VEC3 or VEC4 expected) and is not read");
              } else if (at.index == 0) {
                const auto f = floats(at.data);
                mesh.colorsHaveAlpha = comp == 4;
                for (std::size_t k = 0; k + comp - 1 < f.size(); k += comp)
                  mesh.colors.push_back({f[k], f[k + 1], f[k + 2], comp == 4 ? f[k + 3] : 1.0f});
              }
              break;
            case cgltf_attribute_type_joints: {
              // Joint indices are integers; read_uint keeps them exact.
              const cgltf_size n = at.data->count;
              charge(n, 4 * sizeof(cgltf_uint));
              std::vector<cgltf_uint> j(n * 4, 0);
              for (cgltf_size k = 0; k < n; ++k) cgltf_accessor_read_uint(at.data, k, &j[k * 4], 4);
              joints.emplace_back(at.index, std::move(j));
              break;
            }
            case cgltf_attribute_type_weights: weights.emplace_back(at.index, floats(at.data)); break;
            default: break;
          }
        }
        const std::size_t nv = mesh.positions.size();
        mesh.featureMetadata=features_.primitive(*d_,prim,nv);
        // Derived texture coordinate sets (identity sets keep their index).
        std::size_t maxSet = raw.size();
        if (mesh.materialIndex >= 0)
          for (const auto &[spec, set] : materialUvs_[static_cast<std::size_t>(mesh.materialIndex)])
            maxSet = std::max(maxSet, static_cast<std::size_t>(set) + 1);
        mesh.uvSets.resize(maxSet);
        for (std::size_t k = 0; k < raw.size(); ++k)
          if (raw[k].size() == nv) mesh.uvSets[k] = raw[k];
        if (mesh.materialIndex >= 0)
          for (const auto &[spec, set] : materialUvs_[static_cast<std::size_t>(mesh.materialIndex)])
            if (spec.transformed) mesh.uvSets[static_cast<std::size_t>(set)] = deriveUv(spec, raw);
        if (!mesh.normals.empty() && mesh.normals.size() != nv) mesh.normals.clear();
        mesh.flatNormals = mesh.normals.empty(); // §3.7.2.1
        if (!mesh.colors.empty() && mesh.colors.size() != nv) mesh.colors.clear();
        // Skin influences.
        if (!joints.empty()) {
          charge(nv, sizeof(mesh.influences[0]) + 4 * joints.size() * sizeof(mesh.influences[0][0]));
          mesh.influences.assign(nv, {});
          for (const auto &[set, j] : joints) {
            const std::vector<float> *w = nullptr;
            for (const auto &[ws, wv] : weights)
              if (ws == set) w = &wv;
            if (!w) continue;
            for (std::size_t v = 0; v < nv; ++v)
              for (int c = 0; c < 4; ++c) {
                const std::size_t k = v * 4 + static_cast<std::size_t>(c);
                if (k >= j.size() || k >= w->size()) continue;
                // An index past int's range names no joint; the emitter skips
                // any index outside the skin as well.
                if ((*w)[k] > 0 && j[k] <= static_cast<cgltf_uint>(std::numeric_limits<int>::max()))
                  mesh.influences[v].push_back({static_cast<int>(j[k]), (*w)[k]});
              }
          }
        }
        // Morph targets.
        for (cgltf_size t = 0; t < prim.targets_count; ++t) {
          charge(1, sizeof(MorphTarget));
          MorphTarget mt;
          if (t < gmesh.target_names_count) {
            mt.name = str(gmesh.target_names[t]);
            charge(mt.name.size(), 1);
          }
          for (cgltf_size a = 0; a < prim.targets[t].attributes_count; ++a) {
            const cgltf_attribute &at = prim.targets[t].attributes[a];
            if (at.type == cgltf_attribute_type_position) readVec3(at.data, mt.positions);
            else if (at.type == cgltf_attribute_type_normal) readVec3(at.data, mt.normals);
          }
          if (mt.positions.size() != nv) {
            charge(nv, sizeof(Vec3));
            mt.positions.assign(nv, Vec3{});
          }
          if (!mt.normals.empty() && mt.normals.size() != mesh.normals.size()) mt.normals.clear();
          mesh.morphTargets.push_back(std::move(mt));
        }
        mesh.morphWeights.assign(prim.targets_count, 0.0f);
        for (cgltf_size t = 0; t < prim.targets_count && t < gmesh.weights_count; ++t)
          mesh.morphWeights[t] = gmesh.weights[t];
        // Topology.
        std::vector<std::uint32_t> idx;
        // Strips and fans expand to three indices each, lines to two.
        charge(prim.indices ? prim.indices->count : nv, 4 * sizeof(std::uint32_t));
        if (prim.indices) {
          idx.resize(prim.indices->count);
          for (cgltf_size k = 0; k < prim.indices->count; ++k)
            idx[k] = static_cast<std::uint32_t>(cgltf_accessor_read_index(prim.indices, k));
        } else {
          idx.resize(nv);
          for (std::size_t k = 0; k < nv; ++k) idx[k] = static_cast<std::uint32_t>(k);
        }
        switch (prim.type) {
          case cgltf_primitive_type_triangles:
            mesh.indices = idx;
            mesh.indices.resize(idx.size() - idx.size() % 3);
            break;
          case cgltf_primitive_type_triangle_strip:
            for (std::size_t k = 2; k < idx.size(); ++k) {
              if (k % 2 == 0) mesh.indices.insert(mesh.indices.end(), {idx[k - 2], idx[k - 1], idx[k]});
              else mesh.indices.insert(mesh.indices.end(), {idx[k - 1], idx[k - 2], idx[k]});
            }
            break;
          case cgltf_primitive_type_triangle_fan:
            for (std::size_t k = 2; k < idx.size(); ++k)
              mesh.indices.insert(mesh.indices.end(), {idx[0], idx[k - 1], idx[k]});
            break;
          case cgltf_primitive_type_lines:
            mesh.topology = ImportMesh::Topology::Lines;
            mesh.indices = idx;
            mesh.indices.resize(idx.size() - idx.size() % 2);
            break;
          case cgltf_primitive_type_line_strip:
          case cgltf_primitive_type_line_loop:
            mesh.topology = ImportMesh::Topology::Lines;
            for (std::size_t k = 1; k < idx.size(); ++k) mesh.indices.insert(mesh.indices.end(), {idx[k - 1], idx[k]});
            if (prim.type == cgltf_primitive_type_line_loop && idx.size() > 2)
              mesh.indices.insert(mesh.indices.end(), {idx.back(), idx.front()});
            break;
          case cgltf_primitive_type_points:
            mesh.topology = ImportMesh::Topology::Points;
            mesh.splats = readSplats(prim, nv);
            break;
          default: break;
        }
        if (tangent) readTangents(*tangent, mesh);
        meshPrims_[&gmesh].push_back(static_cast<int>(s_.meshes.size()));
        s_.meshes.push_back(std::move(mesh));
      }
    }
  }

  void readCameras() {
    for (cgltf_size i = 0; i < d_->cameras_count; ++i) {
      const cgltf_camera &gc = d_->cameras[i];
      ImportCamera c;
      c.name = str(gc.name);
      if (gc.type == cgltf_camera_type_orthographic) {
        c.kind = ImportCamera::Kind::Orthographic;
        c.xmag = gc.data.orthographic.xmag;
        c.ymag = gc.data.orthographic.ymag;
        c.znear = gc.data.orthographic.znear;
        c.zfar = gc.data.orthographic.zfar;
      } else {
        const auto &p = gc.data.perspective;
        c.yfov = p.yfov;
        c.aspectRatio = p.has_aspect_ratio ? p.aspect_ratio : 0;
        c.znear = p.znear;
        c.zfar = p.has_zfar ? p.zfar : 0;
      }
      s_.cameras.push_back(c);
    }
  }

  void readLights() {
    std::size_t softSpots = 0;
    for (cgltf_size i = 0; i < d_->lights_count; ++i) {
      const cgltf_light &gl = d_->lights[i];
      ImportLight l;
      l.name = str(gl.name);
      l.color = {gl.color[0], gl.color[1], gl.color[2]};
      l.intensity = gl.intensity;
      l.range = gl.range;
      if (gl.type == cgltf_light_type_directional) {
        l.kind = ImportLight::Kind::Directional;
      } else if (gl.type == cgltf_light_type_spot) {
        l.kind = ImportLight::Kind::Spot;
        l.innerConeAngle = gl.spot_inner_cone_angle;
        l.outerConeAngle = gl.spot_outer_cone_angle;
        // The exporter writes a hard edge as a cone 1e-5 wide.
        if (l.outerConeAngle - l.innerConeAngle > 1e-4f) ++softSpots;
      } else {
        l.kind = ImportLight::Kind::Point;
      }
      s_.lights.push_back(l);
    }
    if (softSpots) {
      approximated(Content::Light, std::to_string(softSpots) +
                                       " spot light(s) fade linearly with the angle between the inner and outer cone, "
                                       "not on glTF's curve");
      s_.warnings.back().count = softSpots;
    }
  }

  void readNodes() {
    s_.nodes.resize(d_->nodes_count);
    for (cgltf_size i = 0; i < d_->nodes_count; ++i) {
      const cgltf_node &gn = d_->nodes[i];
      ImportNode &n = s_.nodes[i];
      n.name = gn.name ? gn.name : "";
      cgltf_node_transform_local(&gn, n.localTransform.m.data());
      if (!gn.has_matrix) {
        Trs t;
        if (gn.has_translation) t.translation = {gn.translation[0], gn.translation[1], gn.translation[2]};
        if (gn.has_rotation) t.rotation = {gn.rotation[0], gn.rotation[1], gn.rotation[2], gn.rotation[3]};
        if (gn.has_scale) t.scale = {gn.scale[0], gn.scale[1], gn.scale[2]};
        n.trs = t;
      }
      n.visible = nodeVisible(gn);
      n.camera = indexOf(d_->cameras, gn.camera);
      if (const auto extras = parseExtras(gn.extras))
        if (const auto *x3d = x3dExtras(**extras))
          readLocalFogs(*x3d, n.localFogs);
      n.light = indexOf(d_->lights, gn.light);
      n.skin = indexOf(d_->skins, gn.skin);
      n.morphWeights.assign(gn.weights, gn.weights + gn.weights_count);
      for (cgltf_size c = 0; c < gn.children_count; ++c)
        n.childIndices.push_back(indexOf(d_->nodes, gn.children[c]));
      if (!gn.mesh) continue;
      const auto &prims = meshPrims_[gn.mesh];
      charge(prims.size(), kPlacementBytes);
      if (!gn.has_mesh_gpu_instancing) {
        n.meshIndices = prims;
        continue;
      }
      // EXT_mesh_gpu_instancing: one child node per instance. The instances
      // are appended to s_.nodes, which may reallocate: copy what they share
      // from node i first and never touch `n` after the first push_back.
      const std::string baseName = n.name;
      const int skin = n.skin;
      const std::vector<float> weights = n.morphWeights;
      std::vector<float> tr, rot, sc;
      for (cgltf_size a = 0; a < gn.mesh_gpu_instancing.attributes_count; ++a) {
        const auto &at = gn.mesh_gpu_instancing.attributes[a];
        const std::string name = str(at.name);
        if (name == "TRANSLATION") tr = floats(at.data);
        else if (name == "ROTATION") rot = floats(at.data);
        else if (name == "SCALE") sc = floats(at.data);
      }
      const std::size_t count = std::max({tr.size() / 3, rot.size() / 4, sc.size() / 3});
      charge(count, sizeof(ImportNode) + baseName.size() + weights.size() * sizeof(float) +
                        prims.size() * kPlacementBytes);
      for (std::size_t k = 0; k < count; ++k) {
        ImportNode inst;
        inst.name = baseName.empty() ? "" : baseName + "_instance" + std::to_string(k);
        Trs t;
        if (tr.size() >= 3 * (k + 1)) t.translation = {tr[3 * k], tr[3 * k + 1], tr[3 * k + 2]};
        if (rot.size() >= 4 * (k + 1)) t.rotation = {rot[4 * k], rot[4 * k + 1], rot[4 * k + 2], rot[4 * k + 3]};
        if (sc.size() >= 3 * (k + 1)) t.scale = {sc[3 * k], sc[3 * k + 1], sc[3 * k + 2]};
        inst.trs = t;
        inst.meshIndices = prims;
        inst.skin = skin;
        inst.morphWeights = weights;
        s_.nodes[i].childIndices.push_back(static_cast<int>(s_.nodes.size()));
        s_.nodes.push_back(std::move(inst));
      }
    }
  }

  void readHAnimIdentity(const cgltf_skin &gs, ImportSkin &skin) {
    if (!gs.skeleton || !gs.skeleton->extras.data || gs.joints_count == 0 ||
        gs.joints[0] != gs.skeleton)
      return;

    json::Document extras;
    charge(std::strlen(gs.skeleton->extras.data), 8); // skins can share a skeleton
    try {
      extras = json::parseComplete(gs.skeleton->extras.data);
    } catch (const std::runtime_error &) {
      return; // Optional extras do not affect ordinary glTF skins.
    }
    const auto *x3d = x3dExtras(*extras);
    const auto *hanim = x3d ? x3d->member("hanim") : nullptr;
    if (!hanim || !hanim->isObject()) return;
    const auto *name = hanim->member("name");
    const auto *version = hanim->member("version");
    const auto *loa = hanim->member("loa");
    const auto *jointNames = hanim->member("jointNames");
    core::HanimVersionChoices parsedVersion;
    if (!name || !name->isString() || !version || !version->isString() ||
        !from_string(std::string(version->str()), parsedVersion) ||
        !loa || !loa->isNumber() || std::floor(loa->number) != loa->number ||
        loa->number < -1 || loa->number > 5 ||
        !jointNames || !jointNames->isObject())
      return;

    HAnimIdentity identity;
    identity.name = name->str();
    identity.version = version->str();
    identity.loa = static_cast<std::int32_t>(loa->number);
    if (const auto *info = hanim->member("info")) {
      if (!info->isArray()) return;
      for (const auto &entry : info->array()) {
        if (!entry.isString()) return;
        identity.info.push_back(std::string(entry.str()));
      }
    }
    if (const auto *configuration = hanim->member("skeletalConfiguration")) {
      if (!configuration->isString()) return;
      identity.skeletalConfiguration = configuration->str();
    }
    for (const auto &[key, value] : jointNames->object()) {
      int node = -1;
      const char *end = key.data() + key.size();
      const auto [at, error] = std::from_chars(key.data(), end, node);
      if (error != std::errc{} || at != end || std::to_string(node) != key ||
          node < 0 || static_cast<cgltf_size>(node) >= d_->nodes_count ||
          node == skin.skeleton || !value.isString() ||
          !identity.jointNames.emplace(node, value.str()).second)
        return;
    }
    for (cgltf_size j = 1; j < gs.joints_count; ++j) {
      const auto *ancestor = gs.joints[j];
      while (ancestor && ancestor != gs.skeleton) ancestor = ancestor->parent;
      if (!ancestor || !identity.jointNames.count(skin.joints[j])) return;
    }
    skin.hanim = std::move(identity);
  }

  void readSkins() {
    for (cgltf_size i = 0; i < d_->skins_count; ++i) {
      const cgltf_skin &gs = d_->skins[i];
      ImportSkin sk;
      charge(gs.joints_count, sizeof(Mat4) + sizeof(int));
      sk.name = str(gs.name);
      for (cgltf_size j = 0; j < gs.joints_count; ++j) sk.joints.push_back(indexOf(d_->nodes, gs.joints[j]));
      sk.inverseBind.assign(gs.joints_count, Mat4{});
      if (gs.inverse_bind_matrices) {
        const auto f = floats(gs.inverse_bind_matrices);
        for (cgltf_size j = 0; j < gs.joints_count && 16 * (j + 1) <= f.size(); ++j)
          std::copy(f.begin() + static_cast<std::ptrdiff_t>(16 * j),
                    f.begin() + static_cast<std::ptrdiff_t>(16 * (j + 1)), sk.inverseBind[j].m.begin());
      }
      sk.skeleton = indexOf(d_->nodes, gs.skeleton);
      readHAnimIdentity(gs, sk);
      s_.skins.push_back(std::move(sk));
    }
  }

  /// "/materials/3/pbrMetallicRoughness/baseColorFactor" -> path + index.
  bool pointerTarget(const std::string &ptr, AnimationChannel &ch) {
    using P = AnimationChannel::Path;
    auto parse = [&](const char *prefix, int &idx, std::string &rest) {
      const std::string p = prefix;
      if (ptr.compare(0, p.size(), p) != 0) return false;
      std::size_t end = 0;
      try {
        idx = std::stoi(ptr.substr(p.size()), &end);
      } catch (...) {
        return false;
      }
      rest = ptr.substr(p.size() + end);
      return true;
    };
    int idx = -1;
    std::string rest;
    if (parse("/nodes/", idx, rest)) {
      ch.target = idx;
      if (rest == "/translation") ch.path = P::Translation;
      else if (rest == "/rotation") ch.path = P::Rotation;
      else if (rest == "/scale") ch.path = P::Scale;
      else if (rest == "/weights") ch.path = P::Weights;
      else if (rest == "/extensions/KHR_node_visibility/visible") ch.path = P::Visibility;
      else return false;
      return true;
    }
    if (parse("/materials/", idx, rest)) {
      ch.target = idx;
      if (rest == "/pbrMetallicRoughness/baseColorFactor") ch.path = P::MaterialBaseColor;
      else if (rest == "/emissiveFactor") ch.path = P::MaterialEmissive;
      else if (rest == "/pbrMetallicRoughness/metallicFactor") ch.path = P::MaterialMetallic;
      else if (rest == "/pbrMetallicRoughness/roughnessFactor") ch.path = P::MaterialRoughness;
      else if (rest == "/alphaCutoff") ch.path = P::MaterialAlphaCutoff;
      else return false;
      return true;
    }
    if (parse("/extensions/KHR_lights_punctual/lights/", idx, rest)) {
      ch.target = idx;
      if (rest == "/color") ch.path = P::LightColor;
      else if (rest == "/intensity") ch.path = P::LightIntensity;
      else if (rest == "/range") ch.path = P::LightRange;
      else if (rest == "/spot/innerConeAngle") ch.path = P::LightInnerCone;
      else if (rest == "/spot/outerConeAngle") ch.path = P::LightOuterCone;
      else return false;
      return true;
    }
    if (parse("/cameras/", idx, rest)) {
      ch.target = idx;
      if (rest == "/perspective/yfov") ch.path = P::CameraYfov;
      else return false;
      return true;
    }
    return false;
  }

  static std::string pointerOf(const cgltf_animation_channel &c) {
    for (cgltf_size e = 0; e < c.extensions_count; ++e) {
      if (str(c.extensions[e].name) != "KHR_animation_pointer" || !c.extensions[e].data) continue;
      const std::string data = c.extensions[e].data;
      const auto key = data.find("\"pointer\"");
      if (key == std::string::npos) continue;
      const auto q0 = data.find('"', data.find(':', key) + 1);
      const auto q1 = data.find('"', q0 + 1);
      if (q0 == std::string::npos || q1 == std::string::npos) continue;
      std::string out = data.substr(q0 + 1, q1 - q0 - 1);
      // JSON Pointer escapes.
      for (std::size_t p; (p = out.find("~1")) != std::string::npos;) out.replace(p, 2, "/");
      for (std::size_t p; (p = out.find("~0")) != std::string::npos;) out.replace(p, 2, "~");
      return out;
    }
    return "";
  }

  void readAnimations() {
    for (cgltf_size i = 0; i < d_->animations_count; ++i) {
      const cgltf_animation &ga = d_->animations[i];
      ImportAnimation a;
      a.name = ga.name ? ga.name : "animation" + std::to_string(i);
      for (cgltf_size c = 0; c < ga.channels_count; ++c) {
        const cgltf_animation_channel &gc = ga.channels[c];
        if (!gc.sampler || !gc.sampler->input || !gc.sampler->output) continue;
        charge(1, sizeof(AnimationChannel));
        AnimationChannel ch;
        if (gc.target_node && gc.target_path != cgltf_animation_path_type_invalid) {
          ch.target = indexOf(d_->nodes, gc.target_node);
          switch (gc.target_path) {
            case cgltf_animation_path_type_translation: ch.path = AnimationChannel::Path::Translation; break;
            case cgltf_animation_path_type_rotation: ch.path = AnimationChannel::Path::Rotation; break;
            case cgltf_animation_path_type_scale: ch.path = AnimationChannel::Path::Scale; break;
            case cgltf_animation_path_type_weights: ch.path = AnimationChannel::Path::Weights; break;
            default: continue;
          }
        } else {
          const std::string ptr = pointerOf(gc);
          if (ptr.empty() || !pointerTarget(ptr, ch)) {
            dropped(Content::Animation, "animation " + a.name + ": channel " + std::to_string(c) +
                                  (ptr.empty() ? " has no target" : " targets " + ptr + ", which has no X3D field"));
            continue;
          }
        }
        switch (gc.sampler->interpolation) {
          case cgltf_interpolation_type_step: ch.interpolation = AnimationChannel::Interpolation::Step; break;
          case cgltf_interpolation_type_cubic_spline:
            ch.interpolation = AnimationChannel::Interpolation::CubicSpline;
            break;
          default: ch.interpolation = AnimationChannel::Interpolation::Linear; break;
        }
        ch.times = floats(gc.sampler->input);
        ch.values = floats(gc.sampler->output);
        // Sample times must increase; drop a malformed channel rather than
        // build a broken interpolator.
        bool increasing = !ch.times.empty();
        for (std::size_t k = 1; k < ch.times.size(); ++k) increasing = increasing && ch.times[k] > ch.times[k - 1];
        if (!increasing) {
          dropped(Content::Animation, "animation " + a.name + ": channel " + std::to_string(c) +
                                " has times that do not increase; dropped");
          continue;
        }
        a.channels.push_back(std::move(ch));
      }
      s_.animations.push_back(std::move(a));
    }
  }

  void readRoots() {
    const cgltf_scene *scene = d_->scene ? d_->scene : (d_->scenes_count ? &d_->scenes[0] : nullptr);
    if (scene) {
      readEnvironment(*scene);
      for (cgltf_size i = 0; i < scene->nodes_count; ++i) s_.roots.push_back(indexOf(d_->nodes, scene->nodes[i]));
      if (d_->scenes_count > 1)
        dropped(Content::Hierarchy, "glTF file has " + std::to_string(d_->scenes_count) +
                              " scenes; only the default scene is imported");
    } else {
      for (cgltf_size i = 0; i < d_->nodes_count; ++i)
        if (!d_->nodes[i].parent) s_.roots.push_back(static_cast<int>(i));
    }
  }
};

} // namespace

namespace {

void checkParse(cgltf_result pr, const std::string &path) {
  if (pr == cgltf_result_out_of_memory) throw std::bad_alloc();
  if (pr != cgltf_result_success) {
    const char *why = pr == cgltf_result_file_not_found   ? "file not found"
                      : pr == cgltf_result_io_error       ? "read error"
                      : pr == cgltf_result_legacy_gltf    ? "glTF 1.0 is not supported"
                      : pr == cgltf_result_unknown_format ? "not a glTF file"
                                                          : "invalid glTF";
    throw std::runtime_error(std::string("glTF: ") + why + (path.empty() ? "" : ": " + path));
  }
}

// External buffers of an in-memory model come from the caller's reader. An
// exception it throws (a pending fetch) is carried past cgltf and rethrown.
struct ReaderFiles {
  const GltfReader *read;
  std::exception_ptr error;
};

cgltf_result readerFile(const cgltf_memory_options *, const cgltf_file_options *files,
                        const char *path, cgltf_size *size, void **data) {
  auto &state = *static_cast<ReaderFiles *>(files->user_data);
  try {
    auto bytes = (*state.read)(path);
    if (!bytes) return cgltf_result_file_not_found;
    if (*size && bytes->size() < *size) return cgltf_result_data_too_short;
    void *copy = std::malloc(std::max<std::size_t>(bytes->size(), 1));
    if (!copy) return cgltf_result_out_of_memory;
    if (!bytes->empty()) std::memcpy(copy, bytes->data(), bytes->size());
    if (!*size) *size = bytes->size();
    *data = copy;
    return cgltf_result_success;
  } catch (...) {
    state.error = std::current_exception();
    return cgltf_result_io_error;
  }
}

// A model on disk opens itself and the regular files in its directory tree.
struct LocalFiles {
  std::string model, root;
};

// cgltf's tokenizer looks back for the parent of every closing bracket, which
// is quadratic in the nesting depth, and its readers recurse.
bool nestingBounded(std::span<const std::uint8_t> file) {
  if (file.size() >= 20 && std::memcmp(file.data(), "glTF", 4) == 0) { // GLB: the JSON chunk
    std::uint32_t length;
    std::memcpy(&length, file.data() + 12, sizeof(length));
    file = file.subspan(20, std::min<std::size_t>(length, file.size() - 20));
  }
  std::size_t depth = 0;
  bool text = false;
  for (std::size_t i = 0; i < file.size(); ++i) {
    const auto c = file[i];
    if (text) {
      if (c == '\\') ++i;
      else if (c == '"') text = false;
    } else if (c == '"') {
      text = true;
    } else if (c == '{' || c == '[') {
      if (++depth > kMaxNestingDepth) return false;
    } else if ((c == '}' || c == ']') && depth) {
      --depth;
    }
  }
  return true;
}

// cgltf_default_file_read for a UTF-8 name; cgltf's own fopen reads the name
// in the system code page on Windows. cgltf releases the copy with std::free.
cgltf_result readFileCopy(const std::string &name, cgltf_size *size, void **data) {
  std::ifstream in(utf8Path(name), std::ios::binary | std::ios::ate);
  if (!in) return cgltf_result_file_not_found;
  const std::streamoff length = in.tellg();
  if (length < 0) return cgltf_result_io_error;
  const std::size_t wanted = size && *size ? *size : static_cast<std::size_t>(length);
  if (wanted > static_cast<std::size_t>(length)) return cgltf_result_io_error;
  void *copy = std::malloc(std::max<std::size_t>(wanted, 1));
  if (!copy) return cgltf_result_out_of_memory;
  in.seekg(0);
  if (!in.read(static_cast<char *>(copy), static_cast<std::streamsize>(wanted))) {
    std::free(copy);
    return cgltf_result_io_error;
  }
  if (size) *size = wanted;
  *data = copy;
  return cgltf_result_success;
}

cgltf_result readLocalFile(const cgltf_memory_options *memory, const cgltf_file_options *files,
                           const char *path, cgltf_size *size, void **data) {
  const auto &local = *static_cast<const LocalFiles *>(files->user_data);
  if (path == local.model) {
    const auto result = readFileCopy(local.model, size, data);
    if (result != cgltf_result_success ||
        nestingBounded({static_cast<const std::uint8_t *>(*data), *size})) return result;
    cgltf_default_file_release(memory, files, *data);
    return cgltf_result_invalid_json;
  }
  const auto sidecar = sidecarFile(utf8Path(path), local.root);
  if (!sidecar) return cgltf_result_file_not_found;
  // byteLength is a claim: check it before cgltf allocates that much.
  std::error_code ec;
  const auto bytes = std::filesystem::file_size(utf8Path(*sidecar), ec);
  if (ec) return cgltf_result_io_error;
  if (size && *size > bytes) return cgltf_result_data_too_short;
  return readFileCopy(*sidecar, size, data);
}

void releaseReaderFile(const cgltf_memory_options *, const cgltf_file_options *, void *data) {
  std::free(data);
}

} // namespace

static ImportScene finish(cgltf_data *d, cgltf_options &opt, const std::string &path,
                   ReaderFiles *files) {
  std::vector<MeshoptView> compressed;
  struct Guard {
    cgltf_data *d;
    ~Guard() { cgltf_free(d); }
  } guard{d};
  FeatureMetadata::checkBufferBudget(*d);
  // cgltf_validate and the reader walk each node's ancestors.
  std::vector<std::size_t> depths(d->nodes_count);
  for (cgltf_size i = 0; i < d->nodes_count; ++i) {
    std::size_t above = 0;
    const cgltf_node *n = &d->nodes[i];
    for (; n && !depths[n - d->nodes]; n = n->parent)
      if (++above > kMaxNestingDepth) break;
    std::size_t depth = above + (n ? depths[n - d->nodes] : 0);
    if (depth > kMaxNestingDepth) // or a cycle
      throw std::runtime_error("glTF: node hierarchy is too deep in " + path);
    for (n = &d->nodes[i]; n && !depths[n - d->nodes]; n = n->parent) depths[n - d->nodes] = depth--;
  }
  compressed = meshoptViews(*d, path);
#ifdef X3D_HAVE_DRACO
  bool hasDraco = false;
  for (cgltf_size i = 0; i < d->meshes_count; ++i)
    for (cgltf_size j = 0; j < d->meshes[i].primitives_count; ++j)
      hasDraco |= d->meshes[i].primitives[j].has_draco_mesh_compression != 0;
  if (hasDraco) {
    cgltf_size available = kMaxDecompressedBytes;
    for (cgltf_size i = 0; i < d->buffers_count; ++i) {
      dracoCheck(d->buffers[i].size <= available, "source buffers exceed import budget");
      available -= d->buffers[i].size;
    }
  }
#endif
  // An in-memory model resolves buffer uris itself, so cgltf gets no base path.
  const auto loaded = loadBuffers(opt, *d, files ? std::string() : path, compressed);
  if (files && files->error) std::rethrow_exception(files->error);
  if (loaded == cgltf_result_out_of_memory) throw std::bad_alloc();
  if (loaded != cgltf_result_success)
    throw std::runtime_error("glTF: cannot load the buffers of " + path);
  // cgltf_validate reads sparse indices before it checks buffer views against
  // their buffers, so a view past its buffer's end is refused here first.
  // §3.6.2.4 also asks every accessor's offset into its buffer view and buffer,
  // and the view's byte stride, to be multiples of its component size; cgltf
  // reads values in place.
  // A GLB chunk must start on a 4-byte boundary (§4.4.3.1).
  for (cgltf_size i = 0; i < d->buffers_count; ++i)
    if (reinterpret_cast<std::uintptr_t>(d->buffers[i].data) % 4 != 0)
      throw std::runtime_error("glTF: binary chunk is not 4-byte aligned in " + path);
  for (cgltf_size i = 0; i < d->buffer_views_count; ++i) {
    const cgltf_buffer_view &v = d->buffer_views[i];
    if (!v.buffer || v.offset > v.buffer->size || v.size > v.buffer->size - v.offset)
      throw std::runtime_error("glTF: buffer view " + std::to_string(i) +
                               " runs past the end of its buffer in " + path);
  }
  const auto aligned = [](const cgltf_buffer_view *view, cgltf_size offset,
                          cgltf_component_type type) {
    const cgltf_size size = cgltf_component_size(type);
    return !view || size == 0 ||
           ((view->offset + offset) % size == 0 && offset % size == 0 && view->stride % size == 0);
  };
  for (cgltf_size i = 0; i < d->accessors_count; ++i) {
    const cgltf_accessor &a = d->accessors[i];
    if (a.is_sparse) {
      const auto &s=a.sparse;
      const auto width=cgltf_component_size(s.indices_component_type);
      if (!width || !s.indices_buffer_view || !s.values_buffer_view || s.count>a.count ||
          s.indices_byte_offset>s.indices_buffer_view->size ||
          s.count>(s.indices_buffer_view->size-s.indices_byte_offset)/width)
        throw std::runtime_error("glTF: sparse index range in " + path);
    }
    if (!aligned(a.buffer_view, a.offset, a.component_type) ||
        (a.is_sparse &&
         (!aligned(a.sparse.indices_buffer_view, a.sparse.indices_byte_offset,
                   a.sparse.indices_component_type) ||
          !aligned(a.sparse.values_buffer_view, a.sparse.values_byte_offset, a.component_type))))
      throw std::runtime_error("glTF: accessor " + std::to_string(i) +
                               " is not aligned to its component size in " + path);
  }
  // The same declared-buffer budget backs each decoded view and zero-filled
  // accessor.
  cgltf_size bufferBytes = 0;
  for (cgltf_size i = 0; i < d->buffers_count; ++i)
    bufferBytes += std::min(d->buffers[i].size, std::numeric_limits<cgltf_size>::max() - bufferBytes);
  // The scene may repeat shared data. Allow what real files share: the loaded
  // bytes several times over, or a fixed amount for a small file.
  cgltf_size loadedBytes = 0;
  for (cgltf_size i = 0; i < d->buffers_count; ++i)
    if (d->buffers[i].data) loadedBytes += d->buffers[i].size;
  cgltf_size zeroCap = std::max<cgltf_size>(cgltf_size{1} << 16, bufferBytes);
  decodeMeshoptViews(*d, compressed, zeroCap, path);
  if (!compressed.empty())
    for (cgltf_size i = 0; i < d->accessors_count; ++i)
      if (!meshoptAccessorInBounds(d->accessors[i]))
        throw std::runtime_error("glTF: accessor " + std::to_string(i) +
                                 " runs past decoded buffer data in " + path);
#ifdef X3D_HAVE_DRACO
  std::deque<DracoAccessor> dracoStorage;
  cgltf_size remaining = kMaxDecompressedBytes;
  for (cgltf_size i = 0; i < d->meshes_count; ++i)
    for (cgltf_size j = 0; j < d->meshes[i].primitives_count; ++j) {
      auto &prim = d->meshes[i].primitives[j];
      if (prim.has_draco_mesh_compression) decodeDraco(prim, dracoStorage, remaining);
    }
  zeroCap = std::max(zeroCap, kMaxDecompressedBytes - remaining);
#endif
  ImportWarnings warnings;
  std::size_t splats = 0;
  SpzMeshes spz = decodeSpzPrimitives(*d, spzDecodeBudget(bufferBytes), warnings, splats);
  zeroCap = std::max<cgltf_size>(zeroCap, splats * 4); // their accessors hold no bytes
  if (cgltf_validate(d) != cgltf_result_success)
    throw std::runtime_error("glTF: invalid accessor or buffer data in " + path);
  // cgltf_validate checks accessors against their buffer views. An accessor
  // without one reads as zeros (plus any sparse values), so its count is not
  // backed by bytes: a few hundred bytes of JSON could claim billions of
  // elements. Cap its components at the file's buffer bytes (at least 64 Ki),
  // which a zero morph target sized to a real POSITION accessor always meets.
  for (cgltf_size i = 0; i < d->accessors_count; ++i) {
    const cgltf_accessor &a = d->accessors[i];
    if (a.buffer_view) continue;
    const cgltf_size comps = cgltf_num_components(a.type);
    if (comps == 0 || a.count > zeroCap / comps)
      throw std::runtime_error("glTF: accessor " + std::to_string(i) +
                               " has no buffer view and claims " + std::to_string(a.count) +
                               " elements, more than the file's buffer data backs: " + path);
  }
#ifdef X3D_HAVE_DRACO
  loadedBytes += kMaxDecompressedBytes - remaining;
#endif
  for (const auto &view : compressed) loadedBytes += view.decoded.size;
  constexpr std::size_t kMinSceneBytes = std::size_t{512} << 20;
  const std::size_t sceneBudget = std::max(kMinSceneBytes, loadedBytes * 8);
  ImportScene scene;
  scene.warnings = std::move(warnings);
  Reader(d, scene, std::move(spz), sceneBudget).run(path, files ? files->read : nullptr);
  return scene;
}

ImportScene CgltfSource::load(const std::string &path) {
  LocalFiles files{path, sidecarRoot(path)};
  cgltf_options opt{};
  opt.file.read = readLocalFile;
  opt.file.user_data = &files;
  cgltf_data *d = nullptr;
  checkParse(cgltf_parse_file(&opt, path.c_str(), &d), path);
  return finish(d, opt, path, nullptr);
}

ImportScene CgltfSource::loadMemory(std::span<const std::uint8_t> bytes, const std::string &name,
                                    const GltfReader &read) {
  ReaderFiles files{&read, {}};
  cgltf_options opt{};
  opt.file.read = readerFile;
  opt.file.release = releaseReaderFile;
  opt.file.user_data = &files;
  cgltf_data *d = nullptr;
  if (!nestingBounded(bytes)) checkParse(cgltf_result_invalid_json, name);
  checkParse(cgltf_parse(&opt, bytes.data(), bytes.size(), &d), name);
  return finish(d, opt, name, &files);
}

} // namespace x3d::runtime::importer
