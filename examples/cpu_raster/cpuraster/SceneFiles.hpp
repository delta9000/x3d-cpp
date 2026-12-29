// SceneFiles.hpp — the textures and shader files of a scene on disk. Local files
// stay inside the scene's directory. namespace x3d::cpuraster.
#ifndef X3D_CPURASTER_SCENE_FILES_HPP
#define X3D_CPURASTER_SCENE_FILES_HPP

#include "ProceduralTexture.hpp"
#include "SchemeRouter.hpp"
#include "io/file/FileResolver.hpp"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>

namespace x3d::cpuraster {

class SceneFiles {
public:
  using Schemes = std::map<std::string, ex::AssetResolver>;

  // `schemes` adds fetchers beside data: and file:. `missing` hears the url of
  // each texture that does not load, once; its surface draws without it.
  SceneFiles(const std::string &sceneDir, Schemes schemes,
             std::function<void(const std::string &)> missing)
      : file_(x3d::runtime::io::file::makeFileResourceResolver(sceneDir)),
        schemes_(std::move(schemes)), missing_(std::move(missing)) {}

  // Bytes of a url authored in a document in `base` (the scene's directory or
  // an Inline's below it).
  ex::AssetResolver fetchFrom(const std::string &base) const {
    const ex::AssetResolver file = [local = file_, base](const std::string &url, ex::AssetKind kind) {
      ex::ResourceRequest request;
      request.url = url;
      request.baseUrl = base;
      request.kind = kind;
      return local(request);
    };
    auto routes = schemes_;
    routes.emplace("data", ex::makeDataUrlResolver());
    routes.emplace("file", file);
    return ex::makeSchemeRouter(std::move(routes), file);
  }

  // Procedural images and stb-decoded files.
  ex::TexturePixelResult texture(const std::string &url, const std::string &base) {
    auto &resolver = textures_[base];
    if (!resolver) resolver = makeTextureResolver(base, fetchFrom(base));
    auto result = resolver(url);
    if (result.failed() && named_.insert(url).second) missing_(url);
    return result;
  }

private:
  ex::ResourceResolver file_;
  Schemes schemes_;
  std::function<void(const std::string &)> missing_;
  std::map<std::string, ex::TextureResolver> textures_;
  std::set<std::string> named_;
};

} // namespace x3d::cpuraster

#endif // X3D_CPURASTER_SCENE_FILES_HPP
