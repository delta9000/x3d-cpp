// §28 DIS UDP backend: IEEE 1278.1 v6 round trips for every PDU type the DIS
// nodes use, malformed datagrams, RTP headers, and an EspduTransform writer
// feeding a reader in the same scene through a real UDP socket.
#include "UdpDisNetwork.hpp"

#include "DisSystem.hpp"
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"
#include "x3d/nodes/EspduTransform.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>
#include <vector>

using namespace x3d::runtime;
namespace udp = x3d::runtime::io::dis;

namespace {

dis::Pdu pdu(dis::PduBody body) {
  dis::Pdu p;
  p.exercise = 7;
  p.timestamp = 0x12345679;
  p.body = std::move(body);
  return p;
}

dis::Pdu roundTrip(const dis::Pdu &in) {
  const auto bytes = udp::encodePdu(in);
  auto out = udp::decodePdu(bytes.data(), bytes.size());
  REQUIRE(out.has_value());
  return *out;
}

std::vector<dis::Received> receiveSoon(dis::Channel &c, std::size_t want = 1) {
  std::vector<dis::Received> got;
  for (int i = 0; i < 200 && got.size() < want; ++i) {
    for (auto &r : c.receive()) got.push_back(std::move(r));
    if (got.size() < want) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return got;
}

} // namespace

TEST_CASE("DIS UDP: every PDU type survives an IEEE 1278.1 round trip") {
  dis::EntityStatePdu es;
  es.entity = {1, 2, 3};
  es.forceId = 2;
  es.type = {1, 2, 225, 1, 3, 4, 5};
  es.alternativeType = {1, 1, 222, 2, 0, 0, 0};
  es.linearVelocity = {1.5f, -2, 3};
  es.location = {1000.25, -2000.5, 3.125};
  es.orientation = {0.5f, -0.25f, 1.0f};
  es.deadReckoning = 4;
  es.linearAcceleration = {0.5f, 0, -1};
  es.angularVelocity = {0, 0.1f, 0};
  es.marking = "ELEVENCHARS";
  es.appearance = 0x00800001;
  es.articulation = {dis::ArticulationParameter::articulated(0, 1, 0, 4096, 0.75f), dis::ArticulationParameter::articulated(0, 2, 3, 4097, -1.5f)};
  // An attached part: the 64-bit value is an entity type, carried as-is.
  es.articulation.push_back({1, 0, 0, 4096 + 1, 0x0102000303040506ull});
  CHECK(roundTrip(pdu(es)) == pdu(es));

  dis::FirePdu fire;
  fire.firing = {1, 2, 3};
  fire.target = {4, 5, 6};
  fire.munition = {7, 8, 9};
  fire.event = {1, 2, 42};
  fire.fireMissionIndex = 3;
  fire.location = {1, 2, 3};
  fire.burst = {{2, 2, 225, 1, 1, 0, 0}, 1000, 100, 1, 0};
  fire.velocity = {0, 0, 300};
  fire.range = 1500;
  CHECK(roundTrip(pdu(fire)) == pdu(fire));

  dis::DetonationPdu det;
  det.firing = {1, 2, 3};
  det.target = {4, 5, 6};
  det.munition = {7, 8, 9};
  det.event = {1, 2, 43};
  det.velocity = {1, 2, 3};
  det.location = {10, 20, 30};
  det.burst = fire.burst;
  det.relativeLocation = {0.5f, 0, 0};
  det.result = 5;
  det.articulation = {dis::ArticulationParameter::articulated(0, 0, 0, 1, 2.0f)};
  CHECK(roundTrip(pdu(det)) == pdu(det));

  dis::CollisionPdu col;
  col.issuing = {1, 2, 3};
  col.colliding = {4, 5, 6};
  col.event = {1, 2, 44};
  col.type = 1;
  col.velocity = {3, 0, 0};
  col.mass = 1200;
  col.location = {1, 0, 0};
  CHECK(roundTrip(pdu(col)) == pdu(col));

  dis::CreateEntityPdu create;
  create.originating = {1, 2, 3};
  create.receiving = {65535, 65535, 65535};
  create.requestId = 77;
  CHECK(roundTrip(pdu(create)) == pdu(create));
  dis::RemoveEntityPdu remove;
  remove.originating = {1, 2, 3};
  remove.requestId = 78;
  CHECK(roundTrip(pdu(remove)) == pdu(remove));

  dis::TransmitterPdu tx;
  tx.entity = {1, 2, 3};
  tx.radioId = 4;
  tx.radioType = {7, 1, 225, 2, 1, 300, 0};
  tx.transmitState = 2;
  tx.inputSource = 1;
  tx.antennaLocation = {1, 2, 3};
  tx.relativeAntennaLocation = {0, 0, 1};
  tx.antennaPatternType = 1;
  tx.antennaPatternLength = 2;
  tx.frequency = 243000000;
  tx.transmitFrequencyBandwidth = 25000;
  tx.power = 40;
  tx.modulationSpreadSpectrum = 0;
  tx.modulationMajor = 1;
  tx.modulationDetail = 2;
  tx.modulationSystem = 1;
  tx.cryptoSystem = 3;
  tx.cryptoKeyId = 9;
  tx.lengthOfModulationParameters = 3;
  tx.modulationParameters = {7, 8, 9};
  tx.antennaPattern = {1, 2};
  CHECK(roundTrip(pdu(tx)) == pdu(tx));

  dis::ReceiverPdu rx;
  rx.entity = {1, 2, 3};
  rx.radioId = 5;
  rx.receiverState = 2;
  rx.receivedPower = -60;
  rx.transmitter = {1, 2, 4};
  rx.transmitterRadioId = 4;
  CHECK(roundTrip(pdu(rx)) == pdu(rx));

  dis::SignalPdu sig;
  sig.entity = {1, 2, 3};
  sig.radioId = 4;
  sig.encodingScheme = 4;
  sig.tdlType = 0;
  sig.sampleRate = 8000;
  sig.samples = 4;
  sig.dataLength = 32;
  sig.data = {1, 2, 3, 4};
  CHECK(roundTrip(pdu(sig)) == pdu(sig));
}

// The loopback suite cannot catch a codec that agrees with itself; these pin
// the octets IEEE 1278.1 puts on the wire. An articulated part's 64-bit value
// is a 32-bit float followed by 32 zero bits.
TEST_CASE("DIS UDP: articulation values are a 32-bit float then 32 zero bits on the wire") {
  dis::EntityStatePdu es;
  es.entity = {1, 2, 3};
  es.articulation = {dis::ArticulationParameter::articulated(0, 1, 0, 4096 + 11, 0.75f),
                     dis::ArticulationParameter::articulated(0, 2, 1, 4096 + 12, -1.5f)};
  const auto bytes = udp::encodePdu(pdu(es));
  REQUIRE(bytes.size() == 144 + 2 * 16);
  CHECK(bytes[19] == 2); // articulation count
  const std::vector<std::uint8_t> first(bytes.begin() + 144, bytes.begin() + 160);
  const std::vector<std::uint8_t> second(bytes.begin() + 160, bytes.end());
  // designator, change, part attached to (16), parameter type (32), value (64)
  CHECK(first == std::vector<std::uint8_t>{0, 1, 0, 0, 0x00, 0x00, 0x10, 0x0B, 0x3F, 0x40, 0, 0, 0, 0, 0, 0});
  CHECK(second == std::vector<std::uint8_t>{0, 2, 0, 1, 0x00, 0x00, 0x10, 0x0C, 0xBF, 0xC0, 0, 0, 0, 0, 0, 0});

  // Detonation PDU records start at octet 104.
  dis::DetonationPdu det;
  det.articulation = {dis::ArticulationParameter::articulated(0, 0, 0, 1, 0.75f)};
  const auto db = udp::encodePdu(pdu(det));
  REQUIRE(db.size() == 104 + 16);
  CHECK(db[101] == 1);
  CHECK(std::vector<std::uint8_t>(db.begin() + 112, db.end()) ==
        std::vector<std::uint8_t>{0x3F, 0x40, 0, 0, 0, 0, 0, 0});

  // A peer's octets decode to the float (0.75, -1.5), not a double read of the field.
  auto in = bytes;
  const auto got = udp::decodePdu(in.data(), in.size());
  REQUIRE(got.has_value());
  const auto &b = std::get<dis::EntityStatePdu>(got->body);
  REQUIRE(b.articulation.size() == 2);
  CHECK(b.articulation[0].value() == 0.75f);
  CHECK(b.articulation[1].value() == -1.5f);
  CHECK(b.articulation[1].attachedTo == 1);
  CHECK(b.articulation[1].type == 4096 + 12);

  // A non-finite articulated-part float is zeroed on receive.
  in[152] = 0x7F;
  in[153] = 0xC0; // quiet NaN
  const auto nan = udp::decodePdu(in.data(), in.size());
  REQUIRE(nan.has_value());
  CHECK(std::get<dis::EntityStatePdu>(nan->body).articulation[0].bits == 0);
}

TEST_CASE("DIS UDP: malformed and unread datagrams decode to nothing") {
  dis::EntityStatePdu es;
  es.articulation = {dis::ArticulationParameter::articulated(0, 0, 0, 1, 1.0f), dis::ArticulationParameter::articulated(0, 0, 0, 2, 2.0f)};
  auto bytes = udp::encodePdu(pdu(es));
  CHECK(bytes.size() == 144 + 32);
  // Shorter than the articulation count declares.
  CHECK_FALSE(udp::decodePdu(bytes.data(), bytes.size() - 1).has_value());
  CHECK_FALSE(udp::decodePdu(bytes.data(), 8).has_value());
  // A PDU type the DIS nodes do not read (Data, 20).
  bytes[2] = 20;
  CHECK_FALSE(udp::decodePdu(bytes.data(), bytes.size()).has_value());

  dis::SignalPdu sig;
  sig.data = {1, 2, 3, 4, 5, 6, 7, 8};
  auto sb = udp::encodePdu(pdu(sig));
  CHECK(sb.size() == 32 + 8);
  CHECK_FALSE(udp::decodePdu(sb.data(), sb.size() - 4).has_value());

  // The data field pads to 32 bits; dataLength and the decode ignore the pad.
  dis::SignalPdu odd;
  odd.data = {1, 2, 3, 4, 5};
  const auto ob = udp::encodePdu(pdu(odd));
  CHECK(ob.size() == 32 + 8);
  CHECK(((ob[8] << 8) | ob[9]) == 40);
  CHECK(((ob[28] << 8) | ob[29]) == 40);
  const auto back = udp::decodePdu(ob.data(), ob.size());
  REQUIRE(back.has_value());
  const auto *decoded = std::get_if<dis::SignalPdu>(&back->body);
  REQUIRE(decoded != nullptr);
  CHECK(decoded->data == std::vector<std::uint8_t>{1, 2, 3, 4, 5});
}

TEST_CASE("DIS UDP: a socket carries PDUs, with and without an RTP header") {
  auto net = udp::makeUdpDisNetwork();
  dis::Endpoint plain{"127.0.0.1", 62151, "", 0, false};
  auto a = net->open(plain);
  REQUIRE(a != nullptr);
  dis::EntityStatePdu es;
  es.entity = {1, 2, 3};
  es.location = {5, 6, 7};
  a->send(pdu(es));
  auto got = receiveSoon(*a);
  REQUIRE(got.size() == 1);
  CHECK(got[0].pdu == pdu(es));
  CHECK_FALSE(got[0].rtpHeader);

  dis::Endpoint rtp{"127.0.0.1", 62152, "", 0, true};
  auto b = net->open(rtp);
  REQUIRE(b != nullptr);
  b->send(pdu(es));
  got = receiveSoon(*b);
  REQUIRE(got.size() == 1);
  CHECK(got[0].pdu == pdu(es));
  CHECK(got[0].rtpHeader);

  // Multicast where the host can join a group; the relay is the fallback.
  dis::Endpoint group{"239.255.42.99", 62153, "127.0.0.1", 62153, false};
  if (auto m = net->open(group)) {
    m->send(pdu(es));
    got = receiveSoon(*m);
#if defined(__APPLE__)
    // macOS joins the group but refuses to send (EHOSTUNREACH) for a program
    // without the Local Network permission, as on a CI runner.
    if (got.empty()) {
      MESSAGE("this program may not use the local network");
      return;
    }
#endif
    REQUIRE(got.size() == 1);
    CHECK(got[0].pdu == pdu(es));
  } else {
    MESSAGE("multicast and its relay are unavailable on this host");
  }
}

TEST_CASE("DIS UDP: an EspduTransform writer feeds a reader through the socket") {
  SessionOptions o;
  o.disNetwork = udp::makeUdpDisNetwork();
  const std::string net = "address='127.0.0.1' port='62154' siteID='1' applicationID='2' entityID='3'";
  auto s = RuntimeSession::create(
      x3d::codec::parseDocument("<X3D profile='Full' version='4.0'><Scene>"
                                "<EspduTransform DEF='W' networkMode='networkWriter' writeInterval='0.1' "
                                "translation='4 5 6' marking='UDP' " + net + "/>"
                                "<EspduTransform DEF='R' networkMode='networkReader' readInterval='0.1' " + net + "/>"
                                "</Scene></X3D>"),
      std::move(o));
  s->fullSnapshot();
  auto &r = dynamic_cast<x3d::nodes::EspduTransform &>(*s->document().getScene().defs.at("R"));
  double t = 0;
  for (int i = 0; i < 100 && !r.getIsActive(); ++i) {
    s->tick(t += 0.05);
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  REQUIRE(r.getIsActive());
  CHECK(std::fabs(r.getTranslation().x - 4) < 1e-4f);
  CHECK(std::fabs(r.getTranslation().y - 5) < 1e-4f);
  CHECK(std::fabs(r.getTranslation().z - 6) < 1e-4f);
  CHECK(r.getMarking() == "UDP");
}

TEST_CASE("DIS UDP: Transmitter PDU variable parts are octets on the wire") {
  // The fixed part from the encoder, then a hand-built variable part as
  // IEEE 1278.1 lays it out: 3 modulation-parameter octets, then 5 antenna
  // pattern octets, both lengths in octets.
  dis::TransmitterPdu tx;
  tx.entity = {1, 2, 3};
  tx.radioId = 4;
  tx.frequency = 3.5e9; // above 2^31 Hz
  auto bytes = udp::encodePdu(pdu(tx));
  REQUIRE(bytes.size() == 104);
  CHECK(bytes[70] == 0);
  CHECK(bytes[71] == 0);
  CHECK(bytes[100] == 0);
  bytes[70] = 0;
  bytes[71] = 5;
  bytes[100] = 3;
  for (std::uint8_t b : {0xA1, 0xA2, 0xA3, 0xB1, 0xB2, 0xB3, 0xB4, 0xB5}) bytes.push_back(b);
  bytes[8] = 0;
  bytes[9] = static_cast<std::uint8_t>(bytes.size());
  const auto out = udp::decodePdu(bytes.data(), bytes.size());
  REQUIRE(out.has_value());
  const auto &b = std::get<dis::TransmitterPdu>(out->body);
  CHECK(b.lengthOfModulationParameters == 3);
  CHECK(b.antennaPatternLength == 5);
  CHECK(b.modulationParameters == std::vector<std::uint8_t>{0xA1, 0xA2, 0xA3});
  CHECK(b.antennaPattern == std::vector<std::uint8_t>{0xB1, 0xB2, 0xB3, 0xB4, 0xB5});
  CHECK(b.frequency == doctest::Approx(3.5e9));
  // One octet short of the declared lengths.
  CHECK_FALSE(udp::decodePdu(bytes.data(), bytes.size() - 1).has_value());

  // A writer with only the lengths sends that many zero octets.
  tx.lengthOfModulationParameters = 2;
  tx.antennaPatternLength = 6;
  bytes = udp::encodePdu(pdu(tx));
  CHECK(bytes.size() == 104 + 2 + 6);
  CHECK(bytes[71] == 6);
  CHECK(bytes[100] == 2);
  CHECK(((bytes[8] << 8) | bytes[9]) == static_cast<int>(bytes.size()));
}

TEST_CASE("DIS UDP: out-of-range and non-finite numbers are clamped or zeroed") {
  dis::TransmitterPdu tx;
  for (double hz : {1e30, -5.0, static_cast<double>(NAN), static_cast<double>(INFINITY)}) {
    tx.frequency = hz;
    const auto bytes = udp::encodePdu(pdu(tx));
    const auto out = udp::decodePdu(bytes.data(), bytes.size());
    REQUIRE(out.has_value());
    const double f = std::get<dis::TransmitterPdu>(out->body).frequency;
    CHECK(f >= 0);
    CHECK(f <= 1.8e19);
  }
  dis::EntityStatePdu es;
  es.location = {NAN, 1, INFINITY};
  es.orientation = {NAN, 0, 0};
  es.angularVelocity = {0, -INFINITY, 0};
  const auto bytes = udp::encodePdu(pdu(es));
  const auto out = udp::decodePdu(bytes.data(), bytes.size());
  REQUIRE(out.has_value());
  const auto &b = std::get<dis::EntityStatePdu>(out->body);
  CHECK(b.location == dis::Vec3d{0, 1, 0});
  CHECK(b.orientation == dis::Orientation{0, 0, 0});
  CHECK(b.angularVelocity == dis::Vec3{0, 0, 0});
}

TEST_CASE("DIS UDP: RTP header length counts CSRCs and the extension") {
  std::vector<std::uint8_t> d(64, 0);
  d[0] = 0x80; // V=2
  CHECK(udp::rtpHeaderLength(d.data(), d.size()) == 12);
  d[0] = 0x82; // two CSRCs
  CHECK(udp::rtpHeaderLength(d.data(), d.size()) == 20);
  d[0] = 0x92; // two CSRCs and an extension of 3 words
  d[20 + 2] = 0;
  d[20 + 3] = 3;
  CHECK(udp::rtpHeaderLength(d.data(), d.size()) == 20 + 4 + 12);
  d[0] = 6; // a DIS PDU (protocol version 6)
  CHECK(udp::rtpHeaderLength(d.data(), d.size()) == 0);
  d[0] = 0x9F; // header longer than the datagram
  CHECK(udp::rtpHeaderLength(d.data(), 30) == 0);
}

TEST_CASE("DIS UDP: an Entity State or Detonation with 128 or more articulation records keeps them") {
  for (const int count : {127, 128, 255}) {
    CAPTURE(count);
    std::vector<dis::ArticulationParameter> records;
    for (int i = 0; i < count; ++i)
      records.push_back(dis::ArticulationParameter::articulated(i % 2, i, 2 * i, -i, 0.5f * static_cast<float>(i)));
    dis::EntityStatePdu state;
    state.articulation = records;
    dis::DetonationPdu detonation;
    detonation.articulation = records;
    for (const dis::Pdu &sent : {pdu(state), pdu(detonation)}) {
      auto bytes = udp::encodePdu(sent);
      bytes.resize(bytes.size() + 100, 0xff); // octets after the PDU do not matter
      const auto out = udp::decodePdu(bytes.data(), bytes.size());
      REQUIRE(out.has_value());
      CHECK(*out == sent);
    }
  }
}

TEST_CASE("DIS UDP: a Signal PDU's length and sample count are unsigned") {
  dis::SignalPdu signal;
  signal.data.assign(5000, 7);
  signal.dataLength = 40000;
  signal.samples = 40000;
  signal.sampleRate = 48000;
  const auto bytes = udp::encodePdu(pdu(signal));
  REQUIRE(bytes.size() == 32 + 5000);
  const auto out = udp::decodePdu(bytes.data(), bytes.size());
  REQUIRE(out.has_value());
  CHECK(std::get<dis::SignalPdu>(out->body) == signal);
  CHECK_FALSE(udp::decodePdu(bytes.data(), bytes.size() - 1).has_value());
}

TEST_CASE("DIS UDP: threads open channels of their own on one shared network") {
  // native-host-contract.md, "Sharing callbacks between sessions".
  const auto network = udp::makeUdpDisNetwork();
  std::atomic<int> opened{0};
  std::vector<std::thread> threads;
  for (int k = 0; k < 4; ++k)
    threads.emplace_back([&, k] {
      for (int round = 0; round < 20; ++round) {
        dis::Endpoint endpoint;
        endpoint.address = "127.0.0.1";
        endpoint.port = 42000 + k;
        const auto channel = network->open(endpoint);
        if (!channel) continue;
        ++opened;
        channel->send(pdu(dis::EntityStatePdu{}));
        (void)channel->receive();
      }
    });
  for (auto &thread : threads) thread.join();
  CHECK(opened == 80);
}
