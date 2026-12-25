#include "scene_run_media.hpp"

#include "scene_run_detail.hpp"

#include "DdsDecode.hpp"
#include "MediaTimeSystem.hpp"
#include "TextureOutputs.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace x3d::scene_run {
namespace extract = x3d::runtime::extract;

extract::AssetResolver ScenarioMedia::assets() {
  return [self = shared_from_this()](const std::string &url, extract::AssetKind kind) {
    self->fetched_.push_back(url);
    return self->files_(url, kind);
  };
}

extract::TextureResolver ScenarioMedia::textures() {
  return [self = shared_from_this()](const std::string &url) {
    self->fetched_.push_back(url);
    const auto file = self->files_(url, extract::AssetKind::Texture);
    if (file.ready())
      if (auto pixels = x3d::runtime::io::dds::decodeDds(file.bytes.data(), file.bytes.size()))
        return extract::TexturePixelResult::makeReady(std::move(*pixels));
    return extract::TexturePixelResult::makeFailed();
  };
}

x3d::runtime::InlineResolver ScenarioMedia::inlines(x3d::runtime::InlineResolver resolver) {
  return [self = shared_from_this(), resolver = std::move(resolver)](
             const std::vector<std::string> &urls, const std::string &baseUrl) {
    self->fetched_.insert(self->fetched_.end(), urls.begin(), urls.end());
    return resolver(urls, baseUrl);
  };
}

void ScenarioMedia::openMovies(x3d::sdk::RuntimeSession &session, x3d::runtime::SoundSystem *sound) {
  auto &context = session.context();
  std::map<const x3d::runtime::X3DNode *, Opened> now;
  for (const auto &movie : session.extractor().movies()) {
    Opened wanted{movie.urls, movie.refreshGeneration};
    const auto before = movies_.find(movie.node);
    if (before == movies_.end() || before->second != wanted) {
      for (const auto &url : movie.urls) {
        fetched_.push_back(url);
        const auto file = files_(url, extract::AssetKind::Movie);
        std::istringstream text(std::string(file.bytes.begin(), file.bytes.end()));
        std::string word;
        double seconds = 0;
        extract::TextureLoadInfo info;
        float level = 0;
        if (!(text >> word >> seconds >> info.width >> info.height >> info.colorDepth >> level) || word != "movie")
          continue;
        extract::reportTextureLoaded(context, *movie.node, info);
        extract::reportMovieHasSound(context, *movie.node, level != 0);
        x3d::runtime::reportMovieDuration(context, *movie.node, seconds);
        if (sound) {
          constexpr float rate = 8000;
          x3d::runtime::PcmTrack track;
          if (level != 0)
            track = {1, rate, static_cast<std::size_t>(std::lround(seconds * rate)),
                     [level](std::size_t, std::size_t count, float *out) { std::fill_n(out, count, level); }};
          sound->setMovieTrack(*movie.node, std::move(track));
        }
        break;
      }
    }
    now.emplace(movie.node, std::move(wanted));
  }
  movies_ = std::move(now);
}

std::string ScenarioMedia::takeFetched() {
  std::string out;
  for (const auto &url : std::exchange(fetched_, {})) out += (out.empty() ? "" : ", ") + detail::jstr(url);
  return "[" + out + "]";
}

x3d::runtime::AudioInputCallback openConstantInput(const x3d::runtime::AudioStreamRequest &request) {
  std::vector<std::string> ids{request.mediaDeviceID};
  if (request.kind == x3d::runtime::AudioStreamRequest::Kind::Stream) ids = request.streamIdentifier;
  for (const auto &id : ids) {
    std::istringstream text(id);
    std::vector<float> levels;
    for (float level; text >> level;) levels.push_back(level);
    if (levels.empty() || !text.eof() || levels.size() > 32) continue;
    return [levels](int frames, float, std::vector<float> &out) {
      out.clear();
      for (int i = 0; i < frames; ++i) out.insert(out.end(), levels.begin(), levels.end());
      return static_cast<int>(levels.size());
    };
  }
  return nullptr;
}

} // namespace x3d::scene_run
