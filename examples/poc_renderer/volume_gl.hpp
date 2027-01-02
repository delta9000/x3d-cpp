// volume_gl.hpp — flattens an SDK VolumeDesc (runtime/extract/Volume.hpp)
// into the uniform arrays of shaders/volume.frag: style entries, chains (a
// range of entries per VolumeData / iso-surface style / segment), iso values
// and segment enables. A ComposedVolumeStyle's children are flattened in place;
// a BlendedVolumeStyle's second-data style is its own range, named by the
// Blended entry. A Blended that is the first style of a VolumeData or a segment
// follows a default OpacityMap (§41.4.1).
#ifndef X3D_POC_VOLUME_GL_HPP
#define X3D_POC_VOLUME_GL_HPP

#include "Volume.hpp"

#include <array>
#include <vector>

namespace x3d::poc {

struct VolumeGl {
  static constexpr int kMaxTextures = 12, kMaxStyles = 24, kMaxChains = 8;
  struct Entry {
    int kind = 10; // volume.frag kinds; 10 = default OpacityMap
    std::array<float, 4> p0{}, p1{}, p2{}, p3{};
    std::array<int, 4> tex{-1, -1, -1, -1}; // surfaceNormals, A, B, C
    // enabled, second-data style (0 none, 1 on, 2 disabled), its start and count
    std::array<int, 4> range{1, 0, 0, 0};
  };
  std::vector<Entry> entries;
  std::vector<std::array<int, 2>> chains; // start, count (0 = default, -1 = draws nothing)
  std::vector<float> iso;
  std::vector<int> isoChain;
  std::array<int, kMaxChains> segmentEnabled{1, 1, 1, 1, 1, 1, 1, 1};
  bool truncated = false; // more styles, chains or textures than the shader takes
};

namespace volume_gl_detail {

using runtime::extract::VolumeStyle;

inline int texIndex(int i, VolumeGl &out) {
  if (i >= VolumeGl::kMaxTextures) {
    out.truncated = true;
    return -1;
  }
  return i;
}

inline std::array<float, 4> rgba(const x3d::core::SFColorRGBA &c) { return {c.r, c.g, c.b, c.a}; }

inline VolumeGl::Entry entryOf(const VolumeStyle &s, VolumeGl &out) {
  VolumeGl::Entry e;
  using K = VolumeStyle::Kind;
  e.range[0] = s.enabled ? 1 : 0;
  e.tex[0] = texIndex(s.surfaceNormals, out);
  switch (s.kind) {
  case K::OpacityMap:
    e.kind = s.node ? 0 : 10;
    e.tex[1] = texIndex(s.transferFunction, out);
    break;
  case K::BoundaryEnhancement:
    e.kind = 1;
    e.p0 = {s.retainedOpacity, s.boundaryOpacity, s.opacityFactor, 0};
    break;
  case K::Cartoon:
    e.kind = 2;
    e.p0 = rgba(s.orthogonalColor);
    e.p1 = rgba(s.parallelColor);
    e.p2 = {static_cast<float>(s.colorSteps), 0, 0, 0};
    break;
  case K::Composed: break; // flattened by the caller
  case K::EdgeEnhancement:
    e.kind = 4;
    e.p0 = rgba(s.edgeColor);
    e.p1 = {s.gradientThreshold, 0, 0, 0};
    break;
  case K::Projection:
    e.kind = 5;
    e.p0 = {static_cast<float>(s.projectionType), s.intensityThreshold, 0, 0};
    break;
  case K::SilhouetteEnhancement:
    e.kind = 6;
    e.p0 = {s.silhouetteBoundaryOpacity, s.silhouetteRetainedOpacity, s.silhouetteSharpness, 0};
    break;
  case K::Shaded: {
    e.kind = 7;
    e.p0 = {s.lighting ? 1.0f : 0.0f, s.shadows ? 1.0f : 0.0f, s.material ? 1.0f : 0.0f, 0};
    if (s.material) {
      const auto &m = *s.material;
      e.p1 = {m.diffuseColor.r, m.diffuseColor.g, m.diffuseColor.b, m.emissiveColor.r};
      e.p2 = {m.specularColor.r, m.specularColor.g, m.specularColor.b, m.emissiveColor.g};
      e.p3 = {m.ambientIntensity, m.transparency, m.shininess, m.emissiveColor.b};
    }
    break;
  }
  case K::ToneMapped:
    e.kind = 8;
    e.p0 = rgba(s.coolColor);
    e.p1 = rgba(s.warmColor);
    break;
  case K::Blended:
    e.kind = 9;
    e.p0 = {s.weightConstant1, s.weightConstant2, static_cast<float>(s.weightFunction1),
            static_cast<float>(s.weightFunction2)};
    e.tex[1] = texIndex(s.voxels, out);
    e.tex[2] = texIndex(s.weightTransferFunction1, out);
    e.tex[3] = texIndex(s.weightTransferFunction2, out);
    break;
  }
  return e;
}

// Append `s` (a Composed's children in place) to `list`.
inline void flatten(const VolumeStyle &s, std::vector<const VolumeStyle *> &list) {
  if (s.kind == VolumeStyle::Kind::Composed) {
    if (s.enabled)
      for (const VolumeStyle &c : s.styles) flatten(c, list);
    return;
  }
  list.push_back(&s);
}

// `own`: the chain starts from the volume's own voxels, not an iso-surface.
inline bool pushChain(const VolumeStyle *root, bool own, VolumeGl &out) {
  if (static_cast<int>(out.chains.size()) >= VolumeGl::kMaxChains) {
    out.truncated = true;
    return false;
  }
  if (root && !root->enabled) { // §41.3.3: what it renders is not drawn
    out.chains.push_back({0, -1});
    return true;
  }
  std::vector<const VolumeStyle *> list;
  if (root) flatten(*root, list);
  const int start = static_cast<int>(out.entries.size());
  std::vector<std::pair<std::size_t, const VolumeStyle *>> blends;
  for (const VolumeStyle *s : list) {
    const bool blended = s->kind == VolumeStyle::Kind::Blended;
    const bool applies = s->enabled && s->kind != VolumeStyle::Kind::Projection &&
                         !(blended && s->voxels < 0);
    const int needed = own && applies && blended ? 2 : 1;
    if (static_cast<int>(out.entries.size()) + needed > VolumeGl::kMaxStyles) {
      out.truncated = true;
      break;
    }
    if (needed == 2) out.entries.emplace_back(); // the default OpacityMap
    if (applies) own = false;
    out.entries.push_back(entryOf(*s, out));
    if (s->kind == VolumeStyle::Kind::Blended && !s->styles.empty())
      blends.emplace_back(out.entries.size() - 1, &s->styles.front());
  }
  const int count = static_cast<int>(out.entries.size()) - start;
  out.chains.push_back({start, count});
  // Blended second-data styles go after the chain, nested Blended dropped.
  for (const auto &[index, sub] : blends) {
    out.entries[index].range[1] = sub->enabled ? 1 : 2;
    if (!sub->enabled) continue;
    std::vector<const VolumeStyle *> subList;
    flatten(*sub, subList);
    const int subStart = static_cast<int>(out.entries.size());
    for (const VolumeStyle *s : subList) {
      if (s->kind == VolumeStyle::Kind::Blended) {
        out.truncated = true;
        continue;
      }
      if (static_cast<int>(out.entries.size()) >= VolumeGl::kMaxStyles) {
        out.truncated = true;
        break;
      }
      out.entries.push_back(entryOf(*s, out));
    }
    out.entries[index].range[2] = subStart;
    out.entries[index].range[3] = static_cast<int>(out.entries.size()) - subStart;
  }
  return true;
}

} // namespace volume_gl_detail

inline VolumeGl flattenVolume(const runtime::extract::VolumeDesc &d) {
  using runtime::extract::VolumeDesc;
  VolumeGl out;
  if (static_cast<int>(d.textures.size()) > VolumeGl::kMaxTextures) out.truncated = true;
  switch (d.kind) {
  case VolumeDesc::Kind::Volume: {
    const auto &s = d.styles.front();
    volume_gl_detail::pushChain(s.enabled && s.node ? &s : nullptr, true, out);
    break;
  }
  case VolumeDesc::Kind::IsoSurface:
    for (const auto &s : d.styles) volume_gl_detail::pushChain(&s, false, out);
    for (float v : d.isoValues()) {
      if (static_cast<int>(out.iso.size()) >= VolumeGl::kMaxChains) {
        out.truncated = true;
        break;
      }
      out.iso.push_back(v);
      const auto *style = d.isoStyleFor(v);
      out.isoChain.push_back(style ? static_cast<int>(style - d.styles.data()) : -1);
      if (out.isoChain.back() >= static_cast<int>(out.chains.size())) out.isoChain.back() = -1;
    }
    break;
  case VolumeDesc::Kind::Segmented:
    for (const auto &s : d.styles)
      volume_gl_detail::pushChain(s.node ? &s : nullptr, true, out);
    for (int i = 0; i < VolumeGl::kMaxChains; ++i) out.segmentEnabled[i] = d.segmentOn(i) ? 1 : 0;
    break;
  }
  return out;
}

} // namespace x3d::poc

#endif // X3D_POC_VOLUME_GL_HPP
