// libFuzzer harness for DIS network input (runtime/io/dis, runtime/events/DisSystem).
//
// The input is a list of datagrams, each after a header of three bytes: a
// control byte and the datagram's length, low byte first. Each datagram goes
// through the UDP backend's decoder, and the PDUs it accepts reach a scene with
// a DISEntityManager and a reader of every kind. A control byte with bit 0 set
// ticks the scene after the datagram; the other bits say how far.
//
// Besides crashes and sanitizer reports, a run fails when a decoded PDU does
// not survive being encoded and decoded again, or when an entity's transform is
// not finite.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "UdpDisNetwork.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/EspduTransform.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/sdk.hpp"

namespace {

namespace dis = x3d::runtime::dis;
namespace udp = x3d::runtime::io::dis;

const dis::Endpoint kEndpoint{"239.1.2.3", 62040, "", 0, false};

const std::string kScene = [] {
  const std::string net = " address='239.1.2.3' port='62040'";
  const std::string reader = " networkMode='networkReader' readInterval='0.05' siteID='1' applicationID='1' entityID='1'" + net;
  return "<X3D profile='Full' version='4.0'><Scene><Group DEF='G'/><DISEntityManager DEF='M'" + net +
         "><DISEntityTypeMapping kind='1' url='\"model.x3d\"'/></DISEntityManager>"
         "<EspduTransform DEF='A'" + reader + "/><EspduTransform DEF='B' geoCoords='10 20 100'" + reader +
         "/><TransmitterPdu" + reader + "/><ReceiverPdu" + reader + "/><SignalPdu" + reader + "/>"
         "<ROUTE fromNode='M' fromField='addedEntities' toNode='G' toField='addChildren'/>"
         "<ROUTE fromNode='M' fromField='removedEntities' toNode='G' toField='removeChildren'/></Scene></X3D>";
}();

[[noreturn]] void fail(const char *what) {
  std::fprintf(stderr, "dis_fuzz: %s\n", what);
  std::abort();
}

void checkRoundTrip(const dis::Pdu &pdu) {
  // The writer caps these two below what the wire can hold.
  if (const auto *t = std::get_if<dis::TransmitterPdu>(&pdu.body);
      t && (t->frequency > 1.8e19 || t->antennaPattern.size() > 8192))
    return;
  const auto bytes = udp::encodePdu(pdu);
  const auto again = udp::decodePdu(bytes.data(), bytes.size());
  if (!again || !(*again == pdu)) fail("a PDU changed when it was encoded and decoded");
}

void checkFinite(const x3d::nodes::X3DNode *node) {
  const auto *e = dynamic_cast<const x3d::nodes::EspduTransform *>(node);
  if (!e) return;
  const auto t = e->getTranslation();
  const auto r = e->getRotation();
  const auto g = e->getGeoCoords();
  for (const double v : {double{t.x}, double{t.y}, double{t.z}, double{r.x}, double{r.y}, double{r.z},
                         double{r.angle}, g.x, g.y, g.z})
    if (!std::isfinite(v)) fail("an entity's transform is not finite");
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  const auto network = std::make_shared<dis::LoopbackNetwork>();
  x3d::runtime::SessionOptions options;
  options.disNetwork = network;
  options.disOptions.maxEntities = 8;
  options.disOptions.maxNewEntities = 2;
  options.disOptions.maxLog = 32;
  options.inlineResolver = [](const auto &, const auto &) {
    return std::make_shared<x3d::runtime::Scene>(
        x3d::codec::parseDocument("<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>").getScene());
  };
  const auto session = x3d::runtime::RuntimeSession::create(x3d::codec::parseDocument(kScene), std::move(options));
  const auto &defs = session->document().getScene().defs;
  const auto *group = dynamic_cast<const x3d::nodes::Group *>(defs.at("G").get());
  double now = 0;
  const auto tick = [&](double step) {
    session->tick(now += step);
    (void)session->delta();
    checkFinite(defs.at("A").get());
    checkFinite(defs.at("B").get());
    for (const auto &entity : group->getChildren()) checkFinite(entity.get());
  };
  tick(0.05);
  while (size >= 3) {
    const std::uint8_t control = data[0];
    const std::size_t length = std::min<std::size_t>(data[1] | (data[2] << 8), size - 3);
    data += 3;
    size -= 3;
    const std::size_t rtp = udp::rtpHeaderLength(data, length);
    if (const auto pdu = udp::decodePdu(data + rtp, length - rtp)) {
      checkRoundTrip(*pdu);
      network->inject(kEndpoint, *pdu, rtp > 0);
    }
    if (control & 1) tick(0.05 * (1 + (control >> 1)));
    data += length;
    size -= length;
  }
  tick(0.05);
  tick(0.05);
  return 0;
}
