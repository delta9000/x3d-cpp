// Estimate exposure from three synthetic overhead surveys of five tagged
// penguins. A bird is on the edge if a half-circle around it is clear.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <map>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

int main() try {
  // One grid step on the ice is half a metre.
  constexpr auto ice = R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Transform scale=".5 1 .5">
      <Transform DEF="A"><Shape DEF="Bird"><Cylinder radius=".5" height="1"/></Shape></Transform>
      <Transform DEF="B" translation="1 0 0"><Shape USE="Bird"/></Transform>
      <Transform DEF="C" translation="-1 0 0"><Shape USE="Bird"/></Transform>
      <Transform DEF="D" translation="0 0 1"><Shape USE="Bird"/></Transform>
      <Transform DEF="E" translation="0 0 -1"><Shape USE="Bird"/></Transform>
    </Transform>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(ice, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  const auto moveBird = [&](const char *tag, float x) {
    if (session->context().writeField(defs.at(tag).get(), "translation",
                                      SFVec3f{x, 0, 0}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("tag update failed");
  };

  std::map<std::string, SFVec3f> birds;
  const auto survey = [&](int seconds, std::size_t updates,
                          const char *interior, int pairs) {
    session->tick(seconds);
    const auto delta = seconds ? session->delta() : session->fullSnapshot();
    const auto &changed = seconds ? delta.updatedTransform : delta.added;
    if (delta.truncated || delta.replacement || changed.size() != updates)
      throw std::runtime_error("incomplete survey");
    for (auto id : changed) {
      const auto &item = session->extractor().item(id);
      // The shared leaf identifies the marker. Its parent carries the tag.
      if (item.path.size() < 2 || item.path.back() != defs.at("Bird").get())
        throw std::runtime_error("unexpected bird marker");
      const auto tag = item.path.at(item.path.size() - 2)->getDEF();
      birds[tag] = item.worldTransform.transformPoint({});
    }

    // Reassess even stationary birds. A neighbour can leave them exposed.
    int contacts = 0, exposed = 0;
    std::string sheltered;
    for (const auto &[tag, p] : birds) {
      std::vector<double> bearings;
      for (const auto &[other, q] : birds) {
        const double dx = q.x - p.x, dz = q.z - p.z;
        if (other != tag && std::hypot(dx, dz) <= .5) {
          bearings.push_back(std::atan2(dz, dx));
          ++contacts;
        }
      }
      std::sort(bearings.begin(), bearings.end());
      double gap = 2 * std::numbers::pi;
      if (!bearings.empty())
        gap += bearings.front() - bearings.back();
      for (std::size_t i = 1; i < bearings.size(); ++i)
        gap = std::max(gap, bearings[i] - bearings[i - 1]);
      if (gap >= std::numbers::pi)
        ++exposed;
      else
        sheltered += tag;
    }
    std::cout << seconds << " s, " << contacts / 2 << " touching pairs, "
              << exposed << " exposed, interior "
              << (sheltered.empty() ? "none" : sheltered) << '\n';
    if (birds.size() != 5 || contacts != 2 * pairs || sheltered != interior)
      throw std::runtime_error("wrong huddle boundary");
  };

  survey(0, 5, "A", 4);
  moveBird("B", 1.5f);
  survey(60, 1, "", 3); // A now has exactly 180 degrees of open space.
  moveBird("A", 1);
  moveBird("B", 0);
  survey(180, 2, "B", 4);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Penguin survey failed: " << e.what() << '\n';
  return 1;
}
