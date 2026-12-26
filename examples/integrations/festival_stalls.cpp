// Track the occupied floor area as vendors revise bookings on market day.
#include "x3d/session.hpp"

#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;

namespace {
constexpr auto fair = R"(<X3D profile="Full" version="4.0"><Scene>
  <Group DEF="Market">
    <StaticGroup DEF="Information">
      <Transform translation="-4 1 0"><Shape><Box size="2 2 3"/></Shape></Transform>
    </StaticGroup>
  </Group>
</Scene></X3D>)";

struct Booking {
  int centre;
  int width;
};
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(fair, sdk::Encoding::XML));
  const auto market = session->scene().defs.at("Market");
  const auto kiosk = session->scene().defs.at("Information");
  sdk::ManagedChildren stalls;
  int deliveries = 0;
  double now = 0;

  // Each pitch spans the full 3 m depth. The assigned widths never overlap.
  const auto update = [&](const char *phase,
                          const std::vector<std::shared_ptr<Booking>> &bookings,
                          int expectedDeliveries, float expectedArea) {
    std::vector<sdk::ManagedChildren::Entry> entries;
    for (const auto &order : bookings) {
      entries.push_back({order, [order, &deliveries] {
                           ++deliveries;
                           const auto xml =
                               R"(<X3D profile="Full" version="4.0"><Scene>
          <Transform translation=")" +
                               std::to_string(order->centre) +
                               R"( 1 0"><Shape><Box size=")" +
                               std::to_string(order->width) +
                               R"( 2 3"/></Shape></Transform>
        </Scene></X3D>)";
                           return sdk::parseDocument(xml, sdk::Encoding::XML);
                         }});
    }
    stalls.show(*session, *market, entries);
    session->tick(now++);
    const auto frame = session->fullSnapshot();
    auto &feed = session->extractor();
    float area = 0;
    for (auto id : frame.added) {
      const auto size =
          feed.localBounds(id).transformed(feed.item(id).worldTransform).size();
      area += size.x * size.z;
    }
    const auto children = session->childNodes(market.get(), "children");
    if (children.empty() || children.front() != kiosk ||
        frame.added.size() != children.size() || area != expectedArea ||
        deliveries != expectedDeliveries)
      throw std::runtime_error(std::string("unexpected layout at ") + phase);
    std::cout << phase << "  vendors " << children.size() - 1 << "  occupied "
              << area << " m^2  total deliveries " << deliveries << '\n';
  };

  auto bakery = std::make_shared<Booking>(-1, 2);
  auto tea = std::make_shared<Booking>(3, 2);
  update("Opening", {bakery, tea, tea}, 2, 18);
  // Revising the object in place keeps the same key, so the old stall stays.
  tea->width = 4;
  update("Same booking key", {bakery, tea}, 2, 18);
  tea = std::make_shared<Booking>(*tea);
  update("Reissued booking", {bakery, tea}, 3, 24);
  update("Bakery sold out", {tea}, 3, 18);
  update("Closing", {}, 3, 6);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Fair layout failed: " << error.what() << '\n';
  return 1;
}
