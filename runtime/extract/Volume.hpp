// Volume.hpp — X3D §41 volume rendering in the render feed.
// namespace x3d::runtime::extract.
//
// A VolumeData, IsoSurfaceVolumeData or SegmentedVolumeData node is its own
// placement (like GaussianSplats): a RenderItem whose mesh is the box of the
// node's `dimensions` (centred on the local origin, for bounds, culling and
// picking) and whose RenderItem::volume carries everything a renderer needs
// to draw the volume: the data kind, every texture the node and its render
// styles use (TextureRef, resolved like material textures) and the render
// style tree with its parameters. VolumeTrace.hpp is a reference evaluator
// of the §41 style equations over this descriptor.
//
// Volume texture coordinates: a local point p maps to
//   (s, t, r) = (p.x / dimensions.x + 0.5, p.y / dimensions.y + 0.5,
//                p.z / dimensions.z + 0.5)
// so slices lie in XY planes with depth increasing along +Z (§41.2.1).
#ifndef X3D_RUNTIME_EXTRACT_VOLUME_HPP
#define X3D_RUNTIME_EXTRACT_VOLUME_HPP

#include "FieldRead.hpp"
#include "GeometryFields.hpp"
#include "RenderItem.hpp"
#include "TextureExtract.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime::extract {

/// ShadedVolumeStyle.material read as the §41.4.10 lighting inputs (a Material
/// node; any other X3DMaterialNode is read through the same field names).
struct VolumeMaterial {
  x3d::core::SFColor diffuseColor{0.8f, 0.8f, 0.8f};
  x3d::core::SFColor specularColor{0, 0, 0};
  x3d::core::SFColor emissiveColor{0, 0, 0};
  float ambientIntensity = 0.2f;
  float shininess = 0.2f;
  float transparency = 0.0f;
  bool operator==(const VolumeMaterial &) const = default;
};

/// One render style node (§41.4.4–§41.4.13) and its fields. Texture fields are
/// indices into VolumeDesc::textures, -1 when NULL.
struct VolumeStyle {
  enum class Kind {
    OpacityMap,
    BoundaryEnhancement,
    Cartoon,
    Composed,
    EdgeEnhancement,
    Projection,
    SilhouetteEnhancement,
    Shaded,
    ToneMapped,
    Blended,
  };
  enum class ProjectionType { Max, Min, Average };
  enum class WeightFunction { Constant, Alpha1, Alpha2, OneMinusAlpha1, OneMinusAlpha2, Table };

  Kind kind = Kind::OpacityMap;
  /// X3DVolumeRenderStyleNode.enabled (§41.3.3).
  bool enabled = true;
  /// surfaceNormals (BoundaryEnhancement, Cartoon, EdgeEnhancement,
  /// SilhouetteEnhancement, Shaded, ToneMapped): a 3D texture whose RGB is the normal's XYZ.
  int surfaceNormals = -1;

  // OpacityMapVolumeStyle
  int transferFunction = -1;
  // BoundaryEnhancementVolumeStyle
  float retainedOpacity = 0.2f;
  float boundaryOpacity = 0.9f;
  float opacityFactor = 2.0f;
  // CartoonVolumeStyle
  int colorSteps = 4; // clamped to [1, 64]
  x3d::core::SFColorRGBA orthogonalColor{1, 1, 1, 1};
  x3d::core::SFColorRGBA parallelColor{0, 0, 0, 1};
  // ComposedVolumeStyle: the styles in order. BlendedVolumeStyle: at most
  // one entry, the renderStyle applied to its second voxels.
  std::vector<VolumeStyle> styles;
  // EdgeEnhancementVolumeStyle
  x3d::core::SFColorRGBA edgeColor{0, 0, 0, 1};
  float gradientThreshold = 0.4f;
  // ProjectionVolumeStyle
  ProjectionType projectionType = ProjectionType::Max;
  float intensityThreshold = 0.0f;
  // SilhouetteEnhancementVolumeStyle
  float silhouetteBoundaryOpacity = 0.0f;
  float silhouetteRetainedOpacity = 1.0f;
  float silhouetteSharpness = 0.5f;
  // ShadedVolumeStyle
  bool lighting = false;
  bool shadows = false;
  /// phaseFunction "Henyey-Greenstein" (true) or "NONE" (false).
  bool henyeyGreenstein = true;
  std::optional<VolumeMaterial> material;
  // ToneMappedVolumeStyle
  x3d::core::SFColorRGBA coolColor{0, 0, 1, 0};
  x3d::core::SFColorRGBA warmColor{1, 1, 0, 0};
  // BlendedVolumeStyle
  int voxels = -1;
  float weightConstant1 = 0.5f;
  float weightConstant2 = 0.5f;
  WeightFunction weightFunction1 = WeightFunction::Constant;
  WeightFunction weightFunction2 = WeightFunction::Constant;
  int weightTransferFunction1 = -1;
  int weightTransferFunction2 = -1;

  const x3d::nodes::X3DNode *node = nullptr; // the style node (null for a default)

  bool operator==(const VolumeStyle &) const = default;
};

/// Everything a renderer needs to draw one volume data node.
struct VolumeDesc {
  enum class Kind { Volume, IsoSurface, Segmented };
  Kind kind = Kind::Volume;
  const x3d::nodes::X3DNode *node = nullptr;
  x3d::core::SFVec3f dimensions{1, 1, 1};
  /// Every texture the node and its styles reference, resolved by the
  /// session's TextureResolver like material textures. Styles and the fields
  /// below index into it.
  std::vector<TextureRef> textures;
  int voxels = -1;
  int gradients = -1;          // IsoSurfaceVolumeData
  int segmentIdentifiers = -1; // SegmentedVolumeData
  /// VolumeData: exactly one style (an OpacityMapVolumeStyle with default
  /// fields when renderStyle is NULL). IsoSurfaceVolumeData: the styles by
  /// surface (VolumeDesc::isoStyleFor). SegmentedVolumeData: the style per
  /// segment identifier (VolumeDesc::segmentStyle).
  std::vector<VolumeStyle> styles;
  // IsoSurfaceVolumeData
  float contourStepSize = 0.0f;
  float surfaceTolerance = 0.0f;
  std::vector<float> surfaceValues;
  // SegmentedVolumeData
  std::vector<bool> segmentEnabled;

  /// A disabled top-level VolumeData style suppresses the volume (§41.3.3).
  bool volumeStyleEnabled() const {
    return kind != Kind::Volume || styles.empty() || styles.front().enabled;
  }

  /// SegmentedVolumeData: whether segment `id` is drawn (TRUE beyond the list).
  bool segmentOn(int id) const {
    return id < 0 || static_cast<std::size_t>(id) >= segmentEnabled.size() ||
           segmentEnabled[static_cast<std::size_t>(id)];
  }
  /// SegmentedVolumeData: the style of segment `id` (null: default OpacityMap).
  const VolumeStyle *segmentStyle(int id) const {
    if (id < 0 || static_cast<std::size_t>(id) >= styles.size()) return nullptr;
    return &styles[static_cast<std::size_t>(id)];
  }

  /// IsoSurfaceVolumeData: the iso values drawn, ascending, within [0, 1]
  /// (texture data is normalised). One value with a non-zero contourStepSize
  /// adds every value + k * step in range; more than one value ignores the step.
  /// A step that would give more than kMaxIsoValues surfaces is ignored.
  static constexpr std::size_t kMaxIsoValues = 256;
  std::vector<float> isoValues() const {
    std::vector<float> out;
    if (surfaceValues.size() == 1 && contourStepSize != 0.0f) {
      const float base = surfaceValues[0];
      const double step = std::abs(double(contourStepSize));
      // k is counted, not accumulated: a step under base's ulp, or a base far
      // outside [0, 1], must not loop without end.
      const double kLo = std::ceil((0.0 - base) / step), kHi = std::floor((1.0 - base) / step);
      const bool stepped = std::isfinite(base) && std::isfinite(step) && kHi >= kLo &&
                           kHi - kLo < double(kMaxIsoValues);
      if (stepped) {
        const auto n = static_cast<std::size_t>(kHi - kLo);
        for (std::size_t i = 0; i <= n; ++i) { // an integer count: ++k on a huge double is a no-op
          const double k = kLo + double(i);
          const float v = k == 0 ? base : static_cast<float>(base + k * step);
          if (v >= 0.0f && v <= 1.0f) out.push_back(v);
        }
      } else if (base >= 0.0f && base <= 1.0f) {
        out.push_back(base);
      }
      if (base > 1.0f) out.push_back(base);
    } else {
      out = surfaceValues;
      std::sort(out.begin(), out.end());
    }
    return out;
  }
  /// IsoSurfaceVolumeData: the style for iso value `value` (null when the
  /// list is empty). With several surfaceValues the style index follows the
  /// authored value order; in step mode the authored value takes style 0 and
  /// the other surfaces the following styles in increasing iso order. The
  /// last style is reused when there are fewer styles than surfaces.
  const VolumeStyle *isoStyleFor(float value) const {
    if (styles.empty()) return nullptr;
    std::size_t index = 0;
    if (surfaceValues.size() == 1 && contourStepSize != 0.0f) {
      if (value != surfaceValues[0]) {
        const auto all = isoValues();
        std::size_t rank = 1;
        for (float v : all) {
          if (v == surfaceValues[0]) continue;
          if (v == value) break;
          ++rank;
        }
        index = rank;
      }
    } else {
      for (std::size_t i = 0; i < surfaceValues.size(); ++i)
        if (surfaceValues[i] == value) { index = i; break; }
    }
    return &styles[std::min(index, styles.size() - 1)];
  }

  bool operator==(const VolumeDesc &) const = default;
};

/// Whether `n` is a §41 volume data node (its own render placement).
inline bool isVolumeData(const x3d::nodes::X3DNode *n) {
  return dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(n) != nullptr;
}

namespace detail_volume {

using x3d::nodes::X3DNode;

inline int addTexture(VolumeDesc &d, const std::shared_ptr<X3DNode> &tex) {
  if (!tex) return -1;
  d.textures.push_back(matsys::refOf(tex, TextureRef::Slot::BaseColor));
  return static_cast<int>(d.textures.size() - 1);
}

// An SFEnum or SFString token field.
inline std::string tokenOf(const X3DNode &n, const char *name, const std::string &dflt) {
  const std::string e = ::x3d::runtime::enumToken(n, name, "");
  return e.empty() ? geombounds::getField<x3d::core::SFString>(n, name, dflt) : e;
}

inline VolumeStyle::WeightFunction weightFunctionOf(const std::string &t) {
  using W = VolumeStyle::WeightFunction;
  if (t == "ALPHA1") return W::Alpha1;
  if (t == "ALPHA2") return W::Alpha2;
  if (t == "ONE_MINUS_ALPHA1") return W::OneMinusAlpha1;
  if (t == "ONE_MINUS_ALPHA2") return W::OneMinusAlpha2;
  if (t == "TABLE") return W::Table;
  return W::Constant;
}

inline VolumeStyle styleOf(VolumeDesc &d, const std::shared_ptr<X3DNode> &n, int depth = 0) {
  using geombounds::getField;
  using geombounds::getNode;
  VolumeStyle s;
  if (!n) return s;
  s.node = n.get();
  s.enabled = getField<bool>(*n, "enabled", true);
  const std::string t = n->nodeTypeName();
  auto normals = [&] { s.surfaceNormals = addTexture(d, getNode(*n, "surfaceNormals")); };
  if (t == "OpacityMapVolumeStyle") {
    s.kind = VolumeStyle::Kind::OpacityMap;
    s.transferFunction = addTexture(d, getNode(*n, "transferFunction"));
  } else if (t == "BoundaryEnhancementVolumeStyle") {
    s.kind = VolumeStyle::Kind::BoundaryEnhancement;
    s.retainedOpacity = getField<float>(*n, "retainedOpacity", 0.2f);
    s.boundaryOpacity = getField<float>(*n, "boundaryOpacity", 0.9f);
    s.opacityFactor = getField<float>(*n, "opacityFactor", 2.0f);
    normals(); // X3D 4.1; the style's opacity equation has no normal term
  } else if (t == "CartoonVolumeStyle") {
    s.kind = VolumeStyle::Kind::Cartoon;
    s.colorSteps = std::clamp<int>(getField<SFInt32>(*n, "colorSteps", 4), 1, 64);
    s.orthogonalColor = getField<SFColorRGBA>(*n, "orthogonalColor", {1, 1, 1, 1});
    s.parallelColor = getField<SFColorRGBA>(*n, "parallelColor", {0, 0, 0, 1});
    normals();
  } else if (t == "ComposedVolumeStyle") {
    s.kind = VolumeStyle::Kind::Composed;
    if (depth < 16)
      for (const auto &c : getField<MFNode>(*n, "renderStyle", {}))
        if (c) s.styles.push_back(styleOf(d, c, depth + 1));
  } else if (t == "EdgeEnhancementVolumeStyle") {
    s.kind = VolumeStyle::Kind::EdgeEnhancement;
    s.edgeColor = getField<SFColorRGBA>(*n, "edgeColor", {0, 0, 0, 1});
    s.gradientThreshold = getField<float>(*n, "gradientThreshold", 0.4f);
    normals();
  } else if (t == "ProjectionVolumeStyle") {
    s.kind = VolumeStyle::Kind::Projection;
    const std::string type = tokenOf(*n, "type", "MAX");
    s.projectionType = type == "MIN"       ? VolumeStyle::ProjectionType::Min
                       : type == "AVERAGE" ? VolumeStyle::ProjectionType::Average
                                           : VolumeStyle::ProjectionType::Max;
    s.intensityThreshold = getField<float>(*n, "intensityThreshold", 0.0f);
  } else if (t == "SilhouetteEnhancementVolumeStyle") {
    s.kind = VolumeStyle::Kind::SilhouetteEnhancement;
    s.silhouetteBoundaryOpacity = getField<float>(*n, "silhouetteBoundaryOpacity", 0.0f);
    s.silhouetteRetainedOpacity = getField<float>(*n, "silhouetteRetainedOpacity", 1.0f);
    s.silhouetteSharpness = getField<float>(*n, "silhouetteSharpness", 0.5f);
    normals();
  } else if (t == "ShadedVolumeStyle") {
    s.kind = VolumeStyle::Kind::Shaded;
    s.lighting = getField<bool>(*n, "lighting", false);
    s.shadows = getField<bool>(*n, "shadows", false);
    s.henyeyGreenstein =
        getField<SFString>(*n, "phaseFunction", "Henyey-Greenstein") != "NONE";
    if (auto m = getNode(*n, "material")) {
      VolumeMaterial vm;
      vm.diffuseColor = getField<SFColor>(*m, "diffuseColor", vm.diffuseColor);
      vm.specularColor = getField<SFColor>(*m, "specularColor", vm.specularColor);
      vm.emissiveColor = getField<SFColor>(*m, "emissiveColor", vm.emissiveColor);
      vm.ambientIntensity = getField<float>(*m, "ambientIntensity", vm.ambientIntensity);
      vm.shininess = getField<float>(*m, "shininess", vm.shininess);
      vm.transparency = getField<float>(*m, "transparency", vm.transparency);
      s.material = vm;
    }
    normals();
  } else if (t == "ToneMappedVolumeStyle") {
    s.kind = VolumeStyle::Kind::ToneMapped;
    s.coolColor = getField<SFColorRGBA>(*n, "coolColor", {0, 0, 1, 0});
    s.warmColor = getField<SFColorRGBA>(*n, "warmColor", {1, 1, 0, 0});
    normals();
  } else if (t == "BlendedVolumeStyle") {
    s.kind = VolumeStyle::Kind::Blended;
    s.voxels = addTexture(d, getNode(*n, "voxels"));
    s.weightConstant1 = getField<float>(*n, "weightConstant1", 0.5f);
    s.weightConstant2 = getField<float>(*n, "weightConstant2", 0.5f);
    s.weightFunction1 = weightFunctionOf(tokenOf(*n, "weightFunction1", "CONSTANT"));
    s.weightFunction2 = weightFunctionOf(tokenOf(*n, "weightFunction2", "CONSTANT"));
    s.weightTransferFunction1 = addTexture(d, getNode(*n, "weightTransferFunction1"));
    s.weightTransferFunction2 = addTexture(d, getNode(*n, "weightTransferFunction2"));
    if (auto rs = getNode(*n, "renderStyle"); rs && depth < 16)
      s.styles.push_back(styleOf(d, rs, depth + 1));
    normals();
  } else {
    s.node = nullptr; // not a render style: the default OpacityMap
  }
  return s;
}

} // namespace detail_volume

/// The VolumeDesc of a volume data node with unresolved texture refs (the
/// extractor resolves them), or nullopt when `n` is not a volume data node.
inline std::optional<VolumeDesc> volumeDescOf(const x3d::nodes::X3DNode &n) {
  using geombounds::getField;
  using geombounds::getNode;
  if (!isVolumeData(&n)) return std::nullopt;
  VolumeDesc d;
  d.node = &n;
  d.dimensions = getField<SFVec3f>(n, "dimensions", {1, 1, 1});
  d.voxels = detail_volume::addTexture(d, getNode(n, "voxels"));
  const std::string t = n.nodeTypeName();
  if (t == "IsoSurfaceVolumeData") {
    d.kind = VolumeDesc::Kind::IsoSurface;
    d.gradients = detail_volume::addTexture(d, getNode(n, "gradients"));
    d.contourStepSize = getField<float>(n, "contourStepSize", 0.0f);
    d.surfaceTolerance = getField<float>(n, "surfaceTolerance", 0.0f);
    d.surfaceValues = getField<MFFloat>(n, "surfaceValues", {});
    for (const auto &s : getField<MFNode>(n, "renderStyle", {}))
      d.styles.push_back(detail_volume::styleOf(d, s));
  } else if (t == "SegmentedVolumeData") {
    d.kind = VolumeDesc::Kind::Segmented;
    d.segmentIdentifiers = detail_volume::addTexture(d, getNode(n, "segmentIdentifiers"));
    d.segmentEnabled = getField<MFBool>(n, "segmentEnabled", {});
    for (const auto &s : getField<MFNode>(n, "renderStyle", {}))
      d.styles.push_back(detail_volume::styleOf(d, s));
  } else {
    d.kind = VolumeDesc::Kind::Volume;
    d.styles.push_back(detail_volume::styleOf(d, getNode(n, "renderStyle")));
  }
  return d;
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_VOLUME_HPP
