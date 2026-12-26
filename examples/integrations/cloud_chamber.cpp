// Compare the direct light scattered by a synthetic droplet track with
// a false-colour view of which droplet surfaces face the side lamp.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace extract = x3d::runtime::extract;

int main() try {
  // Four pairs of surfaces, each sample transmitting 170/255 of the beam.
  // The high byte is luminance and the low byte is opacity.
  constexpr auto chamber = R"(<X3D profile="Full" version="4.0"><Scene>
    <DirectionalLight direction="-1 0 0" intensity="0.8"/>
    <VolumeData dimensions=".008 .001 .001">
      <PixelTexture3D DEF="Track" containerField="voxels"
        image="2 8 1 1 0xFF55 0xFF55 0xFF55 0xFF55 0xFF55 0xFF55 0xFF55 0xFF55"/>
      <ShadedVolumeStyle lighting="true" shadows="true">
        <PixelTexture3D DEF="Drops" containerField="surfaceNormals"
          image="3 8 1 1 0x8080 0xFF8080 0x8080 0xFF8080
                         0x8080 0xFF8080 0x8080 0xFF8080"/>
      </ShadedVolumeStyle>
    </VolumeData>
    <VolumeData dimensions=".008 .001 .001">
      <PixelTexture3D USE="Track" containerField="voxels"/>
      <ToneMappedVolumeStyle warmColor="1 0 0 1" coolColor="0 0 1 1">
        <PixelTexture3D USE="Drops" containerField="surfaceNormals"/>
      </ToneMappedVolumeStyle>
    </VolumeData>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(chamber, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 2)
    throw std::runtime_error("expected two chamber views");
  const auto &feed = session->extractor();
  std::array<double, 4> levels{};
  int warm = 0, cool = 0;
  for (auto id : frame.added) {
    const auto &item = feed.item(id);
    if (!item.volume || item.volume->styles.size() != 1)
      throw std::runtime_error("missing chamber style");
    const auto track = extract::prepareVolume(*item.volume);
    using Kind = extract::VolumeStyle::Kind;
    const auto kind = item.volume->styles.front().kind;
    extract::VolumeTraceOptions options;
    options.world = item.worldTransform;
    for (auto index : feed.lightsOf(id))
      options.lights.push_back(feed.snapshotLights().at(index));
    if (options.lights.size() != 1)
      throw std::runtime_error("missing side lamp");

    // The lamp is in the scene, but a trace with default options has
    // an empty light list. Check the resulting dark exposure too.
    const auto dark =
        extract::traceVolume(track, {.0035f, 0, .0005f}, {0, 0, -1});
    if (!(dark.r == 0 && dark.b == 0 && std::abs(dark.a - 1. / 3) < 1e-5))
      throw std::runtime_error("unexpected light with lamp disconnected");

    for (int i = 0; i < 8; ++i) {
      const float x = (3.5f - i) * .001f;
      const auto c =
          extract::traceVolume(track, {x, 0, .0005f}, {0, 0, -1}, options);
      const bool facing = i % 2 == 0;
      if (!(std::abs(c.a - 1. / 3) < 1e-5))
        throw std::runtime_error("lighting changed droplet opacity");
      if (kind == Kind::Shaded) {
        // At the illuminated face of each pair there are i intervening
        // samples. The reverse face receives no direct light.
        const double expected = facing ? .8 * std::pow(2. / 3, i) : 0;
        if (!(std::abs(c.r - expected) < .0001))
          throw std::runtime_error(
              "scattered light disagrees with transmission");
        if (facing)
          levels[i / 2] = c.r;
      } else if (kind == Kind::ToneMapped) {
        if (!(facing ? c.r > .99f && c.b < .01f : c.b > .99f && c.r < .01f))
          throw std::runtime_error("incorrect droplet orientation");
        warm += c.r > .99f;
        cool += c.b > .99f;
      }
    }
  }
  if (warm != 4 || cool != 4 || !(levels.front() > 0))
    throw std::runtime_error("incomplete chamber comparison");
  const double transmission = levels.back() / levels.front();
  std::cout << "Lamp-facing surfaces " << warm << ", reverse " << cool
            << ", direct signal " << levels.front() << " to " << levels.back()
            << ", transmission " << transmission * 100 << "%\n";
  if (!(std::abs(transmission - 64. / 729) < 1e-5))
    throw std::runtime_error("incorrect six-sample transmission");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Chamber analysis failed: " << e.what() << '\n';
  return 1;
}
