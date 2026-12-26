// Sample a synthetic volcanic ash survey at aircraft positions in metres.
// The sensor calibration is per intensity count, before display styling.
#include "Texture3D.hpp"
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;
namespace extract = x3d::runtime::extract;

namespace {
constexpr auto survey = R"(<X3D profile="Full" version="4.0"><Scene>
  <Transform translation="1000 4000 -250" scale="2 1 1">
    <VolumeData dimensions="1000 500 400">
      <MetadataFloat DEF="Calibration" containerField="metadata"
                     name="mg_m3_per_count" value="0.05"/>
      <PixelTexture3D containerField="voxels" image="1 4 2 2
           0  4  8  0   0 12 16  0
           0 20 24  0   0 40 60 20"/>
    </VolumeData>
  </Transform>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(survey, sdk::Encoding::XML));
  const auto snapshot = session->fullSnapshot();
  if (snapshot.truncated || snapshot.added.size() != 1)
    throw std::runtime_error("expected one ash survey");
  const auto &item = session->extractor().item(snapshot.added.front());
  const auto local = item.worldTransform.tryInverse();
  if (!local || !item.volume || item.volume->voxels < 0)
    throw std::runtime_error("unplaced survey or missing voxels");
  const auto &volume = *item.volume;
  const auto grid = extract::volumeOf(volume.textures.at(volume.voxels));
  if (!grid || grid->components != 1 || grid->width != 4 || grid->height != 2 ||
      grid->depth != 2)
    throw std::runtime_error("expected a 4 x 2 x 2 scalar grid");
  const auto scale = sdk::readField<std::vector<float>>(
      *session->scene().defs.at("Calibration"), "value");
  if (!scale || scale->size() != 1 || !(scale->front() > 0))
    throw std::runtime_error("missing sensor calibration");

  const auto concentration =
      [&](x3d::core::SFVec3f position) -> std::optional<double> {
    const auto p =
        extract::volumeTexCoord(volume, local->transformPoint(position));
    // Even a clamped sampler extends edge readings beyond the survey.
    if (!(p.x >= 0 && p.x <= 1 && p.y >= 0 && p.y <= 1 && p.z >= 0 && p.z <= 1))
      return std::nullopt;
    const auto rgba =
        extract::sampleVolume(*grid, p.x, p.y, p.z, false, false, false);
    return rgba[0] * 255.0 * scale->front();
  };

  // Four equal 500 m legs along the upper row of the +Z slice.
  double peak = 0, total = 0;
  for (float x : {250.f, 750.f, 1250.f, 1750.f}) {
    const double value = concentration({x, 4125, -150}).value();
    total += value;
    peak = std::max(peak, value);
  }
  // At the centre the eight nearest counts sum to 184.
  const double centre = concentration({1000, 4000, -250}).value();
  std::cout << "Ash (mg/m^3): transect mean " << total / 4 << ", peak " << peak
            << ", survey centre " << centre << '\n';
  if (!(std::abs(total / 4 - 1.5) < 1e-5 && std::abs(peak - 3) < 1e-5 &&
        std::abs(centre - 1.15) < 1e-5))
    throw std::runtime_error("incorrect concentration or slice order");
  if (concentration({2001, 4125, -150}) ||
      !(std::abs(concentration({2000, 4125, -150}).value() - 1) < 1e-5))
    throw std::runtime_error("incorrect coverage at the east edge");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Ash survey failed: " << error.what() << '\n';
  return 1;
}
