// Predict the first specular return from two parallel rock faces. This
// image-source model assumes 340 m/s in still air and no other reflectors.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

int main() try {
  struct Echo {
    std::string face;
    double metres;
    double relativeIntensity;
  };

  constexpr auto cavern = R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform translation="0 -40 -4">
      <Shape DEF="Shale">
        <Appearance><AcousticProperties DEF="Near" specular="0.5"/></Appearance>
        <Rectangle2D size="12 8" solid="false"/>
      </Shape>
    </Transform>
    <Transform translation="0 -40 7.2">
      <Shape DEF="Calcite">
        <Appearance><AcousticProperties specular="0.845"/></Appearance>
        <Rectangle2D size="12 8" solid="false"/>
      </Shape>
    </Transform>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(cavern, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 2)
    throw std::runtime_error("expected two rock faces");

  constexpr SFVec3f source{-3, -40, 0}, mic{3, -40, 0};
  const double direct =
      std::hypot(source.x - mic.x, source.y - mic.y, source.z - mic.z);
  std::cout << "Direct arrival " << 1000 * direct / 340 << " ms\n";

  const auto listen = [&](const Echo &expected) {
    std::optional<Echo> first;
    for (auto id : frame.added) {
      const auto &face = session->extractor().item(id);
      const auto &material = face.material.acoustic.value();
      if (!material.enabled) {
        std::cout << "Disabled " << face.path.back()->getDEF()
                  << " retains specular " << material.specular << '\n';
        continue;
      }
      // Mirror the source across this XY face. Check that the ray to its
      // image actually strikes the finite rock face, then sum both legs.
      const auto wall = face.worldTransform.transformPoint({0, 0, 0});
      const auto imageZ = 2 * wall.z - source.z;
      const auto hit = session->context().pick(
          {mic, {source.x - mic.x, source.y - mic.y, imageZ - mic.z}});
      if (hit.budgetExceeded)
        throw std::runtime_error("incomplete reflection search");
      if (!hit.hit || hit.node != face.path.back())
        continue;
      const auto p = hit.point;
      const double path =
          hit.distance +
          std::hypot(source.x - p.x, source.y - p.y, source.z - p.z);
      if (!first || path < first->metres)
        first = Echo{hit.node->getDEF(), path,
                     material.specular * direct * direct / (path * path)};
    }
    const auto &echo = first.value();
    std::cout << echo.face << " echo, " << echo.metres << " m, "
              << 1000 * (echo.metres - direct) / 340 << " ms late, "
              << 100 * echo.relativeIntensity << "% of direct intensity\n";
    if (!(echo.face == expected.face &&
          std::abs(echo.metres - expected.metres) < 1e-5 &&
          std::abs(echo.relativeIntensity - expected.relativeIntensity) < 1e-6))
      throw std::runtime_error("unexpected echo path or intensity");
  };
  // Half-path triangles have legs (3, 4) and (3, 7.2) metres.
  listen({"Shale", 10, .18});
  auto *shale = session->scene().defs.at("Near").get();
  if (session->context().writeField(shale, "enabled", false) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not disable shale reflection");
  session->tick(1);
  session->delta();
  listen({"Calcite", 15.6, .125});
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Cavern echo failed: " << error.what() << '\n';
  return 1;
}
