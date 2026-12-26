// A simulated aquarium probe drives a front-panel lamp. Keep the pH
// calibration separate from the fade between successive readings.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto panel = R"(<X3D profile="Full" version="4.0"><Scene>
    <ColorInterpolator DEF="Scale" key="0 .5 1" keyValue="1 0 0  0 1 0  0 0 1"/>
    <ColorChaser DEF="Fade" duration="1" initialValue="1 0 0" initialDestination="1 0 0"/>
    <Shape>
      <Appearance><Material DEF="Lamp" diffuseColor="0 0 0" emissiveColor="1 0 0"/></Appearance>
      <Sphere radius=".005"/>
    </Shape>
    <ROUTE fromNode="Scale" fromField="value_changed" toNode="Fade" toField="set_destination"/>
    <ROUTE fromNode="Fade" fromField="value_changed" toNode="Lamp" toField="set_emissiveColor"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(panel, sdk::Encoding::XML));
  const auto scale = session->scene().defs.at("Scale");
  const auto fade = session->scene().defs.at("Fade");
  session->tick(0);
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing pH lamp");

  using RGB = x3d::core::SFColor;
  auto check = [](RGB color, RGB expected) {
    if (!(std::hypot(color.r - expected.r, color.g - expected.g,
                     color.b - expected.b) < 1e-5))
      throw std::runtime_error("unexpected indicator colour");
  };
  struct Reading {
    double hydrogenActivity;
    RGB target;
  };
  // The scale covers pH 6 to 8. Its HSV midpoints are cyan and yellow.
  constexpr Reading samples[] = {{1e-9, {0, 0, 1}},
                                 {1e-7, {0, 1, 0}},
                                 {3.16227766e-8, {0, 1, 1}},
                                 {3.16227766e-7, {1, 1, 0}}};
  RGB previous{1, 0, 0};
  double time = 1;
  std::cout << std::fixed << std::setprecision(2);
  for (const auto &sample : samples) {
    const double ph = -std::log10(sample.hydrogenActivity);
    const float fraction = static_cast<float>(std::clamp((ph - 6) / 2, 0., 1.));
    if (session->context().postEvent(scale.get(), "set_fraction", fraction) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("probe reading rejected");
    const auto target = sample.target;
    std::cout << "pH " << ph << (ph > 8 ? " (above scale)" : "");
    // At half duration the chaser mixes RGB components equally. This
    // transient colour need not occur anywhere on the calibrated scale.
    const RGB midpoint{(target.r + previous.r) / 2, (target.g + previous.g) / 2,
                       (target.b + previous.b) / 2};
    for (int step = 0; step <= 2; ++step) {
      session->tick(time + .5 * step);
      if (session->delta().truncated)
        throw std::runtime_error("incomplete panel update");
      check(sdk::readField<RGB>(*scale, "value_changed").value(), target);
      const auto lamp =
          session->extractor().item(frame.added.front()).material.emissive;
      check(lamp, step == 0 ? previous : step == 1 ? midpoint : target);
      if (sdk::readField<bool>(*fade, "isActive").value() != (step < 2))
        throw std::runtime_error("fade timing mismatch");
      if (step > 0)
        std::cout << (step == 1 ? ", halfway " : ", settled ") << '(' << lamp.r
                  << ", " << lamp.g << ", " << lamp.b << ')';
    }
    std::cout << '\n';
    previous = target;
    time += 2;
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Aquarium display failed: " << error.what() << '\n';
  return 1;
}
