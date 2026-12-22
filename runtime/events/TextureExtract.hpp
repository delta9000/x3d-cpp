// Extract §18 texture transforms, sampler descriptors and coordinate generators.
// Authored TextureCoordinate values take precedence over default projections;
// TextureTransform is baked into mesh UVs.
#ifndef X3D_RUNTIME_EXTRACT_TEXTURE_EXTRACT_HPP
#define X3D_RUNTIME_EXTRACT_TEXTURE_EXTRACT_HPP

#include "RenderItem.hpp"
#include "TextureResolver.hpp"
#include "TextureTransform2D.hpp"
#include "x3d/core/X3Dtypes.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace x3d::runtime { class UrlRefreshSystem; }

namespace x3d::runtime::extract {

namespace matsys {

namespace material_detail {
// Texture containers (cube faces, MultiTexture stages, 3D slices) nest only a
// few levels in valid content. A DEF/USE cycle or a shared-subtree fan-out must
// not recurse without bound, so one refOf() call stops descending past
// kMaxTextureNesting levels or kMaxTextureRefs resolved nodes; the refs beyond
// either limit come back empty.
inline constexpr int kMaxTextureNesting = 8;
inline constexpr int kMaxTextureRefs = 4096;
} // namespace material_detail

SamplerParams samplerOf(const std::shared_ptr<X3DNode> &texNode);
bool disabledVolumeTexture(const X3DNode &node);

// Texture bindings shared by materials, shaders, lights, backgrounds and volumes.
TextureRef refOf(const std::shared_ptr<X3DNode> &texNode, TextureRef::Slot slot);

} // namespace matsys

std::vector<TextureTransform2DParams> textureTransformParamsListOf(const X3DNode *appearance);
void applyTextureTransformsToMesh(MeshData &mesh, const std::vector<TextureTransform2DParams> &params);

// Each row identifies the authored coordinate set and its transform. The
// first rows retain positional channels; a named material slot can reuse one
// or select an additional row when its coordinate and transform differ.
struct TextureCoordinateBake {
  std::size_t source;
  TextureTransform2DParams transform;
};

std::vector<TextureCoordinateBake> planTextureCoordinateBake(
    const MeshData &mesh, MaterialDesc &material, const X3DNode *appearance);
void bakeTextureCoordinates(MeshData &mesh, const std::vector<TextureCoordinateBake> &plan);

Texture3DDesc pixelTexture3DDesc(const std::vector<int> &image);
ExtendedSamplerParams extendedSamplerOf(const std::shared_ptr<X3DNode> &texNode);
TexCoordGenDesc texCoordGenOf(const X3DNode *geom, bool *has, int channel = 0);

std::string textureMemoKey(const std::string &url, const TextureRef &ref, bool withBase);

// Only ready pixels are memoized. During refresh, stale pixels remain usable
// until the resolver supplies their replacement.
void resolveTextureRefs(
    std::vector<TextureRef> &refs, const TextureResolver &resolver,
    std::unordered_map<std::string, TexturePixelResult> *memo = nullptr,
    const TextureResolverWithBase &resolverWithBase = {},
    std::unordered_map<std::string, TexturePixelResult> *stale = nullptr,
    const UrlRefreshSystem *refresh = nullptr);

x3d::core::SFMatrix4f texture3DMatrixOf(const X3DNode &tt);
x3d::core::SFMatrix4f texture3DMatrixForAppearance(const X3DNode *appearance, int stage,
                                                 std::string_view mapping = {});
void enrichTextureRefs(std::vector<TextureRef> &refs, const X3DNode *geom,
                       const X3DNode *appearance = nullptr, bool pointSprite = false);

} // namespace x3d::runtime::extract
#endif // X3D_RUNTIME_EXTRACT_TEXTURE_EXTRACT_HPP
