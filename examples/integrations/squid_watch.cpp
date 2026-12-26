// Credit a squid census only for the time a camera is available. Its slot
// runs from 10 to 18 seconds. A maintenance pause was cancelled before use.
#include "x3d/sdk.hpp"

#include <any>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto record = [](double ready, double credit) {
    double seconds = 0;
    int edges = 0;
    auto post = sdk::RuntimeSession::create(sdk::parseDocument(
        R"(<X3D profile="Full" version="4.1"><Scene>
        <TimeSensor DEF="Slot" description="Squid census" enabled="false"
          startTime="10" cycleInterval="8" pauseTime="11" resumeTime="12"/>
      </Scene></X3D>)",
        sdk::Encoding::XML));
    auto &ctx = post->context();
    const auto window = post->scene().defs.at("Slot");
    ctx.observe(window.get(), "isActive", [&](const auto &event) {
      ++edges;
      seconds += std::any_cast<bool>(event.value) ? -event.time : event.time;
    });
    post->tick(0);
    post->tick(10);
    if (ctx.writeField(window.get(), "enabled", true) !=
        sdk::FieldWriteResult::Ok)
      return false;
    post->tick(ready);
    if (sdk::readField<bool>(*window, "isPaused").value() ||
        sdk::readField<bool>(*window, "isActive").value() != (ready < 18))
      return false;
    if (ready < 18)
      post->tick(18);
    post->tick(20);
    const double elapsed =
        sdk::readField<double>(*window, "elapsedTime").value();
    std::cout << "Ready at " << ready << " s, slot clock " << elapsed
              << " s, credited exposure " << seconds << " s\n";
    // A one-shot first enabled after its end produces no activation at all.
    return seconds == credit && edges == (credit > 0 ? 2 : 0) &&
           (credit == 0 || elapsed == 8);
  };
  return !(record(10, 8) && record(13, 5) && record(19, 0));
}
