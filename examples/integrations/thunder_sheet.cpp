// Forecast the attenuation left on a quiet cue after a theatre thunder
// sheet. The host models attack and release as linear dB ramps.
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/DynamicsCompressor.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <AudioDestination>
  <DynamicsCompressor DEF="Effects" description="Thunder sheet" enabled="true"
    channelCountMode="CLAMPED_MAX" channelInterpretation="DISCRETE" gain=".5"
    attack=".01" release=".1" threshold="-20" knee="0" ratio="2"
    startTime="1" pauseTime="1.005" resumeTime=".9" stopTime="1.04" tailTime=".025">
   <MetadataDouble containerField="metadata" name="gap" reference="urn:effects:seconds" value=".025"/>
   <BufferAudioSource startTime="1" stopTime="1.005" numberOfChannels="1" sampleRate="8000" loop="true" buffer="1 -1"/>
  </DynamicsCompressor>
 </AudioDestination></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &fx = dynamic_cast<x3d::nodes::DynamicsCompressor &>(
      *session->scene().defs.at("Effects"));
  const auto &src = dynamic_cast<const x3d::nodes::BufferAudioSource &>(
      *fx.getChildren().at(0));
  double gap =
      dynamic_cast<const x3d::nodes::MetadataDouble &>(*fx.getMetadata())
          .getValue()
          .at(0);
  if (fx.getKnee() != 0 || !fx.getEnabled() || !src.getLoop() ||
      fx.getChannelCountMode() !=
          x3d::core::ChannelCountModeChoices::CLAMPED_MAX ||
      fx.getChannelInterpretation() !=
          x3d::core::ChannelInterpretationChoices::DISCRETE)
    return 1;
  session->tick(1);
  session->tick(1.005);
  if (!fx.getIsPaused() || src.getIsActive())
    return 1;
  auto resume = fx.getPauseTime() + .01;
  if (session->context().writeField(&fx, "resumeTime", resume) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  session->tick(resume);
  session->tick(1.04);
  const double burst = fx.getElapsedTime() - gap;
  const double level = 20 * std::log10(src.getBuffer().front());
  const double target =
      std::max(0., level - fx.getThreshold()) * (1. - 1. / fx.getRatio());
  const double attack = std::min(target, 10 * burst / fx.getAttack());
  const double residual = std::max(0., attack - 10 * gap / fx.getRelease());
  const double required = residual * fx.getRelease() / 10;
  std::cout << fx.X3DTimeDependentNode::getDescription() << ", " << attack
            << " dB cut, peak " << fx.getGain() * std::pow(10., -attack / 20.)
            << " FS, " << residual << " dB remain at cue\n";
  return std::abs(burst - (src.getStopTime() - src.getStartTime())) < 1e-6 &&
                 std::abs(attack - 5) < 1e-6 &&
                 std::abs(residual - 2.5) < 1e-6 &&
                 std::abs(required - fx.getTailTime()) < 1e-6 &&
                 !fx.getIsActive()
             ? 0
             : 1;
}
