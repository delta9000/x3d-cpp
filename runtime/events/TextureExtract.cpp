#include "TextureExtract.hpp"

#include "CoreTypes.hpp"
#include "FieldRead.hpp"
#include "GeometryFields.hpp"
#include "Texture3D.hpp"
#include "UrlRefreshSystem.hpp"
#include "x3d/nodes/MultiTextureCoordinate.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x3d::runtime::extract {

namespace matsys {

// Sampler parameters off an optional TextureProperties node. Defaults match the
// SamplerParams defaults when no TextureProperties is present.
SamplerParams samplerOf(const std::shared_ptr<X3DNode> &texNode) {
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

// §33.4.2: an empty URL list disables the volume texture. Explicit volume
// and shader bindings retain their declared type, but material slots omit it.
bool disabledVolumeTexture(const X3DNode &node) {
  return node.nodeTypeName() == "ImageTexture3D" &&
         geombounds::getField<MFString>(node, "url", {}).empty();
}

namespace material_detail {
namespace {

struct RefBudget {
  int depth = 0;
  int refs = 0;
};

TextureRef refOf(const std::shared_ptr<X3DNode> &texNode, TextureRef::Slot slot,
                 RefBudget &budget) {
  TextureRef ref;
  ref.slot = slot;
  if (!texNode) return ref;
  if (budget.depth >= kMaxTextureNesting ||
      budget.refs >= kMaxTextureRefs)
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

} // namespace
} // namespace material_detail

// Resolve one texture node into a TextureRef for the given slot, recursively
// retaining cube faces and MultiTexture stages.
TextureRef refOf(const std::shared_ptr<X3DNode> &texNode, TextureRef::Slot slot) {
  material_detail::RefBudget budget;
  return material_detail::refOf(texNode, slot, budget);
}

} // namespace matsys

namespace {

// §18.4.9 Table 18.7 — TextureProperties boundary-mode token -> BoundaryMode.
BoundaryMode boundaryModeFromToken(const std::string &t) {
  if (t == "CLAMP") return BoundaryMode::Clamp;
  if (t == "CLAMP_TO_EDGE") return BoundaryMode::ClampToEdge;
  if (t == "CLAMP_TO_BOUNDARY") return BoundaryMode::ClampToBoundary;
  if (t == "MIRRORED_REPEAT") return BoundaryMode::MirroredRepeat;
  return BoundaryMode::Repeat; // "REPEAT" / unknown.
}

// §18.4.9 Table 18.8 — magnification filter token -> MagFilter.
MagFilter magFilterFromToken(const std::string &t) {
  if (t == "AVG_PIXEL") return MagFilter::AvgPixel;
  if (t == "NEAREST_PIXEL") return MagFilter::NearestPixel;
  if (t == "FASTEST") return MagFilter::Fastest;
  if (t == "NICEST") return MagFilter::Nicest;
  return MagFilter::Default;
}

// §18.4.9 Table 18.9 — minification filter token -> MinFilter.
MinFilter minFilterFromToken(const std::string &t) {
  if (t == "AVG_PIXEL") return MinFilter::AvgPixel;
  if (t == "AVG_PIXEL_AVG_MIPMAP") return MinFilter::AvgPixelAvgMipmap;
  if (t == "AVG_PIXEL_NEAREST_MIPMAP") return MinFilter::AvgPixelNearestMipmap;
  if (t == "NEAREST_PIXEL") return MinFilter::NearestPixel;
  if (t == "NEAREST_PIXEL_AVG_MIPMAP") return MinFilter::NearestPixelAvgMipmap;
  if (t == "NEAREST_PIXEL_NEAREST_MIPMAP")
    return MinFilter::NearestPixelNearestMipmap;
  if (t == "FASTEST") return MinFilter::Fastest;
  if (t == "NICEST") return MinFilter::Nicest;
  return MinFilter::Default;
}

// §18.4.9 Table 18.9 — textureCompression token -> TextureCompression.
TextureCompression compressionFromToken(const std::string &t) {
  if (t == "DEFAULT") return TextureCompression::Default;
  if (t == "HIGH") return TextureCompression::High;
  if (t == "LOW") return TextureCompression::Low;
  if (t == "MEDIUM") return TextureCompression::Medium;
  if (t == "NICEST") return TextureCompression::Nicest;
  return TextureCompression::Fastest;
}

// §18.4.8 Table 18.6 — TextureCoordinateGenerator mode token -> TexCoordGenMode.
TexCoordGenMode genModeFromToken(const std::string &t) {
  // Tokens arrive in their X3D 4.1 spelling (readers map 4.0 spellings).
  if (t == "CAMERA_SPACE_NORMAL") return TexCoordGenMode::CameraSpaceNormal;
  if (t == "CAMERA_SPACE_POSITION") return TexCoordGenMode::CameraSpacePosition;
  if (t == "CAMERA_SPACE_REFLECTION_VECTOR")
    return TexCoordGenMode::CameraSpaceReflectionVector;
  if (t == "SPHERE_LOCAL") return TexCoordGenMode::SphereLocal;
  if (t == "COORD") return TexCoordGenMode::Coord;
  if (t == "COORD_EYE") return TexCoordGenMode::CoordEye;
  if (t == "NOISE") return TexCoordGenMode::Noise;
  if (t == "NOISE_EYE") return TexCoordGenMode::NoiseEye;
  if (t == "SPHERE_REFLECT") return TexCoordGenMode::SphereReflect;
  if (t == "SPHERE_REFLECT_LOCAL") return TexCoordGenMode::SphereReflectLocal;
  return TexCoordGenMode::Sphere; // "SPHERE" / unknown.
}

TextureTransform2DParams textureTransformParamsOfNode(const x3d::nodes::X3DNode &tt) {
  TextureTransform2DParams p; // identity by default.
  const std::string t = tt.nodeTypeName();
  if (t == "MultiTextureTransform") {
    const auto children =
        geombounds::getField<MFNode>(tt, "textureTransform", {});
    for (const auto &child : children) {
      if (!child) continue;
      const auto childType = child->nodeTypeName();
      if (childType == "TextureTransform" || childType == "TextureTransform2D" ||
          childType == "TextureTransformMatrix3D")
        return textureTransformParamsOfNode(*child);
    }
    return p;
  }

  if (t == "TextureTransformMatrix3D") {
    const SFMatrix4f m = geombounds::getField<SFMatrix4f>(tt, "matrix", {});
    p.hasMatrix = true;
    // The field's fourth row is the translation (§5.3.11); p.matrix maps the
    // column vector (s, t, 1).
    p.matrix = {
        m.matrix[0][0], m.matrix[1][0], m.matrix[3][0],
        m.matrix[0][1], m.matrix[1][1], m.matrix[3][1],
        m.matrix[0][3], m.matrix[1][3], m.matrix[3][3]};
    return p;
  }

  if (t != "TextureTransform" && t != "TextureTransform2D") return p;

  const SFVec2f center =
      geombounds::getField<SFVec2f>(tt, "center", SFVec2f{0.0f, 0.0f});
  const SFVec2f scale =
      geombounds::getField<SFVec2f>(tt, "scale", SFVec2f{1.0f, 1.0f});
  const SFVec2f translation =
      geombounds::getField<SFVec2f>(tt, "translation", SFVec2f{0.0f, 0.0f});
  p.centerS = center.x;
  p.centerT = center.y;
  p.rotation = geombounds::getField<float>(tt, "rotation", 0.0f);
  p.scaleS = scale.x;
  p.scaleT = scale.y;
  p.translationS = translation.x;
  p.translationT = translation.y;
  return p;
}

std::vector<TextureTransform2DParams>
textureTransformParamsListOfNode(const x3d::nodes::X3DNode &tt) {
  if (tt.nodeTypeName() != "MultiTextureTransform")
    return {textureTransformParamsOfNode(tt)};
  std::vector<TextureTransform2DParams> out;
  const auto children = geombounds::getField<MFNode>(tt, "textureTransform", {});
  out.reserve(children.size());
  for (const auto &child : children)
    out.push_back(child ? textureTransformParamsOfNode(*child)
                        : TextureTransform2DParams{});
  return out;
}

MFNode textureTransformNodes(const X3DNode *appearance) {
  if (!appearance) return {};
  auto transform = geombounds::getNode(*appearance, "textureTransform");
  if (!transform) return {};
  if (transform->nodeTypeName() == "MultiTextureTransform")
    return geombounds::getField<MFNode>(*transform, "textureTransform", {});
  return {std::move(transform)};
}

std::size_t textureTransformIndex(const MFNode &transforms, bool positional,
                                  int channel, std::string_view mapping) {
  if (positional)
    return transforms.size() == 1 ? 0u : static_cast<std::size_t>(std::max(0, channel));
  if (!mapping.empty())
    for (std::size_t i = 0; i < transforms.size(); ++i)
      if (transforms[i] &&
          geombounds::getField<SFString>(*transforms[i], "mapping", {}) == mapping)
        return i;
  return 0;
}

} // namespace

std::vector<TextureTransform2DParams>
textureTransformParamsListOf(const x3d::nodes::X3DNode *appearance) {
  if (!appearance) return {};
  auto tt = geombounds::getNode(*appearance, "textureTransform");
  if (!tt) return {};
  return textureTransformParamsListOfNode(*tt);
}

// Appearance transforms apply to surface-map coordinates. Glyph UVs locate
// rectangles in a host atlas and must survive the bake verbatim.
void applyTextureTransformsToMesh(
    MeshData &mesh, const std::vector<TextureTransform2DParams> &params) {
  if (params.empty()) return;
  if (!mesh.isGlyphMesh && mesh.texcoordSets.empty() && !mesh.texcoords.empty())
    mesh.texcoordSets.push_back(mesh.texcoords);
  if (!mesh.texcoordSets.empty() && mesh.texcoordSets.size() < params.size()) {
    // A stage without its own UV set samples the last authored/default set.
    // Copy it before baking so each stage can use its own transform (§18.4.5).
    const auto lastSet = mesh.texcoordSets.back();
    mesh.texcoordSets.resize(params.size(), lastSet);
  }
  for (std::size_t i = 0; i < mesh.texcoordSets.size(); ++i) {
    if (params.size() != 1 && i >= params.size())
      continue;
    const auto &transform = params[params.size() == 1 ? 0 : i];
    if (isIdentityTextureTransform(transform))
      continue;
    for (SFVec2f &uv : mesh.texcoordSets[i]) {
      const std::array<float, 2> r =
          applyTextureTransform(uv.x, uv.y, transform);
      uv.x = r[0];
      uv.y = r[1];
    }
  }
  if (!mesh.isGlyphMesh && !mesh.texcoordSets.empty())
    mesh.texcoords = mesh.texcoordSets[0];
}

std::vector<TextureCoordinateBake>
planTextureCoordinateBake(const MeshData &mesh, MaterialDesc &material,
                          const X3DNode *appearance) {
  const auto transforms = textureTransformNodes(appearance);
  if (transforms.empty()) return {};
  const std::size_t count = mesh.texcoordSets.empty()
      ? (!mesh.isGlyphMesh && !mesh.texcoords.empty() ? 1u : 0u)
      : mesh.texcoordSets.size();
  if (count == 0) return {};

  // Pair indices before converting transforms to values so animation keeps
  // separate streams even when their transforms temporarily have equal values.
  using Binding = std::pair<std::size_t, std::size_t>;
  std::vector<Binding> bindings;
  std::map<Binding, std::size_t> channels;
  std::size_t baseCount = std::max(count, transforms.size());
  for (auto *side = &material; side; side = side->backMaterial.get())
    for (const auto &texture : side->textures)
      if (texture.appearanceTexture && texture.channel >= 0)
        baseCount = std::max(baseCount, static_cast<std::size_t>(texture.channel) + 1);
  for (std::size_t i = 0; i < baseCount; ++i) {
    const auto slot = transforms.size() == 1 ? 0u : std::min(i, transforms.size());
    bindings.emplace_back(std::min(i, count - 1), slot);
  }
  for (auto *side = &material; side; side = side->backMaterial.get())
    for (const auto &texture : side->textures)
      if (texture.appearanceTexture && texture.channel >= 0 &&
          texture.source == TextureRef::Source::Tex3D)
        bindings[texture.channel].second = transforms.size();
  for (std::size_t i = 0; i < bindings.size(); ++i)
    channels.try_emplace(bindings[i], i);

  for (auto *side = &material; side; side = side->backMaterial.get()) {
    for (auto &texture : side->textures) {
      if (texture.hasTexCoordGen || texture.appearanceTexture ||
          texture.source == TextureRef::Source::Cube)
        continue;
      const auto source = std::min(static_cast<std::size_t>(std::max(0, texture.channel)),
                                   count - 1);
      const bool volume = texture.source == TextureRef::Source::Tex3D;
      if (volume) {
        const auto &str = mesh.texcoordSets3.empty()
            ? mesh.texcoords3
            : mesh.texcoordSets3[std::min(source, mesh.texcoordSets3.size() - 1)];
        if (!str.empty()) continue;
      }
      // A volume's fallback uses the base (s,t,0); its 3D matrix belongs to
      // the texture and must be applied once, after selecting coordinates.
      const auto slot = volume ? transforms.size()
          : textureTransformIndex(transforms, false, texture.channel, texture.texCoordMapping);
      const Binding binding{source, slot};
      auto [match, inserted] = channels.try_emplace(binding, bindings.size());
      if (inserted) bindings.push_back(binding);
      texture.channel = static_cast<int>(match->second);
    }
  }

  std::vector<TextureCoordinateBake> plan;
  plan.reserve(bindings.size());
  for (const auto &[source, slot] : bindings) {
    const auto node = slot < transforms.size() ? transforms[slot] : nullptr;
    plan.push_back({source, node ? textureTransformParamsOfNode(*node)
                                : TextureTransform2DParams{}});
  }
  return plan;
}

void bakeTextureCoordinates(MeshData &mesh,
                            const std::vector<TextureCoordinateBake> &plan) {
  if (plan.empty()) return;
  auto sets = std::move(mesh.texcoordSets);
  if (sets.empty()) sets.push_back(mesh.texcoords);
  auto sets3 = std::move(mesh.texcoordSets3);
  mesh.texcoordSets.clear();
  mesh.texcoordSets3.clear();
  for (const auto &[source, transform] : plan) {
    auto &uvs = mesh.texcoordSets.emplace_back(sets[source]);
    if (!isIdentityTextureTransform(transform))
      for (auto &uv : uvs) {
        const auto st = applyTextureTransform(uv.x, uv.y, transform);
        uv = {st[0], st[1]};
      }
    if (!sets3.empty())
      mesh.texcoordSets3.push_back(sets3[std::min(source, sets3.size() - 1)]);
  }
  if (!mesh.isGlyphMesh) mesh.texcoords = mesh.texcoordSets.front();
}

// pixelTexture3DDesc — decode a PixelTexture3D.image MFInt32 (§33.4.3) into a
// Texture3DDesc. Wire form: numComponents, width, height, depth, then
// width*height*depth pixel values; each pixel packs numComponents bytes as one
// integer, unpacked MSB-first into component bytes (identical to SFImage /
// parseImageFrom). numComponents is clamped to [0,4]; the pixel loop is bounded
// by both the claimed count and the token stream, so a hostile image cannot
// over-allocate. A short/empty image yields a zero-size descriptor.
Texture3DDesc pixelTexture3DDesc(const std::vector<int> &image) {
  Texture3DDesc d;
  if (image.size() < 4) return d;
  const int nc = std::clamp(image[0], 0, 4);
  const long long w = image[1] > 0 ? image[1] : 0;
  const long long h = image[2] > 0 ? image[2] : 0;
  const long long dep = image[3] > 0 ? image[3] : 0;
  d.numComponents = static_cast<uint32_t>(nc);
  d.width = static_cast<uint32_t>(w);
  d.height = static_cast<uint32_t>(h);
  d.depth = static_cast<uint32_t>(dep);
  // Size from the tokens present, never from the header alone: w*h*dep can
  // overflow and a four-token image can claim any size.
  const std::size_t avail = image.size() - 4;
  std::size_t pixels = 0;
  if (w > 0 && h > 0 && dep > 0) {
    const auto wh = static_cast<unsigned long long>(w) * static_cast<unsigned long long>(h);
    pixels = (wh > avail || static_cast<unsigned long long>(dep) > avail / wh)
                 ? avail
                 : static_cast<std::size_t>(wh * static_cast<unsigned long long>(dep));
  }
  d.texels.reserve(pixels * static_cast<std::size_t>(nc));
  std::size_t i = 4;
  for (std::size_t p = 0; p < pixels && i < image.size(); ++p) {
    const unsigned long packed = static_cast<unsigned long>(image[i++]) & 0xFFFFFFFFul;
    for (int b = nc - 1; b >= 0; --b)
      d.texels.push_back(static_cast<uint8_t>((packed >> (8u * static_cast<unsigned>(b))) & 0xFFu));
  }
  return d;
}

// extendedSamplerOf — resolve a texture node's §18.4.9 sampler state.
//
//   * No TextureProperties: repeatS/T read off the texture node; boundary modes
//     DERIVE from them (Repeat <-> repeat==TRUE, ClampToEdge otherwise, §18.2.3);
//     filters Default; no mipmaps; isotropic.
//   * With TextureProperties (non-null): boundaryModeS/T + filters + generate
//     MipMaps + anisotropicDegree GOVERN; repeatS/T are kept for legacy consumers
//     but the boundary enums are authoritative (§18.4.9). repeatS/T are also
//     back-derived from the boundary modes so a legacy bool-only consumer still
//     sees a sensible REPEAT vs non-REPEAT value.
ExtendedSamplerParams extendedSamplerOf(const std::shared_ptr<x3d::nodes::X3DNode> &texNode) {
  ExtendedSamplerParams s;
  if (!texNode) return s;

  s.repeatS = geombounds::getField<bool>(*texNode, "repeatS", true);
  s.repeatT = geombounds::getField<bool>(*texNode, "repeatT", true);
  // repeatR exists only on 3D texture nodes (§33); absent on 2D, defaults true.
  s.repeatR = geombounds::getField<bool>(*texNode, "repeatR", true);

  auto tp = geombounds::getNode(*texNode, "textureProperties");
  if (!tp) {
    // Legacy path: derive boundary modes from repeatS/T/R (§18.2.3, §33).
    s.boundaryModeS = boundaryModeFromRepeat(s.repeatS);
    s.boundaryModeT = boundaryModeFromRepeat(s.repeatT);
    s.boundaryModeR = boundaryModeFromRepeat(s.repeatR);
    return s;
  }

  // TextureProperties governs (§18.4.9). repeatS/T/R on the texture node ignored.
  s.boundaryModeS = boundaryModeFromToken(enumToken(*tp, "boundaryModeS", "REPEAT"));
  s.boundaryModeT = boundaryModeFromToken(enumToken(*tp, "boundaryModeT", "REPEAT"));
  s.boundaryModeR = boundaryModeFromToken(enumToken(*tp, "boundaryModeR", "REPEAT"));
  s.borderColor = geombounds::getField<SFColorRGBA>(*tp, "borderColor", {0, 0, 0, 0});
  s.magnificationFilter =
      magFilterFromToken(enumToken(*tp, "magnificationFilter", "DEFAULT"));
  s.minificationFilter =
      minFilterFromToken(enumToken(*tp, "minificationFilter", "DEFAULT"));
  s.generateMipmaps = geombounds::getField<bool>(*tp, "generateMipMaps", false);
  s.anisotropicDegree =
      geombounds::getField<float>(*tp, "anisotropicDegree", 1.0f);
  s.borderWidth = std::clamp(geombounds::getField<int>(*tp, "borderWidth", 0), 0, 1);
  const float priority = geombounds::getField<float>(*tp, "texturePriority", 0.0f);
  s.texturePriority = std::isfinite(priority) ? std::clamp(priority, 0.0f, 1.0f) : 0.0f;
  s.textureCompression =
      compressionFromToken(enumToken(*tp, "textureCompression", "DEFAULT"));
  // Back-derive the legacy repeat bools so a bool-only consumer stays sane.
  s.repeatS = (s.boundaryModeS == BoundaryMode::Repeat ||
               s.boundaryModeS == BoundaryMode::MirroredRepeat);
  s.repeatT = (s.boundaryModeT == BoundaryMode::Repeat ||
               s.boundaryModeT == BoundaryMode::MirroredRepeat);
  s.repeatR = (s.boundaryModeR == BoundaryMode::Repeat ||
               s.boundaryModeR == BoundaryMode::MirroredRepeat);
  return s;
}

// texCoordGenOf — when a geometry node's texCoord field is a
// TextureCoordinateGenerator, surface the mode+parameter as a TexCoordGenDesc
// (§18.4.8). The renderer computes the actual per-vertex UVs from view state.
// Sets *has=true only when a generator is present; otherwise *has=false and the
// returned (default-Sphere) descriptor must be ignored.
TexCoordGenDesc texCoordGenOf(const x3d::nodes::X3DNode *geom, bool *has,
                              int channel) {
  TexCoordGenDesc d;
  if (has) *has = false;
  if (!geom) return d;
  auto tc = geombounds::getNode(*geom, "texCoord");
  if (tc && dynamic_cast<const x3d::nodes::MultiTextureCoordinate *>(tc.get()) != nullptr) {
    const auto children = geombounds::getField<MFNode>(*tc, "texCoord", {});
    if (children.empty())
      return d;
    const auto index = std::min(static_cast<std::size_t>(std::max(channel, 0)),
                                children.size() - 1);
    tc = children[index];
  }
  if (!tc || tc->nodeTypeName() != "TextureCoordinateGenerator") return d;
  d.mode = genModeFromToken(enumToken(*tc, "mode", "SPHERE"));
  d.parameter = geombounds::getField<std::vector<float>>(*tc, "parameter", {});
  if (has) *has = true;
  return d;
}

// Volume refs require a single 3D payload. Separate their cache entries from
// surface refs so both can interpret a resolver result for the same URL.
std::string textureMemoKey(const std::string &url, const TextureRef &ref,
                           bool withBase) {
  std::string key(1, ref.source == TextureRef::Source::Tex3D ? 'V' : 'S');
  if (withBase)
    key += std::to_string(ref.baseUrl.size()) + ":" + ref.baseUrl;
  return key + url;
}

// resolveTextureRefs — thread the embedder's TextureResolver onto each ref's
// resolvedPixels. The caller applies the MFString fallback order: try each URL
// in order and keep the `FIRST` Ready (or Pending) result; only when every URL
// Fails does the ref stay Failed. Source::Inline (PixelTexture) and Source::Movie
// never go through the resolver (Inline is decoded from inlinePixels; Movie is
// descriptor-only) — their resolvedPixels stays makeFailed().
//
// At least one callback must be valid; resolverWithBase takes precedence.
// The default makeNullTextureResolver() supplies the white-fallback PoC path.
//
// `memo` (optional, ADR-0045) de-duplicates resolves by URL, plus baseUrl
// when resolverWithBase is supplied. Decoding is the most expensive thing at
// this seam and one URL is routinely shared by many
// placements, so the extractor threads a per-snapshot memo through and N
// placements of one textured DEF'd Shape cost one embedder call and one shared
// buffer instead of N of each.
//
// `stale` (optional) holds Ready surfaces a §9.3.2 autoRefresh has retired
// from `memo`: the refreshed url is asked again, and while it answers Pending
// or Failed the previous surface stays on the ref, so a refresh never blanks a
// texture. A Ready answer replaces the stale entry.
//
// only Ready results are memoized, deliberately. Pending means "not decoded yet,
// retry on a later frame" — caching it would freeze the retry and the texture
// would never appear. Failed is likewise re-offered, so a resolver that recovers
// (a late mount, a warmed cache) is not permanently written off. Neither carries
// pixel payload, so re-offering them costs nothing that matters.
void resolveTextureRefs(
    std::vector<TextureRef> &refs, const TextureResolver &resolver,
    std::unordered_map<std::string, TexturePixelResult> *memo,
    const TextureResolverWithBase &resolverWithBase,
    std::unordered_map<std::string, TexturePixelResult> *stale,
    const UrlRefreshSystem *refresh) {
  if (!resolver && !resolverWithBase) return; // defensive: never call a null std::function.
  for (TextureRef &ref : refs) {
    if (ref.source == TextureRef::Source::Multi) {
      resolveTextureRefs(ref.multiStages, resolver, memo, resolverWithBase, stale, refresh);
      continue;
    }
    if (ref.source == TextureRef::Source::Cube && !ref.cubeFaces.empty()) {
      resolveTextureRefs(ref.cubeFaces, resolver, memo, resolverWithBase, stale, refresh); // Each cube face.
      continue;
    }
    if (ref.source == TextureRef::Source::Tex3D && !ref.tex3dSlices.empty()) {
      resolveTextureRefs(ref.tex3dSlices, resolver, memo, resolverWithBase, stale, refresh); // Each slice.
      continue;
    }
    // Url, an ImageCubeMapTexture's single six-face image, or an
    // ImageTexture3D volume.
    if (ref.source != TextureRef::Source::Url &&
        ref.source != TextureRef::Source::Cube &&
        !(ref.source == TextureRef::Source::Tex3D && !ref.url.empty()))
      continue; // Inline/Movie/PixelTexture3D: skip.
    const auto usable = [&](const TexturePixelResult &result) {
      return result.ready() &&
             (ref.source != TextureRef::Source::Tex3D ||
              (result.pixels && detail_texture3d::isDecodedVolume(*result.pixels)));
    };
    // The selected URL starts the next attempt. An initial load still uses
    // the authored order, and a failed refresh tries the other entries.
    const std::string preferred = refresh
        ? refresh->currentTextureUrl(ref.sourceNode.lock().get())
        : std::string{};
    ref.resolvedUrl.clear();
    ref.refreshPending = false;
    const auto attempt = [&](const std::string &url) {
      const auto key = textureMemoKey(url, ref, static_cast<bool>(resolverWithBase));
      if (memo) {
        const auto hit = memo->find(key);
        if (hit != memo->end() && usable(hit->second)) {
          ref.resolvedUrl = url;
          return hit->second;
        }
      }
      auto result = resolverWithBase
          ? resolverWithBase(url, ref.baseUrl) : resolver(url);
      if (usable(result)) {
        ref.resolvedUrl = url;
        if (memo) memo->emplace(key, result);
        if (stale) stale->erase(key);
        return result;
      }
      return result.pending() ? result : TexturePixelResult::makeFailed();
    };
    TexturePixelResult result = TexturePixelResult::makeFailed();
    if (!preferred.empty() &&
        std::find(ref.url.begin(), ref.url.end(), preferred) != ref.url.end())
      result = attempt(preferred);
    if (result.failed()) {
      for (const std::string &url : ref.url) {
        if (url.empty() || url == preferred) continue;
        result = attempt(url);
        if (!result.failed()) break;
      }
    }
    if (stale && !result.ready()) {
      const auto keepStale = [&](const std::string &url) {
        const auto key = textureMemoKey(url, ref, static_cast<bool>(resolverWithBase));
        const auto old = stale->find(key);
        if (old == stale->end() || !usable(old->second)) return false;
        ref.refreshPending = result.pending();
        result = old->second;
        return true;
      };
      if (!preferred.empty()) {
        keepStale(preferred);
      } else if (!refresh) {
        // Callers supplying their own refresh cache have no node selection.
        for (const auto &url : ref.url)
          if (keepStale(url)) break;
      }
    }
    ref.resolvedPixels = std::move(result);
  }
}

// §33.4.6/§33.4.7: transform the column vector (s, t, r, 1).
// TextureTransform3D follows the numbered order in §33.4.6 and extends the
// §18.4.10 equation, Tc' = -C x S x R x C x T x Tc, to three dimensions.
// TextureTransformMatrix3D's field holds the translation in its fourth row
// (§5.3.11), so its transpose maps the column vector (s, t, r, 1).
SFMatrix4f texture3DMatrixOf(const x3d::nodes::X3DNode &tt) {
  SFMatrix4f m{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  const std::string t = tt.nodeTypeName();
  if (t == "TextureTransformMatrix3D") {
    const SFMatrix4f field = geombounds::getField<SFMatrix4f>(tt, "matrix", m);
    for (int i = 0; i < 4; ++i)
      for (int j = 0; j < 4; ++j) m.matrix[i][j] = field.matrix[j][i];
    return m;
  }
  if (t != "TextureTransform3D") return m;
  using M = std::array<std::array<double, 4>, 4>;
  auto ident = [] {
    M a{};
    for (int i = 0; i < 4; ++i) a[i][i] = 1.0;
    return a;
  };
  auto mul = [](const M &a, const M &b) {
    M c{};
    for (int i = 0; i < 4; ++i)
      for (int j = 0; j < 4; ++j)
        for (int k = 0; k < 4; ++k) c[i][j] += a[i][k] * b[k][j];
    return c;
  };
  auto translate = [&](SFVec3f v, double sign) {
    M a = ident();
    a[0][3] = sign * v.x;
    a[1][3] = sign * v.y;
    a[2][3] = sign * v.z;
    return a;
  };
  const SFVec3f c = geombounds::getField<SFVec3f>(tt, "center", {0, 0, 0});
  const SFVec3f s = geombounds::getField<SFVec3f>(tt, "scale", {1, 1, 1});
  const SFVec3f tr = geombounds::getField<SFVec3f>(tt, "translation", {0, 0, 0});
  const SFRotation r = geombounds::getField<SFRotation>(tt, "rotation", {0, 0, 1, 0});
  M S = ident();
  S[0][0] = s.x;
  S[1][1] = s.y;
  S[2][2] = s.z;
  M R = ident();
  double ax = r.x, ay = r.y, az = r.z;
  const double len = std::sqrt(ax * ax + ay * ay + az * az);
  if (len > 1e-12) {
    ax /= len;
    ay /= len;
    az /= len;
    const double cs = std::cos(r.angle), sn = std::sin(r.angle), k = 1.0 - cs;
    R[0] = {cs + ax * ax * k, ax * ay * k - az * sn, ax * az * k + ay * sn, 0};
    R[1] = {ay * ax * k + az * sn, cs + ay * ay * k, ay * az * k - ax * sn, 0};
    R[2] = {az * ax * k - ay * sn, az * ay * k + ax * sn, cs + az * az * k, 0};
  }
  const M out = mul(mul(mul(mul(translate(c, -1), S), R), translate(c, 1)), translate(tr, 1));
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j) m.matrix[i][j] = static_cast<float>(out[i][j]);
  return m;
}

// Select a named material transform (§12.2.4.2) or a positional Appearance
// stage (§18.4.5). A sole child acts like a standalone transform.
SFMatrix4f texture3DMatrixForAppearance(const X3DNode *appearance,
                                        int stage,
                                        std::string_view mapping) {
  const SFMatrix4f identity{{{1, 0, 0, 0}, {0, 1, 0, 0},
                            {0, 0, 1, 0}, {0, 0, 0, 1}}};
  const auto transforms = textureTransformNodes(appearance);
  const auto index = textureTransformIndex(transforms, mapping.empty() && stage != 0,
                                            stage, mapping);
  return index < transforms.size() && transforms[index]
             ? texture3DMatrixOf(*transforms[index]) : identity;
}

// Attach coordinate mapping, generators, and their transforms to material refs.
void enrichTextureRefs(
    std::vector<TextureRef> &refs,
    const x3d::nodes::X3DNode *geom,
    const x3d::nodes::X3DNode *appearance, bool pointSprite) {
  bool hasGen = false;
  const auto transforms = textureTransformNodes(appearance);
  for (std::size_t i = 0; i < refs.size(); ++i) {
    if (geom && !refs[i].texCoordMapping.empty()) {
      auto tc = geombounds::getNode(*geom, "texCoord");
      if (tc && dynamic_cast<const x3d::nodes::MultiTextureCoordinate *>(tc.get()) != nullptr) {
        auto sets = geombounds::getField<MFNode>(*tc, "texCoord", {});
        refs[i].channel = 0;
        for (std::size_t j = 0; j < sets.size(); ++j)
          if (sets[j] &&
              geombounds::getField<SFString>(*sets[j], "mapping", {}) ==
                  refs[i].texCoordMapping) {
            refs[i].channel = static_cast<int>(j);
            break;
          }
      }
    }
    // §33.4.6/§33.4.7 transform (s, t, r) for 3D textures and §34 cube maps.
    const auto enrich3DTransform = [&](TextureRef &texture, bool positional) {
      if (texture.source != TextureRef::Source::Tex3D &&
          texture.source != TextureRef::Source::Cube) return;
      texture.texture3DMatrix = positional
          ? texture3DMatrixForAppearance(appearance, std::max(0, texture.channel))
          : texture3DMatrixForAppearance(appearance, 0, texture.texCoordMapping);
    };
    enrich3DTransform(refs[i], refs[i].appearanceTexture);
    for (TextureRef &stage : refs[i].multiStages)
      enrich3DTransform(stage, refs[i].appearanceTexture);
    auto gen = texCoordGenOf(geom, &hasGen, refs[i].channel);
    if (hasGen || pointSprite) {
      refs[i].hasTexCoordGen = hasGen;
      refs[i].texCoordGen = gen;
      const auto index = textureTransformIndex(transforms, refs[i].appearanceTexture,
                                                refs[i].channel, refs[i].texCoordMapping);
      refs[i].generatedTransform = refs[i].source != TextureRef::Source::Tex3D &&
                                            index < transforms.size() && transforms[index]
          ? textureTransformParamsOfNode(*transforms[index]) : TextureTransform2DParams{};
    }
  }
}

} // namespace x3d::runtime::extract
