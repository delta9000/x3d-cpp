// Classify polished agate facets by tilt. A second pass from the other
// side distinguishes a reversed facet from a missing piece of stone.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace extract = x3d::runtime::extract;

int main() try {
  // Eight equally spaced probes over a band. The normals run from flat
  // through 45 degrees to grazing, then turn back on the far lip.
  constexpr auto slice = R"(<X3D profile="Full" version="4.0"><Scene>
    <VolumeData dimensions=".008 .001 .001">
      <PixelTexture3D containerField="voxels"
        image="1 8 1 1 255 255 255 255 255 255 255 255"/>
      <ComposedVolumeStyle>
        <CartoonVolumeStyle colorSteps="3" orthogonalColor="1 0 0 1"
                            parallelColor="0 1 0 1">
          <PixelTexture3D DEF="Facets" containerField="surfaceNormals"
            image="3 8 1 1 0x8080FF 0x8080FF 0xDA80DA 0xFF8080
                           0x808000 0x008080 0x2580DA 0x8080FF"/>
        </CartoonVolumeStyle>
        <SilhouetteEnhancementVolumeStyle silhouetteRetainedOpacity="0.2"
          silhouetteBoundaryOpacity="0.8" silhouetteSharpness="1">
          <PixelTexture3D USE="Facets" containerField="surfaceNormals"/>
        </SilhouetteEnhancementVolumeStyle>
      </ComposedVolumeStyle>
    </VolumeData>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(slice, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing agate slice");
  const auto &view = session->extractor().item(frame.added.front()).volume;
  if (!view)
    throw std::runtime_error("expected a volume");
  const auto stone = extract::prepareVolume(*view);

  // The middle step interpolates hue, giving full yellow. The silhouette
  // opacity encodes the cosine independently of those three colour bins.
  constexpr std::array angles{0, 0, 45, 90, 180, 90, 45, 0};
  int flat = 0, slope = 0, rim = 0, reverse = 0;
  double slopeAlpha = 0;
  for (std::size_t i = 0; i < angles.size(); ++i) {
    const float x = (static_cast<float>(i) - 3.5f) * .001f;
    const auto face = extract::traceVolume(stone, {x, 0, .0005f}, {0, 0, -1});
    const auto back = extract::traceVolume(stone, {x, 0, -.0005f}, {0, 0, 1});
    if (face.a == 0) {
      if (angles[i] != 180 || !(std::abs(back.a - .2) < .001 && back.r > .99f))
        throw std::runtime_error("lost a facet in both views");
      ++reverse;
      continue;
    }
    if (back.a != 0 || !(face.b < .001f))
      throw std::runtime_error("unexpected facet orientation or colour");
    const bool red = face.r > .99f, green = face.g > .99f;
    const int tilt = red && green ? 45 : red ? 0 : green ? 90 : -1;
    // In an 8-bit RGB normal, 128 decodes to +1/255, slightly off tangent.
    const double cosine = tilt == 45 ? std::sqrt(.5) : tilt == 0 ? 1 : 0;
    if (tilt != angles[i] || !(std::abs(face.a - (1 - .8 * cosine)) < .004))
      throw std::runtime_error("facet tilt and silhouette disagree");
    flat += tilt == 0;
    rim += tilt == 90;
    if (tilt == 45) {
      ++slope;
      slopeAlpha += face.a;
    }
  }
  if (flat != 3 || slope != 2 || rim != 2 || reverse != 1)
    throw std::runtime_error("incorrect band profile");
  std::cout << "Flat " << flat << ", sloped " << slope << ", rim " << rim
            << ", reversed " << reverse << ", mean slope opacity "
            << slopeAlpha / slope << '\n';
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Agate classification failed: " << e.what() << '\n';
  return 1;
}
