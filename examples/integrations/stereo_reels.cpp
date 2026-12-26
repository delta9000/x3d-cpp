// Find the minimum JSON precision that preserves stereo alignment. A review
// station offsets one 24 fps reel slightly to compensate for scanner drift.
#include "x3d/sdk.hpp"
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  const auto edit =
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <ProtoDeclare name="Reel">
      <ProtoInterface>
        <field name="rate" type="SFFloat" accessType="inputOutput" value="1.000125"/>
      </ProtoInterface>
      <ProtoBody>
        <MovieTexture startTime="10.125" stopTime="2010.125">
          <IS><connect nodeField="speed" protoField="rate"/></IS>
        </MovieTexture>
      </ProtoBody>
    </ProtoDeclare>
    <Shape><Appearance><ProtoInstance DEF="Left" name="Reel" containerField="texture"/>
      </Appearance><Box/></Shape>
    <Shape><Appearance><ProtoInstance DEF="Right" name="Reel" containerField="texture">
      <fieldValue name="rate" value="1.00025"/>
    </ProtoInstance></Appearance><Box/></Shape>
    </Scene></X3D>)",
                         sdk::Encoding::XML);
  const auto lead = [&](int digits) {
    sdk::WriterOptions precision;
    precision.significantDigits = digits;
    const auto json = sdk::JsonWriter(precision).writeDocument(edit);
    const auto delivery = sdk::parseDocument(json, sdk::Encoding::JSON);
    const auto frames = [&](const char *eye) {
      const auto &reel = *delivery.scene.defs.at(eye);
      const double start = sdk::readField<double>(reel, "startTime").value();
      const double stop = sdk::readField<double>(reel, "stopTime").value();
      const double speed = sdk::readField<float>(reel, "speed").value();
      if (start != 10.125 || stop != 2010.125)
        throw std::runtime_error("reel timing changed");
      return 24 * (stop - start) * speed;
    };
    return frames("Right") - frames("Left");
  };
  // 125 extra frames per million over a 48,000-frame programme.
  const double coarse = lead(4);
  int digits = 4;
  while (digits < 9 && std::abs(lead(digits) - 6) > .02)
    ++digits;
  const double offset = lead(digits);
  std::cout << "Four digits give " << coarse << " frames lead, " << digits
            << " digits retain " << offset << " frames\n";
  if (coarse != 0 || digits != 7 || !(std::abs(offset - 6) < .02))
    throw std::runtime_error("lost inter-eye compensation");
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
