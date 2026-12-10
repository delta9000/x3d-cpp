// Extract material descriptors from Appearance fields without loading assets.
// Material texture slots take precedence over Appearance.texture. A missing
// material uses default Phong grey; a missing Appearance uses unlit white.
#ifndef X3D_RUNTIME_EXTRACT_MATERIAL_SYSTEM_HPP
#define X3D_RUNTIME_EXTRACT_MATERIAL_SYSTEM_HPP

#include "GeometryBounds.hpp"
#include "RenderItem.hpp"
#include "TextureExtract.hpp"
#include "FieldRead.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/MultiTexture.hpp"
#include "x3d/core/X3Dtypes.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime::extract {

namespace matsys {

// Map an X3D alphaMode token to the descriptor AlphaMode (§12.4.2). AUTO and
// unknown tokens stay Auto: the host picks the treatment.
inline AlphaMode alphaModeFromToken(const std::string &t) {
  if (t == "OPAQUE") return AlphaMode::Opaque;
  if (t == "MASK") return AlphaMode::Mask;
  if (t == "BLEND") return AlphaMode::Blend;
  return AlphaMode::Auto;
}

// Sampler parameters off an optional TextureProperties node. Defaults match the
// SamplerParams defaults when no TextureProperties is present.
inline SamplerParams samplerOf(const std::shared_ptr<X3DNode> &texNode) {
  SamplerParams s;
  if (!texNode) return s;
  // §18.4.9: a TextureProperties node's boundary modes govern and the texture's
  // own repeatS/T are ignored; extendedSamplerOf back-derives the bools.
  const ExtendedSamplerParams ext = extendedSamplerOf(texNode);
  s.repeatS = ext.repeatS;
  s.repeatT = ext.repeatT;
  if (auto tp = geombounds::getNode(*texNode, "textureProperties")) {
    s.generateMipmaps =
        geombounds::getField<bool>(*tp, "generateMipMaps", true);
    s.anisotropicDegree =
        geombounds::getField<float>(*tp, "anisotropicDegree", 1.0f);
  }
  return s;
}

// Read the X3D v4 xxxTextureMapping field from a material node for a given
// texture field name. The mapping field is <textureFieldName> + "Mapping" by
// X3D v4 convention: baseTexture -> baseTextureMapping, etc. Returns empty
// string (= UV set 0) when the mapping field is absent or has no value.
inline SFString mappingOf(const X3DNode &materialNode, const char *textureFieldName) {
  std::string mappingName = std::string(textureFieldName) + "Mapping";
  return geombounds::getField<SFString>(materialNode, mappingName.c_str(), SFString{});
}

namespace material_detail {
// Texture containers (cube faces, MultiTexture stages, 3D slices) nest only a
// few levels in valid content. A DEF/USE cycle or a shared-subtree fan-out must
// not recurse without bound, so one refOf() call stops descending past
// kMaxTextureNesting levels or kMaxTextureRefs resolved nodes; the refs beyond
// either limit come back empty.
inline constexpr int kMaxTextureNesting = 8;
inline constexpr int kMaxTextureRefs = 4096;
struct RefBudget {
  int depth = 0;
  int refs = 0;
};
} // namespace material_detail

inline TextureRef refOf(const std::shared_ptr<X3DNode> &texNode, TextureRef::Slot slot,
                        material_detail::RefBudget &budget);

// §33.4.2: an empty URL list disables the volume texture. Explicit volume
// and shader bindings retain their declared type, but material slots omit it.
inline bool disabledVolumeTexture(const X3DNode &node) {
  return node.nodeTypeName() == "ImageTexture3D" &&
         geombounds::getField<MFString>(node, "url", {}).empty();
}

// Resolve one texture node into a TextureRef for the given slot, recursively
// retaining cube faces and MultiTexture stages.
inline TextureRef refOf(const std::shared_ptr<X3DNode> &texNode,
                        TextureRef::Slot slot) {
  material_detail::RefBudget budget;
  return refOf(texNode, slot, budget);
}

inline TextureRef refOf(const std::shared_ptr<X3DNode> &texNode, TextureRef::Slot slot,
                        material_detail::RefBudget &budget) {
  TextureRef ref;
  ref.slot = slot;
  if (!texNode) return ref;
  if (budget.depth >= material_detail::kMaxTextureNesting ||
      budget.refs >= material_detail::kMaxTextureRefs)
    return ref;
  ++budget.refs;
  struct Nest {
    int &depth;
    explicit Nest(int &d) : depth(d) { ++depth; }
    ~Nest() { --depth; }
    Nest(const Nest &) = delete;
    Nest &operator=(const Nest &) = delete;
  } nest(budget.depth);
  ref.sourceNode = texNode;
  const std::string t = texNode->nodeTypeName();
  // full §18.4.9 sampler descriptor (TextureProperties
  // boundary/filter/mipmap/anisotropy) co-located with the legacy sampler read.
  ref.extSampler = extendedSamplerOf(texNode);
  ref.sampler = samplerOf(texNode);
  ref.repeatS = ref.sampler.repeatS;
  ref.repeatT = ref.sampler.repeatT;

  if (t == "PixelTexture") {
    ref.source = TextureRef::Source::Inline;
    ref.inlinePixels = geombounds::getField<SFImage>(*texNode, "image", {});
  } else if (t == "MovieTexture") {
    ref.source = TextureRef::Source::Movie;
    // §9.3.2: load FALSE defers reading and displaying URL content.
    if (geombounds::getField<bool>(*texNode, "load", true))
      ref.url = geombounds::getField<MFString>(*texNode, "url", {});
  } else if (t == "ComposedCubeMapTexture") {
    // §34.4.1: six SFNode face textures, no url.
    ref.source = TextureRef::Source::Cube;
    for (const char *face : {"frontTexture", "backTexture", "leftTexture", "rightTexture",
                             "topTexture", "bottomTexture"})
      ref.cubeFaces.push_back(refOf(geombounds::getNode(*texNode, face), slot, budget));
  } else if (t == "GeneratedCubeMapTexture") {
    // §34.4.2: rendered at run time by the consumer (TextureRef::generatedCube).
    ref.source = TextureRef::Source::Cube;
    ref.generatedCube.node = texNode.get();
    ref.generatedCube.update = ::x3d::runtime::enumToken(*texNode, "update", "NONE");
    ref.generatedCube.size =
        std::max<int>(1, geombounds::getField<SFInt32>(*texNode, "size", 128));
  } else if (t == "RenderedTexture") {
    // §18.4.7 (X3D 4.1): drawn at run time by the consumer from
    // SceneExtractor::renderedTextures() (TextureRef::rendered).
    ref.source = TextureRef::Source::Rendered;
    ref.rendered.node = texNode.get();
    ref.rendered.width = std::max<int>(1, geombounds::getField<SFInt32>(*texNode, "width", 128));
    ref.rendered.height = std::max<int>(1, geombounds::getField<SFInt32>(*texNode, "height", 128));
    ref.rendered.depthMap = geombounds::getField<bool>(*texNode, "depthMap", false);
  } else if (t == "ImageCubeMapTexture") {
    // §34.4.3: one image file holds all six faces (e.g. a DDS cube map). A
    // Source::Cube ref with a url and no cubeFaces; the TextureResolver decodes
    // it to six layers (TexturePixels::layers). load FALSE defers reading.
    ref.source = TextureRef::Source::Cube;
    if (geombounds::getField<bool>(*texNode, "load", true))
      ref.url = geombounds::getField<MFString>(*texNode, "url", {});
  } else if (t == "PixelTexture3D") {
    // §33.4.3: inline voxel data — no IO, materialised verbatim.
    ref.source = TextureRef::Source::Tex3D;
    ref.repeatR = ref.extSampler.repeatR;
    ref.tex3d = pixelTexture3DDesc(
        geombounds::getField<MFInt32>(*texNode, "image", {}));
  } else if (t == "ComposedTexture3D") {
    // §33.4.2: a stack of 2D texture nodes, one per depth slice. Reuses
    // the 2D refOf path per slice; width/height resolve when the slices decode.
    ref.source = TextureRef::Source::Tex3D;
    ref.repeatR = ref.extSampler.repeatR;
    for (const auto &slice : geombounds::getField<MFNode>(*texNode, "texture", {}))
      ref.tex3dSlices.push_back(refOf(slice, slot, budget));
    ref.tex3d.depth = static_cast<uint32_t>(ref.tex3dSlices.size());
  } else if (t == "ImageTexture3D") {
    // §33.4.2: a volume file (DDS, NRRD) the TextureResolver decodes into
    // resolvedPixels with TexturePixels::depth slices. load FALSE defers it.
    ref.source = TextureRef::Source::Tex3D;
    ref.repeatR = ref.extSampler.repeatR;
    if (geombounds::getField<bool>(*texNode, "load", true))
      ref.url = geombounds::getField<MFString>(*texNode, "url", {});
  } else if (t == "MultiTexture") {
    ref.source = TextureRef::Source::Multi;
    const auto kids = geombounds::getField<MFNode>(*texNode, "texture", {});
    const auto modes = geombounds::getField<MFString>(*texNode, "mode", {});
    const auto sources = geombounds::getField<MFString>(*texNode, "source", {});
    const auto functions = geombounds::getField<MFString>(*texNode, "function", {});
    const auto color = geombounds::getField<SFColor>(*texNode, "color", {1, 1, 1});
    const auto alpha = geombounds::getField<float>(*texNode, "alpha", 1.0f);
    for (std::size_t i = 0; i < kids.size(); ++i) {
      if (!kids[i] || disabledVolumeTexture(*kids[i])) continue;
      TextureRef stage = refOf(kids[i], slot, budget);
      stage.channel = static_cast<int>(i);
      stage.multiStage = true;
      // §18.4.3: missing stage entries use the specified defaults.
      stage.multiMode = i < modes.size() ? modes[i] : "MODULATE";
      stage.multiSource = i < sources.size() ? sources[i] : "";
      stage.multiFunction = i < functions.size() ? functions[i] : "";
      stage.multiColor = color;
      stage.multiAlpha = alpha;
      ref.multiStages.push_back(std::move(stage));
    }
  } else {
    // ImageTexture and the long tail: a URL list, surfaced verbatim.
    ref.source = TextureRef::Source::Url;
    if (geombounds::getField<bool>(*texNode, "load", true))
      ref.url = geombounds::getField<MFString>(*texNode, "url", {});
  }
  return ref;
}

// Append the texture from a material's SFNode slot, if present, into `out`.
// Returns true if a node was found in that slot (regardless of MultiTexture
// expansion), so the caller can record that a material slot was populated.
// Reads the X3D v4 xxxTextureMapping field (fieldName + "Mapping") and stores
// it in each TextureRef::texCoordMapping; empty = UV set 0.
inline bool appendSlot(const X3DNode &materialNode, const char *fieldName,
                       TextureRef::Slot slot, std::vector<TextureRef> &out) {
  if (!geombounds::hasField(materialNode, fieldName)) return false;
  auto node = geombounds::getNode(materialNode, fieldName);
  if (!node || disabledVolumeTexture(*node)) return false;
  // §34.4.3: "When the url field contains no values, texturing is disabled."
  if (node->nodeTypeName() == "ImageCubeMapTexture" &&
      geombounds::getField<MFString>(*node, "url", {}).empty())
    return false;
  SFString mapping = mappingOf(materialNode, fieldName);
  const bool appearanceTexture = std::string_view(fieldName) == "texture";
  if (dynamic_cast<const x3d::nodes::MultiTexture *>(node.get()) != nullptr) {
    // Keep the existing per-channel material shape while carrying §18.4.3 controls.
    TextureRef multi = refOf(node, slot);
    for (auto &r : multi.multiStages) {
      r.texCoordMapping = mapping;
      r.appearanceTexture = appearanceTexture;
      out.push_back(std::move(r));
    }
  } else {
    TextureRef r = refOf(node, slot);
    r.texCoordMapping = mapping;
    r.appearanceTexture = appearanceTexture;
    out.push_back(std::move(r));
  }
  return true;
}

// Populate `out` with the texture slots authored on a material NODE (the same
// slot dispatch texturesOf uses for the front material). Returns true if any
// slot was populated. Used for both the front material and Appearance.backMaterial
// so the §12.2.3 texture-set match can be compared.
inline bool materialSlotTextures(const X3DNode &material,
                                 std::vector<TextureRef> &out) {
  const std::string t = material.nodeTypeName();
  bool any = false;
  if (t == "PhysicalMaterial") {
    any |= appendSlot(material, "baseTexture", TextureRef::Slot::BaseColor, out);
    any |= appendSlot(material, "metallicRoughnessTexture",
                      TextureRef::Slot::MetallicRoughness, out);
    any |= appendSlot(material, "normalTexture", TextureRef::Slot::Normal, out);
    any |= appendSlot(material, "emissiveTexture", TextureRef::Slot::Emissive, out);
    any |= appendSlot(material, "occlusionTexture", TextureRef::Slot::Occlusion, out);
  } else if (t == "UnlitMaterial") {
    any |= appendSlot(material, "emissiveTexture", TextureRef::Slot::Emissive, out);
    any |= appendSlot(material, "normalTexture", TextureRef::Slot::Normal, out);
  } else {
    // Material (Phong) slots.
    any |= appendSlot(material, "diffuseTexture", TextureRef::Slot::Diffuse, out);
    any |= appendSlot(material, "emissiveTexture", TextureRef::Slot::Emissive, out);
    any |= appendSlot(material, "normalTexture", TextureRef::Slot::Normal, out);
    any |= appendSlot(material, "specularTexture", TextureRef::Slot::Specular, out);
    any |= appendSlot(material, "occlusionTexture", TextureRef::Slot::Occlusion, out);
    any |= appendSlot(material, "shininessTexture", TextureRef::Slot::Shininess, out);
    any |= appendSlot(material, "ambientTexture", TextureRef::Slot::Ambient, out);
  }
  return any;
}

// §12.2.3 compares the authored texture node references and mapping values.
// The effective texture list can include an Appearance fallback or omit a
// disabled texture, so it cannot determine whether the authored pair is valid.
inline std::string backMaterialIssue(const X3DNode *front, const X3DNode *back) {
  if (!back) return {};
  if (!front) return "requires a front material";
  const auto type = front->nodeTypeName();
  if (type == "TwoSidedMaterial")
    return "cannot be used with TwoSidedMaterial";
  if (type != back->nodeTypeName() ||
      (type != "Material" && type != "PhysicalMaterial" && type != "UnlitMaterial"))
    return "requires the same one-sided material class as the front";
  for (const auto &field : front->fields()) {
    const std::string_view name = field.x3dName;
    if (name.ends_with("Texture") && field.type == X3DFieldType::SFNode &&
        geombounds::getNode(*front, field.x3dName.c_str()) != geombounds::getNode(*back, field.x3dName.c_str()))
      return "must share the front material's " + std::string(name);
    if (name.ends_with("TextureMapping") && field.type == X3DFieldType::SFString &&
        geombounds::getField<SFString>(*front, field.x3dName.c_str(), {}) !=
            geombounds::getField<SFString>(*back, field.x3dName.c_str(), {}))
      return "must share the front material's " + std::string(name);
  }
  return {};
}

} // namespace matsys

// Forward decl: materialOf fills MaterialDesc::textures via texturesOf (defined
// below) so the two free functions can reference each other.
inline std::vector<TextureRef> texturesOf(const X3DNode *appearance, bool pointSprite = false);

// materialOf — resolve an Appearance node to a tagged MaterialDesc.
//
//   * appearance == nullptr        => Unlit white  (always-draws debug fallback).
//   * Appearance present, material null => Phong 0.8 grey (spec default Material).
//   * Material         => Phong.
//   * PhysicalMaterial => Physical.
//   * UnlitMaterial    => Unlit.
// alphaMode/alphaCutoff are read off the Appearance regardless of material type.
inline MaterialDesc materialOf(const X3DNode *appearance, const X3DNode *geometry = nullptr) {
  using matsys::alphaModeFromToken;
  using matsys::materialSlotTextures;
  MaterialDesc m;

  if (!appearance) {
    // Null Appearance entirely => Unlit white (matches the SceneExtractor stub).
    m.model = MaterialModel::Unlit;
    m.emissive = SFColor{1.0f, 1.0f, 1.0f};
    return m;
  }

  // alphaMode / alphaCutoff off the Appearance (independent of material type).
  m.alphaMode = alphaModeFromToken(::x3d::runtime::enumToken(*appearance, "alphaMode", "AUTO"));
  m.alphaCutoff = geombounds::getField<float>(*appearance, "alphaCutoff", 0.5f);

  // §12.4.3: an absent node does not enable hatching; a present node's
  // filled/hatched fields both default to TRUE.
  if (auto fp = geombounds::getNode(*appearance, "fillProperties")) {
    m.fill.filled = geombounds::getField<bool>(*fp, "filled", true);
    m.fill.hatched = geombounds::getField<bool>(*fp, "hatched", true);
    m.fill.hatchColor = geombounds::getField<SFColor>(
        *fp, "hatchColor", SFColor{1.0f, 1.0f, 1.0f});
    m.fill.hatchStyle = geombounds::getField<int>(*fp, "hatchStyle", 1);
  }

  // §12.4.6 / §12.4.8: LineProperties / PointProperties children of the
  // Appearance — read before the material dispatch so they are
  // surfaced even when the Appearance has no material (the usual lines/points
  // case, which hits the early "default UnlitMaterial" return below).
  if (auto lp = geombounds::getNode(*appearance, "lineProperties")) {
    m.line.applied = geombounds::getField<bool>(*lp, "applied", true);
    m.line.linetype = geombounds::getField<int>(*lp, "linetype", 1);
    m.line.linewidthScaleFactor =
        geombounds::getField<float>(*lp, "linewidthScaleFactor", 0.0f);
  }
  if (auto pp = geombounds::getNode(*appearance, "pointProperties")) {
    m.point.sprite = geometry && geometry->nodeTypeName() == "PointSet" &&
                     geombounds::getNode(*appearance, "texture");
    m.point.attenuation =
        geombounds::getField<SFVec3f>(*pp, "attenuation", SFVec3f{1.0f, 0.0f, 0.0f});
    m.point.pointSizeScaleFactor =
        geombounds::getField<float>(*pp, "pointSizeScaleFactor", 1.0f);
    m.point.pointSizeMinValue =
        geombounds::getField<float>(*pp, "pointSizeMinValue", 1.0f);
    m.point.pointSizeMaxValue =
        geombounds::getField<float>(*pp, "pointSizeMaxValue", 1.0f);
  }

  // §12.4.1: the surface's acoustic coefficients, whatever the material.
  if (auto ap = geombounds::getNode(*appearance, "acousticProperties")) {
    AcousticDesc a;
    a.enabled = geombounds::getField<bool>(*ap, "enabled", true);
    a.absorption = geombounds::getField<float>(*ap, "absorption", 0.0f);
    a.diffuse = geombounds::getField<float>(*ap, "diffuse", 0.0f);
    a.refraction = geombounds::getField<float>(*ap, "refraction", 0.0f);
    a.specular = geombounds::getField<float>(*ap, "specular", 0.0f);
    a.description = geombounds::getField<std::string>(*ap, "description", std::string{});
    m.acoustic = std::move(a);
  }

  auto material = geombounds::getNode(*appearance, "material");
  auto backNode = geombounds::getNode(*appearance, "backMaterial");
  m.backMaterialConstraintMet = matsys::backMaterialIssue(material.get(), backNode.get()).empty();
  if (!material) {
    // Present Appearance, material=NULL => equivalent to a default UnlitMaterial:
    // lighting off, unlit object colour white (1,1,1), and Appearance.texture acts
    // as the emissive (unlit) texture (§12.4.2, §12.2.5 rule 4).
    m.model = MaterialModel::Unlit;
    m.emissive = SFColor{1.0f, 1.0f, 1.0f};
    for (TextureRef tr : texturesOf(appearance)) {
      tr.slot = TextureRef::Slot::Emissive; // unlit: legacy texture is emissive
      m.textures.push_back(tr);
    }
    return m;
  }

  const auto decodeMaterial = [](const X3DNode &node, MaterialDesc &m) {
    const std::string t = node.nodeTypeName();
    if (t == "PhysicalMaterial") {
      m.model = MaterialModel::Physical;
      SFColor base = geombounds::getField<SFColor>(node, "baseColor",
                                                SFColor{1.0f, 1.0f, 1.0f});
      m.transparency = geombounds::getField<float>(node, "transparency", 0.0f);
      m.physical.baseColor = base;
      m.physical.metallic = geombounds::getField<float>(node, "metallic", 1.0f);
      m.physical.roughness = geombounds::getField<float>(node, "roughness", 1.0f);
      m.physical.occlusionStrength =
          geombounds::getField<float>(node, "occlusionStrength", 1.0f);
      m.emissive = geombounds::getField<SFColor>(node, "emissiveColor",
                                               SFColor{0.0f, 0.0f, 0.0f});
    } else if (t == "UnlitMaterial") {
      m.model = MaterialModel::Unlit;
      SFColor emis = geombounds::getField<SFColor>(node, "emissiveColor",
                                                SFColor{1.0f, 1.0f, 1.0f});
      m.transparency = geombounds::getField<float>(node, "transparency", 0.0f);
      // Unlit: the emissive color is the surface color; toRGBA() reads emissive.
      m.emissive = emis;
    } else {
      // Material (Phong) — also the safe default for any other material-ish node.
      m.model = MaterialModel::Phong;
      SFColor diffuse = geombounds::getField<SFColor>(node, "diffuseColor",
                                                   SFColor{0.8f, 0.8f, 0.8f});
      m.transparency = geombounds::getField<float>(node, "transparency", 0.0f);
      m.phong.diffuse = diffuse;
      m.emissive = geombounds::getField<SFColor>(node, "emissiveColor",
                                               SFColor{0.0f, 0.0f, 0.0f});
      m.phong.specular = geombounds::getField<SFColor>(node, "specularColor",
                                               SFColor{0.0f, 0.0f, 0.0f});
      m.phong.shininess = geombounds::getField<float>(node, "shininess", 0.2f);
      m.phong.ambientIntensity =
          geombounds::getField<float>(node, "ambientIntensity", 0.2f);
      m.phong.occlusionStrength =
          geombounds::getField<float>(node, "occlusionStrength", 1.0f);
    }

    // normalScale (X3DOneSidedMaterialNode, all lit/unlit one-sided materials) — .
    m.normalScale = geombounds::getField<float>(node, "normalScale", 1.0f);
  };
  decodeMaterial(*material, m);

  m.textures = texturesOf(appearance, m.point.sprite);

  // X3D v4 Appearance.backMaterial.
  if (backNode) {
    MaterialDesc bm;
    decodeMaterial(*backNode, bm);
    bm.alphaMode = m.alphaMode; // Appearance fields: both sides share them
    bm.alphaCutoff = m.alphaCutoff;
    // A valid back material sees the same effective texture inputs, including
    // any Appearance.texture that supplies a missing main slot.
    if (m.backMaterialConstraintMet)
      bm.textures = m.textures;
    else
      materialSlotTextures(*backNode, bm.textures);
    m.backMaterial = std::make_unique<MaterialDesc>(std::move(bm));
    m.doubleSided = true;
  } else if (material->nodeTypeName() == "TwoSidedMaterial") {
    // §12.4.7: TwoSidedMaterial lights both sides. With separateBackColor FALSE
    // the front fields colour both sides; with TRUE the back* fields colour the
    // back faces, carried as a Phong backMaterial with the front's textures.
    m.doubleSided = true;
    if (geombounds::getField<bool>(*material, "separateBackColor", false)) {
      MaterialDesc bm;
      bm.model = MaterialModel::Phong;
      bm.alphaMode = m.alphaMode;
      bm.alphaCutoff = m.alphaCutoff;
      bm.doubleSided = true;
      bm.phong.ambientIntensity =
          geombounds::getField<float>(*material, "backAmbientIntensity", 0.2f);
      bm.phong.diffuse = geombounds::getField<SFColor>(*material, "backDiffuseColor",
                                                      SFColor{0.8f, 0.8f, 0.8f});
      bm.emissive = geombounds::getField<SFColor>(*material, "backEmissiveColor",
                                                 SFColor{0.0f, 0.0f, 0.0f});
      bm.phong.shininess = geombounds::getField<float>(*material, "backShininess", 0.2f);
      bm.phong.specular = geombounds::getField<SFColor>(*material, "backSpecularColor",
                                                       SFColor{0.0f, 0.0f, 0.0f});
      bm.transparency = geombounds::getField<float>(*material, "backTransparency", 0.0f);
      bm.textures = m.textures;
      bm.line = m.line;
      bm.point = m.point;
      bm.fill = m.fill;
      m.backMaterial = std::make_unique<MaterialDesc>(std::move(bm));
    }
  }

  return m;
}

// texturesOf — collect the Appearance's textures (§12.2.5).
//
//   * The material's own slots: Material exposes diffuse/emissive/normal/
//     occlusion/specular/shininess/ambient textures; PhysicalMaterial exposes
//     base/metallicRoughness/normal/emissive/occlusion; UnlitMaterial exposes
//     emissive/normal. MultiTexture in any slot expands to one TextureRef per
//     channel.
//   * Appearance.texture (as a BaseColor slot) stands in for the one texture
//     the lighting equations mix into the colour: Material.diffuseTexture,
//     PhysicalMaterial.baseTexture or UnlitMaterial.emissiveTexture. It is
//     surfaced whenever that field is NULL, whatever the other slots hold.
inline std::vector<TextureRef> texturesOf(const X3DNode *appearance, bool pointSprite) {
  using matsys::appendSlot;
  using matsys::materialSlotTextures;
  std::vector<TextureRef> out;
  if (!appearance) return out;

  bool mixedSlot = false;
  if (auto material = geombounds::getNode(*appearance, "material")) {
    materialSlotTextures(*material, out);
    const std::string t = material->nodeTypeName();
    const char *mixedField = t == "PhysicalMaterial" ? "baseTexture"
                             : t == "UnlitMaterial"  ? "emissiveTexture"
                                                     : "diffuseTexture";
    // A disabled texture still occupies the authored slot. A fallback is
    // selected only when that field is NULL (§12.2.5).
    mixedSlot = static_cast<bool>(geombounds::getNode(*material, mixedField));
    if (mixedSlot && pointSprite) {
      const auto primary = t == "PhysicalMaterial" ? TextureRef::Slot::BaseColor
                         : t == "UnlitMaterial" ? TextureRef::Slot::Emissive
                                                : TextureRef::Slot::Diffuse;
      std::erase_if(out, [primary](const TextureRef &ref) { return ref.slot == primary; });
      mixedSlot = false;
    }
  }

  if (!mixedSlot)
    appendSlot(*appearance, "texture", TextureRef::Slot::BaseColor, out);

  return out;
}

} // namespace x3d::runtime::extract
#endif // X3D_RUNTIME_EXTRACT_MATERIAL_SYSTEM_HPP
