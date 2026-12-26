// A freight dispatcher can allocate only sidings whose track modules have
// loaded. A long siding arrives late. A missing spur must never add capacity.
#include "AssetDocumentResolvers.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
namespace {
constexpr auto yard = R"(<X3D version="4.0" profile="Immersive"><Scene>
  <Transform translation="0 0 -5"><Inline url='"east.x3d"'/></Transform>
  <Transform translation="0 0 5"><Inline url='"west.x3d"'/></Transform>
  <Inline DEF="Spur" url='"spur.x3d"'/>
</Scene></X3D>)";

std::string siding(int metres) {
  return R"(<X3D version="4.0" profile="Interchange"><Scene>
    <Shape><Box size=")" +
         std::to_string(metres) + R"( 0.2 2"/></Shape></Scene></X3D>)";
}
} // namespace

int main() try {
  int delivery = 0, polls = 0;
  const auto loaders = x3d::codec::assetResolversFrom(
      [&](const std::string &url, sdk::AssetKind kind) {
        ++polls;
        if (kind != sdk::AssetKind::Inline)
          throw std::runtime_error("expected an Inline request");
        int length = 0;
        if (url == "memory://yard/east.x3d")
          length = 130;
        else if (url == "memory://yard/west.x3d" && delivery >= 1)
          length = 210;
        else if (url == "memory://yard/spur.x3d" && delivery >= 2)
          return sdk::AssetResult::makeFailed();
        else
          return sdk::AssetResult::makePending();
        const auto track = siding(length);
        return sdk::AssetResult::makeReady({track.begin(), track.end()});
      });
  sdk::SessionOptions options;
  options.baseUrl = "memory://yard";
  options.inlineResolver = loaders.inlineScene;
  auto doc = sdk::parseDocument(yard, sdk::Encoding::XML, options.baseUrl,
                                loaders.proto, loaders.inlineScene);
  auto session =
      sdk::RuntimeSession::create(std::move(doc), std::move(options));

  std::cout << "second,pending,warnings,wagon_slots\n";
  int completedPolls = 0;
  for (; delivery <= 3; ++delivery) {
    session->tick(delivery);
    const auto frame = session->fullSnapshot();
    auto &feed = session->extractor();
    double slots = 0;
    for (auto id : frame.added) {
      // Reserve 5 m at each stop. A 20 m car cannot straddle two sidings.
      const auto box =
          feed.localBounds(id).transformed(feed.item(id).worldTransform);
      slots += std::floor((box.size().x - 10) / 20);
    }
    const auto pending = session->scene().pendingInlines.size();
    const auto warnings = session->document().inlineWarnings.size();
    std::cout << delivery << ',' << pending << ',' << warnings << ',' << slots
              << '\n';
    if (slots != (delivery == 0 ? 6 : 16) ||
        pending != (delivery < 2 ? 2u - delivery : 0u) ||
        warnings != (delivery >= 2 ? 1u : 0u))
      throw std::runtime_error("inconsistent siding inventory");
    if (delivery == 2)
      completedPolls = polls;
    if (delivery == 3 && completedPolls != polls)
      throw std::runtime_error("a finished load was polled again");
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Rail yard failed: " << error.what() << '\n';
  return 1;
}
