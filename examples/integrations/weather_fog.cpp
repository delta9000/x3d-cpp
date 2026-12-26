// A road simulator uses extra fog over a river crossing. Measure the
// fraction of each sign's colour that survives at the driver's eye.
#include "RenderItem.hpp"
#include "RenderPlacement.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace extract = x3d::runtime::extract;

namespace {
constexpr auto road = R"(<X3D profile="Full" version="4.0"><Scene>
  <Viewpoint position="0 0 0"/>
  <Fog visibilityRange="120" fogType="LINEAR"/>
  <Transform translation="0 0 -15">
    <Shape DEF="Sign"><Box size="1 1 0.05"/></Shape>
  </Transform>
  <Transform scale="1 1 2">
    <LocalFog DEF="Mist" visibilityRange="30" fogType="EXPONENTIAL"/>
    <Transform translation="0 0 -15"><Shape USE="Sign"/></Transform>
    <Transform translation="0 0 -30"><Shape USE="Sign"/></Transform>
    <Transform translation="0 0 -45"><Shape USE="Sign"/></Transform>
  </Transform>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(road, sdk::Encoding::XML));
  auto &feed = session->extractor();
  session->tick(0);
  const auto frame = session->fullSnapshot();
  if (frame.added.size() != 4)
    throw std::runtime_error("expected four sign placements");

  for (bool mist : {true, false}) {
    if (!mist) {
      const auto node = session->scene().defs.at("Mist");
      if (session->context().postEvent(node.get(), "set_enabled", false) !=
          sdk::FieldWriteResult::Ok)
        throw std::runtime_error("could not clear local fog");
      session->tick(1);
      if (!session->delta().fogChanged)
        throw std::runtime_error("missing fog change notification");
    }
    const auto bound = feed.fog();
    const auto &local = feed.snapshotLocalFogs();
    for (auto id : frame.added) {
      const auto &item = feed.item(id);
      const auto sign = item.worldTransform.transformPoint({});
      const double range = -sign.z;
      const auto fog = extract::fogOfItem(item, bound, local);
      // Both the visibility range and the displacement must use the
      // fog frame. In world space the local fog ends 60 m down the road.
      const auto v = fog.worldToFogDistance.transformDirection(sign);
      const float contrast = extract::fogInterpolant(
          fog.fogType == sdk::FogDesc::Type::Exponential, fog.visibilityRange,
          std::hypot(v.x, v.y, v.z));
      const double expected = mist && range >= 30
                                  ? (range < 60 ? std::exp(-1.) : 0.)
                                  : 1. - range / 120.;
      std::cout << (mist ? "Mist" : "Cleared") << "  " << range
                << " m  reported range " << fog.visibilityRange << "  contrast "
                << contrast << '\n';
      if (!(std::abs(contrast - expected) < 1e-5))
        throw std::runtime_error("incorrect sign contrast");
    }
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Fog test failed: " << e.what() << '\n';
  return 1;
}
