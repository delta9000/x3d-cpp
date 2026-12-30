#include "RenderItem.hpp"
#include "PackedMeshView.hpp"
#include "Vec3.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <functional>
#include <limits>

namespace x3d::runtime::extract {

bool PathKeyEqual::operator()(const PathKey &a, const PathKey &b) const {
  return a == b; // std::vector::operator== is element-wise, length-checked.
}

std::size_t PathKeyHash::operator()(const PathKey &p) const {
  std::size_t h = 1469598103934665603ull; // FNV-ish seed
  for (const X3DNode *n : p) {
    std::size_t x = std::hash<const X3DNode *>{}(n);
    h ^= x + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
  }
  return h;
}

std::size_t GeomIdHash::operator()(const GeomId &g) const {
  std::size_t h = std::hash<const X3DNode *>{}(g.node);
  h ^= static_cast<std::size_t>(g.contentVersion) + 0x9e3779b97f4a7c15ull +
       (h << 6) + (h >> 2);
  return h;
}

const MeshRef &emptyMeshRef() {
  static const MeshRef kEmpty = std::make_shared<const MeshData>();
  return kEmpty;
}

bool MaterialDesc::blended(bool vertexAlpha) const {
  return alphaMode == AlphaMode::Blend ||
         (alphaMode == AlphaMode::Auto &&
          (transparency > 0.0f || vertexAlpha || alphaTexture()));
}

bool MaterialDesc::alphaTexture() const {
  for (const TextureRef &t : textures)
    if ((t.slot == TextureRef::Slot::BaseColor || t.slot == TextureRef::Slot::Diffuse ||
         (t.slot == TextureRef::Slot::Emissive && model == MaterialModel::Unlit)) &&
        carriesAlpha(t))
      return true;
  return false;
}

bool MaterialDesc::carriesAlpha(const TextureRef &t) {
  using Src = TextureRef::Source;
  // Out-of-range samples of a CLAMP_TO_BOUNDARY axis take the border's alpha.
  const auto &sampler = t.extSampler;
  const bool translucentBorder =
      sampler.borderColor.a < 1.0f && (sampler.boundaryModeS == BoundaryMode::ClampToBoundary ||
                                       sampler.boundaryModeT == BoundaryMode::ClampToBoundary);
  // A MultiTexture mode can lower the alpha of an opaque stage (SUBTRACT), so
  // there the alpha channel alone decides.
  const bool channelDecides = t.multiStage || translucentBorder;
  switch (t.source) {
  case Src::Inline: {
    const int n = t.inlinePixels.numComponents;
    if (n != 2 && n != 4) return false;
    if (channelDecides) return true;
    const auto &data = t.inlinePixels.data;
    for (std::size_t i = n - 1; i < data.size(); i += n)
      if (data[i] != 255) return true;
    return false;
  }
  case Src::Multi:
    for (const TextureRef &stage : t.multiStages)
      if (carriesAlpha(stage)) return true;
    return false;
  case Src::Url:
  case Src::Rendered: {
    if (!t.resolvedPixels.ready() || !t.resolvedPixels.pixels) return false;
    const TexturePixels &p = *t.resolvedPixels.pixels;
    if (p.components == 1 || p.components == 3) return false;
    return (channelDecides && p.components != 0) || !p.allOpaque();
  }
  default:
    return false;
  }
}

MaterialDesc::MaterialDesc(const MaterialDesc &o)
    : model(o.model), emissive(o.emissive), normalScale(o.normalScale),
      transparency(o.transparency), alphaMode(o.alphaMode),
      alphaCutoff(o.alphaCutoff), doubleSided(o.doubleSided),
      phong(o.phong), physical(o.physical), textures(o.textures),
      backMaterial(o.backMaterial
                       ? std::make_unique<MaterialDesc>(*o.backMaterial)
                       : nullptr),
      backMaterialConstraintMet(o.backMaterialConstraintMet),
      line(o.line), point(o.point), fill(o.fill),
      acoustic(o.acoustic) {}

MaterialDesc &MaterialDesc::operator=(const MaterialDesc &o) {
  if (this != &o) {
    model = o.model; emissive = o.emissive; normalScale = o.normalScale;
    transparency = o.transparency; alphaMode = o.alphaMode;
    alphaCutoff = o.alphaCutoff; doubleSided = o.doubleSided;
    phong = o.phong; physical = o.physical; textures = o.textures;
    backMaterial = o.backMaterial
                       ? std::make_unique<MaterialDesc>(*o.backMaterial)
                       : nullptr;
    backMaterialConstraintMet = o.backMaterialConstraintMet;
    line = o.line;
    point = o.point;
    fill = o.fill;
    acoustic = o.acoustic;
  }
  return *this;
}

SFColorRGBA MaterialDesc::toRGBA() const {
  float a = 1.0f - transparency;
  switch (model) {
    case MaterialModel::Phong:
      return SFColorRGBA{phong.diffuse.r, phong.diffuse.g, phong.diffuse.b, a};
    case MaterialModel::Physical:
      return SFColorRGBA{physical.baseColor.r, physical.baseColor.g, physical.baseColor.b, a};
    case MaterialModel::Unlit:
      return SFColorRGBA{emissive.r, emissive.g, emissive.b, a};
  }
  return SFColorRGBA{0.8f, 0.8f, 0.8f, a};
}

SFColorRGBA MaterialDesc::unlitGeometryRGBA() const {
  const float a = 1.0f - transparency;
  return SFColorRGBA{emissive.r, emissive.g, emissive.b, a};
}

// A newly added TextureRef member must be added here too: this comparison is
// what lets a selection refresh publish a changed record as updatedMaterial.
bool TextureRef::operator==(const TextureRef &o) const {
  const bool sameSource = !sourceNode.owner_before(o.sourceNode) &&
                          !o.sourceNode.owner_before(sourceNode);
  return sameSource && slot == o.slot && source == o.source && url == o.url &&
         repeatS == o.repeatS && repeatT == o.repeatT && sampler == o.sampler &&
         inlinePixels == o.inlinePixels && channel == o.channel &&
         appearanceTexture == o.appearanceTexture && multiStage == o.multiStage &&
         multiMode == o.multiMode && multiSource == o.multiSource &&
         multiFunction == o.multiFunction && multiColor == o.multiColor &&
         multiAlpha == o.multiAlpha && multiStages == o.multiStages &&
         texCoordMapping == o.texCoordMapping && cubeFaces == o.cubeFaces &&
         generatedCube == o.generatedCube && rendered == o.rendered && repeatR == o.repeatR &&
         tex3d == o.tex3d && tex3dSlices == o.tex3dSlices &&
         texture3DMatrix == o.texture3DMatrix &&
         resolvedPixels.status == o.resolvedPixels.status &&
         resolvedPixels.pixels == o.resolvedPixels.pixels &&
         resolvedUrl == o.resolvedUrl && refreshPending == o.refreshPending && extSampler == o.extSampler && hasTexCoordGen == o.hasTexCoordGen &&
         texCoordGen == o.texCoordGen && generatedTransform == o.generatedTransform &&
         baseUrl == o.baseUrl && refreshGeneration == o.refreshGeneration && refresh == o.refresh;
}

// A newly added MaterialDesc member must be added here too (see TextureRef).
bool MaterialDesc::operator==(const MaterialDesc &o) const {
  const bool sameBack = backMaterial && o.backMaterial
                            ? *backMaterial == *o.backMaterial
                            : !backMaterial && !o.backMaterial;
  return sameBack && model == o.model && emissive == o.emissive &&
         normalScale == o.normalScale && transparency == o.transparency &&
         alphaMode == o.alphaMode && alphaCutoff == o.alphaCutoff &&
         doubleSided == o.doubleSided && phong == o.phong && physical == o.physical &&
         textures == o.textures &&
         backMaterialConstraintMet == o.backMaterialConstraintMet &&
         line == o.line && point == o.point &&
         fill == o.fill && acoustic == o.acoustic;
}

float positionalLightFalloff(const SFVec3f &fromLight, float radius,
                             const SFVec3f &attenuation, const SFVec3f *spotAxis,
                             float beamWidth, float cutOffAngle) {
  const float d = vec3::length(fromLight);
  if (d > radius) return 0.0f;
  const float denom = attenuation.x + attenuation.y * d + attenuation.z * d * d;
  float factor = 1.0f / std::max(denom, 1.0f);
  if (spotAxis && d > 0.0f) {
    const float cosAngle = vec3::dot(fromLight, vec3::normalize(*spotAxis)) / d;
    const float angle = std::acos(std::clamp(cosAngle, -1.0f, 1.0f));
    if (angle >= cutOffAngle) return 0.0f;
    if (angle > beamWidth && cutOffAngle > beamWidth)
      factor *= (angle - cutOffAngle) / (beamWidth - cutOffAngle);
  }
  return factor;
}

float fogInterpolant(bool exponential, float visibilityRange, float distance) {
  if (!(visibilityRange > 0.0f)) return 1.0f;
  if (!(distance < visibilityRange)) return 0.0f;
  const float left = visibilityRange - distance;
  return exponential ? std::exp(-distance / left) : left / visibilityRange;
}

float lightFalloff(const LightDesc &light, const SFVec3f &pointWorld) {
  if (light.type == LightDesc::Type::Directional) return 1.0f;
  const SFVec3f fromLight = light.worldToFalloff.transformDirection(
      vec3::sub(pointWorld, light.worldLocation));
  const SFVec3f axis = light.worldToFalloff.transformDirection(light.worldDirection);
  return positionalLightFalloff(fromLight, light.radius, light.attenuation,
                                light.type == LightDesc::Type::Spot ? &axis : nullptr,
                                light.beamWidth, light.cutOffAngle);
}

const std::vector<std::uint32_t> &LightFrame::lightsOf(std::size_t id) const {
  static const std::vector<std::uint32_t> none;
  return id < setOf.size() && setOf[id] != kNoSet ? sets[setOf[id]] : none;
}

void ProjectorDesc::updateProjection() {
  Mat4 p{};
  if (type == Type::Parallel) {
    const SFVec4f &e = parallelFieldOfView;
    const float w = e.z - e.x, h = e.w - e.y;
    p.m[0] = w != 0.0f ? 2.0f / w : 0.0f;
    p.m[5] = h != 0.0f ? 2.0f / h : 0.0f;
    p.m[12] = w != 0.0f ? -(e.z + e.x) / w : 0.0f;
    p.m[13] = h != 0.0f ? -(e.w + e.y) / h : 0.0f;
    p.m[10] = -1.0f;
    p.m[15] = 1.0f;
  } else {
    const float aspect = aspectRatio > 0.0f ? aspectRatio : 1.0f;
    const float half = std::tan(fieldOfView * 0.5f);
    // The shorter side spans fieldOfView: half-extents at unit distance.
    const float halfX = aspect >= 1.0f ? half * aspect : half;
    const float halfY = aspect >= 1.0f ? half : half / aspect;
    p.m[0] = 1.0f / halfX;
    p.m[5] = 1.0f / halfY;
    p.m[10] = -1.0f;
    p.m[11] = -1.0f;
  }
  projection = p;
}

bool ProjectorDesc::project(const SFVec3f &world, float &s, float &t) const {
  const SFVec3f e = view.transformPoint(world);
  const float d = -e.z;
  if (type == Type::Perspective ? d <= 0.0f : d < 0.0f) return false;
  if (nearDistance > 0.0f && d < nearDistance) return false;
  if (farDistance > 0.0f && d > farDistance) return false;
  const auto &m = projection.m;
  const float x = m[0] * e.x + m[4] * e.y + m[8] * e.z + m[12];
  const float y = m[1] * e.x + m[5] * e.y + m[9] * e.z + m[13];
  const float w = m[3] * e.x + m[7] * e.y + m[11] * e.z + m[15];
  if (w <= 0.0f || x < -w || x > w || y < -w || y > w) return false;
  s = x / w * 0.5f + 0.5f;
  t = y / w * 0.5f + 0.5f;
  return true;
}

ViewportFractions ViewportFractions::nested(const ViewportFractions &inner) const {
  if (empty()) return *this;
  const float w = right - left, h = top - bottom;
  return {left + w * inner.left, left + w * inner.right,
          bottom + h * inner.bottom, bottom + h * inner.top};
}

ViewportFractions ViewportFractions::fromClipBoundary(const std::vector<float> &cb) {
  auto at = [&](std::size_t i, float fallback) {
    const float v = i < cb.size() && std::isfinite(cb[i]) ? cb[i] : fallback;
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
  };
  return {at(0, 0.0f), at(1, 1.0f), at(2, 0.0f), at(3, 1.0f)};
}

ViewportRegion viewportRegion(const ViewportFractions &f, int surfaceWidth,
                              int surfaceHeight) {
  ViewportRegion r;
  if (surfaceWidth <= 0 || surfaceHeight <= 0 || f.empty()) return r;
  const auto edge = [](float fraction, int size) {
    return static_cast<int>(std::clamp(static_cast<double>(fraction), 0.0, 1.0) * size);
  };
  const int l = edge(f.left, surfaceWidth), rt = edge(f.right, surfaceWidth);
  const int b = edge(f.bottom, surfaceHeight), t = edge(f.top, surfaceHeight);
  r.x = l;
  r.y = b;
  r.width = rt > l ? rt - l : 0;
  r.height = t > b ? t - b : 0;
  r.aspect = r.height > 0 ? static_cast<float>(r.width) / static_cast<float>(r.height) : 1.0f;
  return r;
}

ViewportRegion clipRegion(const ViewportFractions &f, int surfaceWidth,
                          int surfaceHeight) {
  ViewportRegion r;
  if (surfaceWidth <= 0 || surfaceHeight <= 0 || f.empty()) return r;
  const auto edge = [](float fraction, int size) {
    return static_cast<int>(
        std::lround(std::clamp(static_cast<double>(fraction), 0.0, 1.0) * size));
  };
  const int l = edge(f.left, surfaceWidth), rt = edge(f.right, surfaceWidth);
  const int b = edge(f.bottom, surfaceHeight), t = edge(f.top, surfaceHeight);
  r.x = l;
  r.y = b;
  r.width = rt > l ? rt - l : 0;
  r.height = t > b ? t - b : 0;
  r.aspect = r.height > 0 ? static_cast<float>(r.width) / static_cast<float>(r.height) : 1.0f;
  return r;
}

ViewportRegion intersect(const ViewportRegion &a, const ViewportRegion &b) {
  ViewportRegion r;
  const int l = std::max(a.x, b.x), rt = std::min(a.x + a.width, b.x + b.width);
  const int bt = std::max(a.y, b.y), t = std::min(a.y + a.height, b.y + b.height);
  if (rt <= l || t <= bt) return r;
  r.x = l;
  r.y = bt;
  r.width = rt - l;
  r.height = t - bt;
  r.aspect = static_cast<float>(r.width) / static_cast<float>(r.height);
  return r;
}

bool CameraDesc::sameValue(const CameraDesc &o) const {
  return projection == o.projection && viewMatrix.m == o.viewMatrix.m && fieldOfView == o.fieldOfView &&
         nearPlane == o.nearPlane && farPlane == o.farPlane && farLimited == o.farLimited &&
         ortho == o.ortho && orthoFieldOfView == o.orthoFieldOfView;
}

std::array<float, 4> CameraDesc::orthoBounds() const {
  std::array<float, 4> bounds{-1, -1, 1, 1};
  std::copy_n(orthoFieldOfView.begin(), std::min(bounds.size(), orthoFieldOfView.size()), bounds.begin());
  return bounds;
}

OrthoExtents orthoExtents(const CameraDesc &camera, double aspect) {
  const auto f = camera.orthoBounds();
  const double left = f[0], bottom = f[1], right = f[2], top = f[3];
  if (!(right > left && top > bottom) ||
      !std::isfinite(right - left) || !std::isfinite(top - bottom))
    return {0, 0, std::max(1.0, aspect), std::max(1.0, 1.0 / aspect)};
  const double halfW = 0.5 * std::max(right - left, (top - bottom) * aspect);
  return {0.5 * (left + right), 0.5 * (bottom + top), halfW, halfW / aspect};
}

std::optional<Ray> HostProjection::ray(float x, float y, float *range) const {
  // Inverse homogeneous w is reciprocal clip w. The larger endpoint
  // is nearer even for reversed Z. Never divide the far point by zero.
  const auto &m = inverseClip.m;
  const auto at = [&](int row, double z) {
    return m[row]*double(x) + m[row+4]*double(y) + m[row+8]*z + m[row+12];
  };
  double near = depth == ClipDepth::ZeroToOne ? 0 : -1, far = 1;
  if (at(3, near) < at(3, far)) std::swap(near, far);
  if (m[11] == 0) {
    // Parallel projection has constant w. In a right-handed view the
    // bearing points opposite the cross product of wall right and up.
    const auto back = vec3::cross({m[0], m[1], m[2]}, {m[4], m[5], m[6]});
    if (vec3::dot(back, {m[8], m[9], m[10]}) > 0) std::swap(near, far);
  }
  const double w = at(3, near), fw = at(3, far);
  if (!(w > 0)) return {};
  const auto component = [&](int i) { return at(i, far) - at(i, near) / w * fw; };
  const double dx = component(0), dy = component(1), dz = component(2);
  const double length = std::hypot(dx, dy, dz);
  if (!(length > 0) || !std::isfinite(length)) return {};
  SFVec3f origin{float(at(0, near)/w), float(at(1, near)/w), float(at(2, near)/w)};
  if (!std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z)) return {};
  if (range) *range = fw > 0 ? float(length/fw) : std::numeric_limits<float>::infinity();
  return Ray{origin, {float(dx/length), float(dy/length), float(dz/length)}};
}

Ray cameraRay(const CameraDesc &camera, const ViewportRegion &region, float px,
              float py, float *hostRange) {
  const float w = region.width > 0 ? static_cast<float>(region.width) : 1.0f;
  const float h = region.height > 0 ? static_cast<float>(region.height) : 1.0f;
  const float nx = (px - static_cast<float>(region.x)) / w * 2.0f - 1.0f;
  const float ny = (py - static_cast<float>(region.y)) / h * 2.0f - 1.0f;
  if (const auto &p = camera.projection) {
    const float x = p->width ? 2 * (px - region.x) / p->width - 1 : nx;
    const float y = p->height ? 2 * (py - region.y) / p->height - 1 : ny;
    if (auto ray = p->ray(x, y, hostRange)) return *ray;
  }
  const float aspect = w / h;
  const Mat4 camToWorld = camera.viewMatrix.inverse();
  Ray ray;
  if (camera.ortho) {
    const auto e = orthoExtents(camera, aspect);
    ray.origin = camToWorld.transformPoint({static_cast<float>(e.centerX + nx * e.halfWidth),
                                           static_cast<float>(e.centerY + ny * e.halfHeight), 0});
    ray.direction = camToWorld.transformDirection(SFVec3f{0.0f, 0.0f, -1.0f});
    return ray;
  }
  const float tanHalf = std::tan(camera.fieldOfView * 0.5f);
  const float tanH = aspect >= 1.0f ? tanHalf * aspect : tanHalf;
  const float tanV = aspect >= 1.0f ? tanHalf : tanHalf / aspect;
  ray.origin = camToWorld.transformPoint(SFVec3f{0.0f, 0.0f, 0.0f});
  SFVec3f d = camToWorld.transformDirection(SFVec3f{nx * tanH, ny * tanV, -1.0f});
  const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
  if (len > 0.0f) d = SFVec3f{d.x / len, d.y / len, d.z / len};
  ray.direction = d;
  return ray;
}

std::optional<PointerRay> pointerRay(const CameraDesc &camera, const ViewportRegion &region,
                                     float px, float py) {
  float range = 0;
  Ray ray = cameraRay(camera, region, px, py, &range);
  // Host bearings already start on their near plane, which may be oblique to
  // the Viewpoint. Viewpoint bearings start at the eye.
  if (range != 0) return PointerRay{ray, range};
  const auto dir = ray.direction;
  const float depth = -camera.viewMatrix.transformDirection(dir).z;
  if (!(depth > 0)) return std::nullopt;
  ray.origin = ray.pointAt(camera.nearPlane / depth);
  range = (camera.farPlane - camera.nearPlane) * (std::hypot(dir.x, dir.y, dir.z) / depth);
  return PointerRay{ray, range};
}

std::size_t texcoordSetCount(const MeshData &m) {
  const std::size_t n = m.positions.size();
  if (m.texcoordSets.empty())
    return !m.isGlyphMesh && m.texcoords.size() == n && n ? 1 : 0;
  return static_cast<std::size_t>(std::count_if(m.texcoordSets.begin(), m.texcoordSets.end(),
                                                [n](const auto &set) { return set.size() == n; }));
}

std::size_t texcoordSetCount(const PackedMesh &m) {
  if (!m.has(VertexAttrib::TexCoord0)) return 0;
  return m.has(VertexAttrib::TexCoord1) ? 2 : 1;
}

MeshData unpackMesh(const PackedMesh &packed) {
  MeshData out;
  const PackedMeshView view(packed);
  if (!view.valid()) return out;
  const std::size_t n = packed.vertex_count;
  const auto read = [n](auto &dest, auto at) {
    dest.reserve(n);
    for (std::size_t i = 0; i < n; ++i) dest.push_back(*at(i));
  };
  read(out.positions, [&](std::size_t i) { return view.position(i); });
  if ((out.hasNormals = packed.has(VertexAttrib::Normal)))
    read(out.normals, [&](std::size_t i) { return view.normal(i); });
  if ((out.hasTangents = packed.has(VertexAttrib::Tangent)))
    read(out.tangents, [&](std::size_t i) { return view.tangent(i); });
  const std::size_t sets = texcoordSetCount(packed);
  out.texcoordSets.resize(sets);
  for (std::size_t set = 0; set < sets; ++set)
    read(out.texcoordSets[set], [&](std::size_t i) { return view.texcoord(set, i); });
  if (sets) out.texcoords = out.texcoordSets.front();
  if ((out.hasColors = packed.has(VertexAttrib::Color))) {
    read(out.colors, [&](std::size_t i) { return view.color(i); });
    out.colorsHaveAlpha =
        packed.attribute_views[static_cast<std::size_t>(VertexAttrib::Color)]
            .components_per_vertex == 4;
  }
  // Non-indexed slabs get the trivial run MeshData always carries.
  const std::size_t count = packed.is_indexed() ? packed.index_count : n;
  out.indices.reserve(count);
  for (std::size_t i = 0; i < count; ++i) out.indices.push_back(*view.index(i));
  out.topology = packed.topology;
  out.ccw = packed.ccw;
  out.solid = packed.solid;
  return out;
}

namespace {
void clampChannel(TextureRef &ref, int last) {
  ref.channel = std::min(ref.channel, last);
  for (auto &stage : ref.multiStages) clampChannel(stage, last);
  for (auto &face : ref.cubeFaces) clampChannel(face, last);
  for (auto &slice : ref.tex3dSlices) clampChannel(slice, last);
}
} // namespace

void clampTextureChannels(MaterialDesc &material, std::size_t sets) {
  const int last = sets ? static_cast<int>(std::min<std::size_t>(sets - 1, INT_MAX)) : 0;
  for (auto &ref : material.textures) clampChannel(ref, last);
  if (material.backMaterial) clampTextureChannels(*material.backMaterial, sets);
}

std::optional<X3DFieldType> uniformFieldType(X3DFieldType type) {
  using T = X3DFieldType;
  switch (type) {
  case T::SFFloat: case T::SFDouble: case T::SFTime: return T::SFFloat;
  case T::MFFloat: case T::MFDouble: case T::MFTime: return T::MFFloat;
  case T::SFInt32: return T::SFInt32;
  case T::MFInt32: case T::SFImage: case T::MFImage: return T::MFInt32;
  case T::SFBool: return T::SFBool;
  case T::MFBool: return T::MFBool;
  case T::SFString: return T::SFString;
  case T::SFVec2f: case T::SFVec2d: return T::SFVec2f;
  case T::MFVec2f: case T::MFVec2d: return T::MFVec2f;
  case T::SFVec3f: case T::SFVec3d: return T::SFVec3f;
  case T::MFVec3f: case T::MFVec3d: return T::MFVec3f;
  case T::SFVec4f: case T::SFVec4d: case T::SFRotation: case T::SFQuaternion: return T::SFVec4f;
  case T::MFVec4f: case T::MFVec4d: case T::MFRotation: case T::MFQuaternion: return T::MFVec4f;
  case T::SFColor: return T::SFColor;
  case T::MFColor: return T::MFColor;
  case T::SFColorRGBA: return T::SFColorRGBA;
  case T::MFColorRGBA: return T::MFColorRGBA;
  case T::SFMatrix3f: case T::SFMatrix3d: return T::SFMatrix3f;
  case T::MFMatrix3f: case T::MFMatrix3d: return T::MFMatrix3f;
  case T::SFMatrix4f: case T::SFMatrix4d: return T::SFMatrix4f;
  case T::MFMatrix4f: case T::MFMatrix4d: return T::MFMatrix4f;
  default: return std::nullopt;
  }
}

bool BackgroundDesc::authoredFace(const TextureRef &r) {
  if (r.source == TextureRef::Source::Multi) {
    for (const auto &stage : r.multiStages)
      if (!stage.url.empty() || stage.source == TextureRef::Source::Inline ||
          !stage.cubeFaces.empty()) return true;
  }
  return !r.url.empty() || r.source == TextureRef::Source::Inline ||
         !r.cubeFaces.empty();
}

bool BackgroundDesc::hasPanorama() const {
  return authoredFace(front) || authoredFace(back) || authoredFace(left) ||
         authoredFace(right) || authoredFace(top) || authoredFace(bottom);
}

bool BackgroundDesc::sameValue(const BackgroundDesc &o) const {
  return node == o.node && orientation.m == o.orientation.m &&
         skyColor == o.skyColor && skyAngle == o.skyAngle &&
         groundColor == o.groundColor && groundAngle == o.groundAngle &&
         transparency == o.transparency && front == o.front && back == o.back &&
         left == o.left && right == o.right && top == o.top && bottom == o.bottom;
}

bool FogDesc::sameValue(const FogDesc &o) const {
  return color == o.color && fogType == o.fogType && visibilityRange == o.visibilityRange &&
         worldToFogDistance == o.worldToFogDistance;
}

} // namespace x3d::runtime::extract
