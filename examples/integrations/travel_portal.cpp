// An offline visitor kiosk waits for a remote panorama. If the request
// fails, the same sign should send the visitor to a local lookout.
#include "x3d/session.hpp"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
namespace {
constexpr auto tour = R"(<X3D profile="Immersive" version="4.0"><Scene>
  <Viewpoint DEF="Lobby" position="0 0 8"/>
  <Viewpoint DEF="Ridge" position="0 150 80" jump="true"/>
  <Anchor DEF="Hike" description="Ridge walk"
          url='"ridge.x3d" "#Ridge"' parameter='"target=_self"'>
    <Shape><Box size="2 1 0.1"/></Shape>
  </Anchor>
</Scene></X3D>)";
}

static void visit(const std::string &documentBase) {
  bool offline = false;
  int polls = 0, transfers = 0;
  std::string observedBase;
  sdk::SessionOptions options;
  options.baseUrl = "memory://tour/valley";
  options.interaction.anchors = true;
  options.anchorCandidateHandler = [&](const sdk::AnchorActivation &action,
                                       const sdk::ResourceRequest &request) {
    if (action.description != "Ridge walk" ||
        action.parameter != x3d::core::MFString{"target=_self"} ||
        request.kind != sdk::AssetKind::Anchor || request.url != "ridge.x3d" ||
        request.candidate != 0 || request.candidates != 2)
      throw std::runtime_error("incorrect travel request");
    // The callback can be retried every tick. Start a single transfer.
    if (++polls == 1) {
      observedBase = request.baseUrl;
      ++transfers;
    } else if (observedBase != request.baseUrl)
      throw std::runtime_error("directory changed during retry");
    return offline ? sdk::AssetStatus::Failed : sdk::AssetStatus::Pending;
  };
  // The Anchor keeps its document base, even if the parse used an empty
  // one. Provide it to the reader as well as the running session.
  auto doc = sdk::parseDocument(tour, sdk::Encoding::XML, documentBase);
  auto session =
      sdk::RuntimeSession::create(std::move(doc), std::move(options));
  auto &ctx = session->context();
  session->tick(0);
  const auto view = [&] {
    if (!ctx.boundViewpoint())
      throw std::runtime_error("tour has no viewpoint");
    return ctx.boundViewpoint()->getDEF();
  };
  ctx.setPointerPresent(true);
  ctx.setPointer({{0, 0, 8}, {0, 0, -1}});
  ctx.setPointerButton(true);
  session->tick(0.1);
  if (polls || view() != "Lobby")
    throw std::runtime_error("sign activated before release");
  ctx.setPointerButton(false);
  session->tick(0.2);
  session->tick(0.3);
  if (polls != 2 || view() != "Lobby")
    throw std::runtime_error("premature fallback during download");
  offline = true;
  session->tick(0.4);
  session->tick(0.5);
  std::cout << (documentBase.empty() ? "Session base only" : "Both bases")
            << ", request base '" << observedBase << "', " << transfers
            << " transfer, " << polls << " polls, destination " << view()
            << '\n';
  if ((!documentBase.empty() || !observedBase.empty()) &&
      observedBase != "memory://tour/valley")
    throw std::runtime_error("unexpected directory for travel request");
  if (polls != 3 || transfers != 1 || view() != "Ridge")
    throw std::runtime_error("missing or repeated offline fallback");
}

int main() try {
  visit("");
  visit("memory://tour/valley");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Tour failed: " << error.what() << '\n';
  return 1;
}
