// Base URLs that relative asset references in a scene resolve against.
#ifndef X3D_RUNTIME_EXTRACT_BASE_URLS_HPP
#define X3D_RUNTIME_EXTRACT_BASE_URLS_HPP

#include "RenderItem.hpp"
#include "X3DScene.hpp"

#include <cstdint>
#include <string>

namespace x3d::runtime::extract {

class BaseUrls {
public:
  explicit BaseUrls(std::string configured);

  /// The host's base, for nodes the scene records none for.
  const std::string &configured() const { return configured_; }

  /// The base recorded for `node` in Scene::nodeBaseUrls, else configured().
  /// That map is keyed by ownership, so a raw pointer needs a scan. The last
  /// answer is kept while `topologyRevision` holds, as base entries come and
  /// go with nodes. The reference is valid until the next call.
  const std::string &of(const X3DNode *node, const Scene &scene, std::uint64_t topologyRevision);

  /// Set the base of `ref` and its nested references. Reads the scene each
  /// time: Inline expansion can add entries after the extractor is built.
  void assign(TextureRef &ref, const Scene &scene) const;

private:
  std::string configured_;
  struct Lookup {
    const X3DNode *node = nullptr;
    std::uint64_t revision = 0;
    std::string base;
  };
  Lookup last_;
};

} // namespace x3d::runtime::extract

#endif
