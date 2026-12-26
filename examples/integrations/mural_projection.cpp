// Align a restoration overlay to survey marks on a mural. The two rows of
// a 4 x 2 test slide span 8 x 4 metres on the wall at a four-metre throw.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <initializer_list>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

int main() try {
  constexpr auto gallery = R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform translation="0 2 0">
      <TextureProjector DEF="Slide" global="false" location="0.4 0 4"
        direction="0 0 -1" upVector="0 1 0" fieldOfView="0.927295218"
        nearDistance="1" farDistance="5">
        <PixelTexture containerField="texture"
          image="4 2 1  0 255 0 255  255 0 255 0"/>
      </TextureProjector>
      <Shape DEF="Mural"><Rectangle2D size="10 4"/></Shape>
    </Transform>
    <Transform translation="0 1 1">
      <Shape DEF="Label"><Rectangle2D size="0.3 0.2"/></Shape>
    </Transform>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(gallery, sdk::Encoding::XML));
  auto &feed = session->extractor();
  const auto frame = session->fullSnapshot();
  if (frame.added.size() != 2)
    throw std::runtime_error("expected mural and label");

  const auto measure = [&]() {
    const auto projectors = feed.projectors();
    if (projectors.size() != 1 || projectors.front().aspectRatio != 2)
      throw std::runtime_error("missing widescreen calibration slide");
    const sdk::ProjectorDesc &p = projectors.front();
    float s = 0, t = 0;
    if (p.project({0, 2, 3.5f}, s, t) || p.project({0, 2, -2}, s, t))
      throw std::runtime_error("projector exceeded depth limits");
    float error = 0;
    int marks = 0;
    for (auto id : frame.added) {
      const auto &item = feed.item(id);
      const auto &world = item.worldTransform;
      if (item.path.back()->getDEF() == "Label") {
        if (!p.project(world.transformPoint({}), s, t) ||
            sdk::projectorApplies(p, item))
          throw std::runtime_error("label should be in beam but outside scope");
        continue;
      }
      if (!sdk::projectorApplies(p, item) ||
          p.project(world.transformPoint({5, 0, 0}), s, t))
        throw std::runtime_error("expected an unlit margin on the mural");
      // Compare the two diagonal marks with the centres of corner texels.
      for (float sign : {-1.f, 1.f}) {
        const auto point = world.transformPoint({3 * sign, sign, 0});
        if (!p.project(point, s, t) ||
            !(std::abs(t - (0.5f + 0.25f * sign)) < 1e-5f))
          throw std::runtime_error("vertical registration failed");
        const float offset = 8 * (s - (0.5f + 0.375f * sign));
        if (marks && !(std::abs(offset - error) < 1e-5f))
          throw std::runtime_error("slide width disagrees with the survey");
        error = offset;
        ++marks;
        std::cout << "Mark (" << point.x << ", " << point.y << ") m maps to ("
                  << s << ", " << t << ")\n";
      }
    }
    if (marks != 2)
      throw std::runtime_error("missing mural marks");
    return error;
  };
  std::cout << std::fixed << std::setprecision(3);
  const auto before = feed.projectedLightRevisions();
  const auto correction = measure();
  std::cout << "Move projector by " << correction << " m horizontally\n";
  auto *slide = session->scene().defs.at("Slide").get();
  auto location = sdk::readField<SFVec3f>(*slide, "location").value();
  location.x += correction;
  if (session->context().writeField(slide, "location", location) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not adjust projector");
  session->tick(1);
  const auto delta = session->delta();
  const auto after = feed.projectedLightRevisions();
  std::cout << "Projector revision " << before.projectors << " -> "
            << after.projectors << ", lightsChanged=" << std::boolalpha
            << delta.lightsChanged << '\n';
  if (delta.replacement || delta.lightsChanged ||
      before.projectors == after.projectors ||
      before.projectorBindings != after.projectorBindings)
    throw std::runtime_error("expected only the projector values to change");
  if (!(std::abs(correction + 0.4f) < 1e-5f && std::abs(measure()) < 1e-5f))
    throw std::runtime_error("horizontal registration failed");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Mural alignment failed: " << e.what() << '\n';
  return 1;
}
