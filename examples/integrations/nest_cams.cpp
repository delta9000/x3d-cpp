// An ornithology blind retries stereo monitoring after a camera misses the
// sync deadline. Each host token stands for a decoded first frame.
#include "x3d/sdk.hpp"
#include <iostream>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto feeds = R"(<X3D profile="Full" version="4.0"><Scene>
    <LoadSensor DEF="Pair" timeOut="2">
      <MovieTexture DEF="Left" containerField="children" url='"west"'/>
      <MovieTexture USE="Left" containerField="children"/>
      <MovieTexture DEF="Right" containerField="children" url='"east"'/>
    </LoadSensor>
  </Scene></X3D>)";
  int polls = 0;
  bool available = false;
  sdk::SessionOptions opts;
  opts.assetResolver = [&](const std::string &url, sdk::AssetKind kind) {
    if (kind != sdk::AssetKind::Movie)
      return sdk::AssetResult::makeFailed();
    if (url == "west")
      return sdk::AssetResult::makeReady({1});
    if (url != "east")
      return sdk::AssetResult::makeFailed();
    ++polls;
    return available ? sdk::AssetResult::makeReady({2})
                     : sdk::AssetResult::makePending();
  };
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(feeds, sdk::Encoding::XML), std::move(opts));
  auto *pair = s->scene().defs.at("Pair").get();
  auto active = [&] { return sdk::readField<bool>(*pair, "isActive").value(); };
  s->tick(0);
  s->tick(2);
  const auto fraction = sdk::readField<float>(*pair, "progress").value();
  if (!active() || fraction != .5f)
    return 1;
  s->tick(2.25);
  if (active() || polls != 3)
    return 1;
  available = true;
  s->tick(3);
  if (polls != 3 || sdk::readField<bool>(*pair, "isLoaded") != false)
    return 1;
  for (bool enabled : {false, true}) {
    if (s->context().writeField(pair, "enabled", enabled) !=
        sdk::FieldWriteResult::Ok)
      return 1;
    s->tick(enabled ? 4. : 3.5);
  }
  const auto ready = sdk::readField<double>(*pair, "loadTime").value();
  std::cout << 100 * fraction << "% at deadline, stereo pair ready at " << ready
            << " s after " << polls << " east polls\n";
  return !active() && sdk::readField<bool>(*pair, "isLoaded") == true &&
                 ready == 4 && polls == 4
             ? 0
             : 1;
}
