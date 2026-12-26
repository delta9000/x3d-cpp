// Estimate ranges from a synthetic canyon echo preset. The transmit and
// receive positions coincide. Each nonzero coefficient marks one return.
#include "x3d/document.hpp"
#include "x3d/extract.hpp"
#include "x3d/nodes/Convolver.hpp"
#include "x3d/nodes/Delay.hpp"
#include "x3d/nodes/Gain.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
void checkAttributeOrder() {
  constexpr auto pair = R"(<X3D version="4.0" profile="Full"><Scene>
    <AudioDestination>
      <Convolver DEF="First" normalize="true" buffer="0.25 0.75"/>
      <Convolver DEF="Last" buffer="0.25 0.75" normalize="true"/>
    </AudioDestination>
  </Scene></X3D>)";
  auto doc = sdk::parseDocument(pair, sdk::Encoding::XML);
  for (const auto *name : {"First", "Last"}) {
    auto &node =
        dynamic_cast<x3d::nodes::Convolver &>(*doc.scene.defs.at(name));
    const auto coefficients = node.getBuffer();
    if (!node.getNormalize() || coefficients != x3d::core::MFFloat{.25f, .75f})
      throw std::runtime_error("control fields changed");
    std::cout << "Normalize " << name << ", effective "
              << node.bufferNormalization() << '\n';
    if (!node.bufferNormalization())
      node.setBuffer(coefficients);
    if (!node.bufferNormalization())
      throw std::runtime_error("control normalization could not be restored");
  }
}
} // namespace

int main() try {
  checkAttributeOrder();
  constexpr auto canyon = R"(<X3D profile="Full" version="4.0"><Scene>
    <AudioDestination>
      <Gain DEF="Return" gain="0.5">
        <Delay delayTime="0.125" maxDelayTime="0.25">
          <Convolver DEF="Cliff" normalize="false" buffer="-0.25 0 0 0 0.75"/>
        </Delay>
      </Gain>
    </AudioDestination>
  </Scene></X3D>)";
  auto doc = sdk::parseDocument(canyon, sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  const auto &level =
      dynamic_cast<const x3d::nodes::Gain &>(*doc.scene.defs.at("Return"));
  const auto &delay =
      dynamic_cast<const x3d::nodes::Delay &>(*level.getChildren().at(0));
  auto &rock =
      dynamic_cast<x3d::nodes::Convolver &>(*delay.getChildren().at(0));

  // The convolver coefficients use the host's chosen rate. In this preset
  // the delay supplies the common travel time and the taps add small offsets.
  constexpr double rate = 8000, speed = 340;
  const auto taps = rock.getBuffer();
  if (rock.bufferNormalization() ||
      !(delay.getDelayTime() >= 0 &&
        delay.getDelayTime() <= delay.getMaxDelayTime()))
    throw std::runtime_error("preset would rescale or clip the returns");
  double energy = 0, strongest = 0, peakRange = 0;
  std::size_t returns = 0;
  for (std::size_t i = 0; i < taps.size(); ++i) {
    const double amplitude =
        level.getGain() * delay.getGain() * rock.getGain() * taps[i];
    if (amplitude == 0)
      continue;
    const double seconds = delay.getDelayTime() + i / rate;
    const double range = seconds * speed / 2;
    std::cout << 1000 * seconds << " ms, " << range << " m, amplitude "
              << amplitude << '\n';
    ++returns;
    energy += amplitude * amplitude;
    if (std::abs(amplitude) > strongest) {
      strongest = std::abs(amplitude);
      peakRange = range;
    }
  }
  // Four frames add 0.5 ms to the round trip, or 8.5 cm to the range.
  if (!(returns == 2 && std::abs(peakRange - 21.335) < 1e-6 &&
        std::abs(energy - 0.15625) < 1e-6))
    throw std::runtime_error("incorrect peak range or total reflected energy");
  std::cout << "Strongest return " << peakRange << " m, energy of all returns "
            << 100 * energy << "% of unit impulse\n";

  // A normalization edit applies on the next response write. Hold a copy
  // of the coefficients so the same preset can be installed again.
  const auto revision = rock.bufferRevision();
  if (ctx.writeField(&rock, "normalize", true) != sdk::FieldWriteResult::Ok ||
      !rock.getNormalize() || rock.bufferNormalization() ||
      rock.bufferRevision() != revision)
    throw std::runtime_error("normalization retroactively changed the preset");

  if (ctx.writeField(&rock, "buffer", taps) != sdk::FieldWriteResult::Ok ||
      !rock.bufferNormalization() || rock.bufferRevision() == revision ||
      rock.getBuffer() != taps)
    throw std::runtime_error(
        "could not reinstall the preset with normalization");
  std::cout << "Normalization captured on buffer revision "
            << rock.bufferRevision() << '\n';
  // XML writes the buffer before normalize. Compare the effective flag with
  // the public field and reinstall the coefficients when they diverge.
  auto copy = sdk::parseDocument(sdk::XmlWriter{}.writeDocument(doc),
                                 sdk::Encoding::XML);
  auto &saved =
      dynamic_cast<x3d::nodes::Convolver &>(*copy.scene.defs.at("Cliff"));
  if (saved.getBuffer() != taps || !saved.getNormalize())
    throw std::runtime_error("lost convolver fields");
  std::cout << "Buffer normalization before save " << rock.bufferNormalization()
            << ", after reload " << saved.bufferNormalization();
  if (saved.bufferNormalization() != saved.getNormalize())
    saved.setBuffer(taps);
  if (!saved.bufferNormalization() || saved.getBuffer() != taps)
    throw std::runtime_error("could not restore the response");
  std::cout << ", restored " << saved.bufferNormalization() << '\n';
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Canyon preset failed: " << e.what() << '\n';
  return 1;
}
