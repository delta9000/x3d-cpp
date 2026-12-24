// The streaming controller with a hostile host: the input is a script byte
// string and a list of files. Any answer can be any file, pending, failed or
// redirected, in any order across ticks.
#include "x3d/tiles.hpp"
#include "ImportInlineResolver.hpp"
#include "X3DDocument.hpp"

#include <algorithm>
#include <charconv>
#include <stdexcept>
#include <string_view>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  using namespace x3d::tiles;
  using x3d::runtime::extract::AssetResult;
  constexpr std::string_view separator = "\n=file=\n"; // between script, root and the other files
  std::string_view input(reinterpret_cast<const char *>(data),size);
  std::vector<std::string_view> files;
  for (;;) {
    const auto end = input.find(separator);
    files.push_back(input.substr(0,end));
    if (end==input.npos) break;
    input.remove_prefix(end+separator.size());
  }
  if (files.size()<2) return 0;
  const auto script = files[0];
  std::size_t at = 0;
  const auto next = [&]() -> unsigned {
    return at<script.size() ? static_cast<std::uint8_t>(script[at++]) : 0;
  };

  Limits limits;
  limits.jsonBytes = 128*1024;
  limits.contentBytes = 1024*1024;
  limits.residentBytes = 4u << 20;
  limits.points = limits.instances = 4096;
  limits.tiles = limits.children = 512;
  limits.metadataValues = 8192;
  limits.subtreeBits = 1u << 16;
  const unsigned options = next();
  if (options & 1) limits.residentBytes = 64*1024; // cache pressure
  if (options & 2) limits.inFlightRequests = 1;

  // The first number in a url's last segment names its file: "3.json", "dir/3.b3dm".
  const auto assets = [&](const std::string &url, x3d::runtime::extract::AssetKind) {
    const auto action = next();
    if (action>=248) throw std::runtime_error("host failure");
    if (action>=232) return AssetResult::makeFailed();
    if (action>=192) return AssetResult::makePending();
    std::size_t index = 0;
    const auto digit = url.find_first_of("0123456789",url.rfind('/')+1);
    if (digit!=url.npos) std::from_chars(url.data()+digit,url.data()+url.size(),index);
    const auto file = files[1+index%(files.size()-1)];
    std::string redirect;
    if (action>=176) redirect = "https://other.test/a/"+std::to_string(action%files.size())+".json";
    return AssetResult::makeReady({file.begin(),file.end()},std::move(redirect));
  };
  x3d::runtime::InlineResolver models;
  if (options & 4) models = x3d::runtime::importer::assetResolversWithGltf(assets).inlineScene;
  else models = [&](const std::vector<std::string> &, const std::string &) -> std::shared_ptr<x3d::runtime::Scene> {
    const auto action = next();
    if (action>=224) throw x3d::runtime::InlinePendingError("model");
    if (action>=208) return nullptr;
    return std::make_shared<x3d::runtime::Scene>();
  };

  try {
    (void)frameOf({reinterpret_cast<const std::uint8_t *>(files[1].data()),files[1].size()},limits);
  } catch (const std::runtime_error &) {}
  try {
    x3d::runtime::geo::OriginFrame origin;
    if (options & 8) origin.origin = {6378137,0,0};
    Tileset set({reinterpret_cast<const std::uint8_t *>(files[1].data()),files[1].size()},
                "https://host.test/0.json",assets,models,limits,origin);
    std::vector<Selection> kept; // selections outlive later ticks
    for (int tick=0; tick<12; ++tick) {
      std::vector<View> views(next()%16==15 ? 0 : 1+next()%2);
      for (auto &v : views) {
        const double scale = next()%4==3 ? 1e7 : 1;
        v.eye = {(double(next())-128)*scale,(double(next())-128)*scale,(double(next())-128)*scale};
        if (next()%4==3) v.worldToClip.emplace().m = {1,0,0,0, 0,1,0,0, 0,0,-1,-1, 0,0,-0.2f,0};
      }
      try {
        kept.push_back(set.tick(views,next()%32));
        for (const auto &content : kept.back().contents) placedDocumentOf(*content);
      } catch (const std::runtime_error &) {}
      if (kept.size()>2) kept.erase(kept.begin());
    }
  } catch (const std::runtime_error &) {
    // Malformed or unsupported root document.
  }
  return 0;
}
