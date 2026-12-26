// Audit the occupied bandwidth in an archived festival programme.
#include "x3d/nodes/TransmitterPdu.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <vector>

namespace sdk = x3d::sdk;
int main() {
  const auto log =
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <TransmitterPdu description="Poetry" transmitState="2" frequency="91150000"
        transmitFrequencyBandwidth="200000" power="20"/>
    <TransmitterPdu description="Story tent" transmitState="2" frequency="91000000"
        transmitFrequencyBandwidth="160000" power="30"/>
    <TransmitterPdu description="Dance" transmitState="2" frequency="91300000"
        transmitFrequencyBandwidth="100000" power="20"/>
    <TransmitterPdu description="Standby" transmitState="1" frequency="91000000"
        transmitFrequencyBandwidth="200000" power="40"/>
  </Scene></X3D>)",
                         sdk::Encoding::XML);
  using Radio = x3d::nodes::TransmitterPdu;
  std::vector<const Radio *> active;
  for (const auto &node : log.scene.rootNodes) {
    const auto &tx = dynamic_cast<const Radio &>(*node);
    if (tx.getTransmitState() == 2)
      active.push_back(&tx);
  }
  const auto edge = [](const Radio *tx, int side) {
    return tx->getFrequency() +
           side * 0.5 * tx->getTransmitFrequencyBandwidth();
  };
  int touches = 0, conflicts = 0;
  double overlap = 0, difference = 0;
  for (std::size_t i = 0; i < active.size(); ++i) {
    for (std::size_t j = 0; j < i; ++j) {
      const auto *a = active[i], *b = active[j];
      const double width =
          std::min(edge(a, 1), edge(b, 1)) - std::max(edge(a, -1), edge(b, -1));
      if (width == 0)
        ++touches;
      if (width <= 0)
        continue;
      ++conflicts;
      overlap += width;
      difference = std::abs(a->getPower() - b->getPower());
      std::cout << a->getDescription() << " and " << b->getDescription()
                << " share " << width / 1000 << " kHz with " << difference
                << " dB difference\n";
    }
  }
  return active.size() != 3 || conflicts != 1 || touches != 1 ||
         overlap != 30000 || difference != 10;
}
