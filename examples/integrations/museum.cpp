// A fixed touchscreen lets visitors toggle the inspection lamp on a globe.
// Only a tap released over the exhibit counts. Its plinth is not a button.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto gallery = R"(<X3D profile="Immersive" version="4.0">
  <Scene>
    <Viewpoint position="0 0 5" fieldOfView="0.785398"/>
    <Transform translation="0 -1.15 0">
      <Shape DEF="Plinth"><Box size="1.6 0.8 1.5"/></Shape>
    </Transform>
    <Group>
      <TouchSensor DEF="Inspect" description="Toggle globe lighting"/>
      <Shape DEF="Globe">
        <Appearance><Material diffuseColor="0.18 0.4 0.62"/></Appearance>
        <Sphere radius="0.75"/>
      </Shape>
    </Group>
    <BooleanTrigger DEF="Tap"/>
    <BooleanToggle DEF="Latch"/>
    <SpotLight DEF="Lamp" on="false" location="0 2 2" direction="0 -1 -1"/>
    <ROUTE fromNode="Inspect" fromField="touchTime" toNode="Tap" toField="set_triggerTime"/>
    <ROUTE fromNode="Tap" fromField="triggerTrue" toNode="Latch" toField="set_boolean"/>
    <ROUTE fromNode="Latch" fromField="toggle_changed" toNode="Lamp" toField="set_on"/>
  </Scene>
</X3D>)";
} // namespace

int main() try {
  sdk::SessionOptions options;
  options.interaction.pointingSensors = true;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(gallery, sdk::Encoding::XML), options);
  auto &ctx = session->context();
  auto &feed = session->extractor();
  session->tick(0);
  if (session->fullSnapshot().added.size() != 2 || !feed.lights().empty())
    throw std::runtime_error("expected a globe and plinth with the lamp off");

  // Pixels use a bottom-left origin. Preflight the camera and sensor scope
  // without sending any events to the scene.
  const auto ray = [&](float x, float y) {
    return sdk::cameraRay(feed.camera(), {0, 0, 1280, 720}, x, y);
  };
  const auto globe = ray(640, 360);
  const auto plinth = ray(640, 150);
  const auto margin = ray(50, 360);
  const auto hit = ctx.pick(globe);
  const auto sensors = session->pointingSensors(hit);
  const auto base = ctx.pick(plinth);
  if (!hit.hit || !(std::abs(hit.distance - 4.25f) < 0.001f) ||
      sensors.size() != 1 ||
      sensors.front() != session->scene().resolve("Inspect").get())
    throw std::runtime_error("centre pixel did not select the globe");
  if (ctx.pick(margin).hit || !base.hit ||
      !session->pointingSensors(base).empty())
    throw std::runtime_error("expected empty margin and an inert plinth");

  std::cout << "Globe distance " << hit.distance << " m, action: "
            << sdk::readField<x3d::core::SFString>(*sensors.front(),
                                                   "description")
                   .value()
            << '\n';

  ctx.setPointerPresent(true);
  double now = 0;
  const auto input = [&](const sdk::Ray &aim, bool pressed, bool expectLamp) {
    ctx.setPointer(aim);
    ctx.setPointerButton(pressed);
    now += 0.1;
    session->tick(now);
    session->delta();
    const auto lights = feed.lights();
    if (lights.size() != (expectLamp ? 1u : 0u) ||
        (expectLamp && lights.front().type != sdk::LightDesc::Type::Spot))
      throw std::runtime_error("unexpected inspection lamp state");
    if (!pressed)
      std::cout << "Released at " << now << " s, lamp "
                << (lights.empty() ? "off" : "on") << '\n';
  };

  input(plinth, true, false);
  input(plinth, false, false);
  input(globe, true, false);
  input(margin, true, false);
  input(margin, false, false); // Dragging off cancels the tap.
  input(globe, true, false);
  input(globe, false, true);
  input(globe, true, true);
  input(globe, false, false);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Museum kiosk: " << error.what() << '\n';
  return 1;
}
