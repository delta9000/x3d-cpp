// Score three possible finishes in curling. A stone counts if its edge
// touches the house and its centre beats the nearest opposing stone.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  // Lay a millimetre drawing onto the ice. Rotate the circular marking
  // half a mesh step so the far red stone faces the middle of a chord.
  constexpr auto rink = R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform translation="3 0 4" rotation="1 0 0 -1.57079633" scale=".001 .001 .001">
      <Transform rotation="0 0 1 .049087385">
        <Shape DEF="House"><Circle2D DEF="Ring" radius="1830"/></Shape>
      </Transform>
      <Transform translation="0 425 0">
        <Shape DEF="Red"><Disk2D DEF="Stone" outerRadius="145"/></Shape>
      </Transform>
      <Transform translation="1974.5 0 0"><Shape DEF="Biter"><Disk2D USE="Stone"/></Shape></Transform>
      <Transform DEF="Throw"><Shape DEF="Yellow"><Disk2D USE="Stone"/></Shape></Transform>
    </Transform>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(rink, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  const auto ring = sdk::readField<float>(*defs.at("Ring"), "radius").value();
  const auto rock =
      sdk::readField<float>(*defs.at("Stone"), "outerRadius").value();

  struct Finish {
    float yellow;
    int redPoints, yellowPoints;
  };
  double time = 0;
  for (const auto finish :
       {Finish{1975.5f, 2, 0}, Finish{425, 0, 0}, Finish{400, 0, 1}}) {
    if (session->context().postEvent(
            defs.at("Throw").get(), "set_translation",
            x3d::core::SFVec3f{-finish.yellow, 0, 0}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("last stone rejected");
    session->tick(time++);
    const auto frame = session->fullSnapshot();
    if (frame.truncated || frame.added.size() != 4)
      throw std::runtime_error("incomplete end");
    const auto shape = [&](const char *name) -> const sdk::RenderItem & {
      for (auto id : frame.added) {
        const auto &item = session->extractor().item(id);
        if (item.path.back() == defs.at(name).get())
          return item;
      }
      throw std::runtime_error("missing shape");
    };

    const auto &house = shape("House");
    const auto centre = house.worldTransform.transformPoint({});
    const auto radius = [](const sdk::RenderItem &item, float local) {
      auto v = item.worldTransform.transformDirection({local, 0, 0});
      return std::hypot(v.x, v.z);
    };
    const auto edge = [&](const sdk::RenderItem &item) {
      auto c = item.worldTransform.transformPoint({});
      return std::hypot(c.x - centre.x, c.z - centre.z) - radius(item, rock);
    };
    const double limit = radius(house, ring);
    const double red = edge(shape("Red")), far = edge(shape("Biter"));
    const double yellow = edge(shape("Yellow"));
    double chord = 0;
    for (const auto &p : house.mesh->positions)
      chord =
          std::max(chord, double(house.worldTransform.transformDirection(p).x));
    // Ties within one micrometre are indistinguishable on this sheet.
    constexpr double eps = 1e-6;
    int r = 0;
    for (double distance : {red, far})
      r += distance <= limit + eps && distance + eps < yellow;
    const int y = yellow <= limit + eps && yellow + eps < std::min(red, far);
    std::cout << "Yellow at " << finish.yellow << " mm, red bite "
              << (limit - far) * 1000 << " mm (mesh gap "
              << (far - chord) * 1000 << " mm), red " << r << ", yellow " << y
              << '\n';
    if (!(std::abs(limit - far - .0005) < eps &&
          std::abs(far - chord - .0017043) < eps &&
          std::abs(yellow - (finish.yellow - 145) / 1000.) < eps &&
          r == finish.redPoints && y == finish.yellowPoints))
      throw std::runtime_error("incorrect bite or end score");
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Curling failed: " << error.what() << '\n';
  return 1;
}
