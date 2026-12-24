#include "PlMpegMovieDecoder.hpp"

#include "PlMpegMovie.hpp"

#include <map>
#include <memory>
#include <string>
#include <utility>

namespace x3d::runtime::io::plmpeg {

using namespace x3d::runtime::extract;

MovieDecoder makePlMpegMovieDecoder(AssetResolver resolver) {
  // Shared so that the returned std::function stays copyable. A null Movie is
  // a url that failed.
  auto movies = std::make_shared<std::map<std::string, std::unique_ptr<Movie>>>();
  return [movies, resolver = std::move(resolver)](const std::string &url, double seconds) {
    auto it = movies->find(url);
    if (it == movies->end()) {
      auto asset = resolver ? resolver(url, AssetKind::Movie) : AssetResult::makeFailed();
      if (asset.pending()) return FrameResult::makePending();
      it = movies->emplace(url, asset.ready() ? Movie::open(asset.bytes) : nullptr).first;
    }
    auto *movie = it->second.get();
    const auto *frame = movie ? movie->frame(seconds) : nullptr;
    return frame ? FrameResult::makeReady(*frame, movie->duration()) : FrameResult::makeFailed();
  };
}

} // namespace x3d::runtime::io::plmpeg
