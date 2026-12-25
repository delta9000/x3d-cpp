// §28 DIS: mode flags, writers, readers with dead reckoning, the radio PDU
// nodes, DISEntityManager, EspduTransform as a transform, and the geometry
// helpers, over the in-process LoopbackNetwork.
#include "AssetDocumentResolvers.hpp"
#include "DisMath.hpp"
#include "DisSystem.hpp"
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"

#include "x3d/nodes/DISEntityManager.hpp"
#include "x3d/nodes/EspduTransform.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/ReceiverPdu.hpp"
#include "x3d/nodes/SignalPdu.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/TransmitterPdu.hpp"

#include <cmath>
#include <limits>
#include <memory>
#include <string>

using namespace x3d::runtime;
using x3d::core::SFRotation;
using x3d::core::SFVec3f;

namespace {

const dis::Endpoint kEndpoint{"239.1.2.3", 62040, "", 0, false};

struct World {
  std::shared_ptr<dis::LoopbackNetwork> net = std::make_shared<dis::LoopbackNetwork>();
  std::unique_ptr<RuntimeSession> s;
  double t = 0;
  explicit World(const std::string &body, bool network = true) {
    SessionOptions o;
    if (network) o.disNetwork = net;
    s = RuntimeSession::create(x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>"), std::move(o));
    s->fullSnapshot();
    s->tick(t);
  }
  void run(double seconds, double step = 0.05) {
    for (double end = t + seconds - 1e-9; t < end;) {
      t += step;
      s->tick(t);
    }
  }
  template <class T> T &def(const std::string &name) {
    auto *n = dynamic_cast<T *>(s->document().getScene().defs.at(name).get());
    REQUIRE(n != nullptr);
    return *n;
  }
  template <class T> std::vector<T> sent() const {
    std::vector<T> out;
    for (const auto &p : net->sent(kEndpoint))
      if (const auto *b = std::get_if<T>(&p.body)) out.push_back(*b);
    return out;
  }
};

const std::string kNet = "address='239.1.2.3' port='62040'";

dis::Pdu pdu(dis::PduBody body) {
  dis::Pdu p;
  p.body = std::move(body);
  return p;
}

bool near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) < eps; }
bool near(const SFVec3f &a, const SFVec3f &b, float eps = 1e-3f) {
  return near(a.x, b.x, eps) && near(a.y, b.y, eps) && near(a.z, b.z, eps);
}

} // namespace

TEST_CASE("DIS: geometry helpers") {
  // §28.3.3: X3D (x, y, z) is DIS (x, -z, y).
  const dis::Vec3d d = dis::toDis(1, 2, 3);
  CHECK(d == dis::Vec3d{1, -3, 2});
  CHECK(dis::fromDis(d) == dis::Vec3d{1, 2, 3});
  // A yaw of 90 degrees about X3D +Y is a rotation about DIS +z.
  const dis::Orientation o = dis::eulerOfX3dRotation(0, 1, 0, 1.5707963);
  CHECK(near(o.psi, 1.5707963f));
  CHECK(near(o.theta, 0));
  CHECK(near(o.phi, 0));
  const auto back = dis::x3dRotationOfEuler({0.3f, -0.4f, 0.5f});
  const dis::Orientation again = dis::eulerOfX3dRotation(back[0], back[1], back[2], back[3]);
  CHECK(near(again.psi, 0.3f));
  CHECK(near(again.theta, -0.4f));
  CHECK(near(again.phi, 0.5f));

  dis::EntityStatePdu s;
  s.location = {10, 0, 0};
  s.linearVelocity = {2, 0, 0};
  s.linearAcceleration = {0, 1, 0};
  s.deadReckoning = 2; // FPW: constant velocity, acceleration ignored
  CHECK(dis::deadReckon(s, 3).location == dis::Vec3d{16, 0, 0});
  s.deadReckoning = 5; // FVW
  CHECK(dis::deadReckon(s, 2).location == dis::Vec3d{14, 2, 0});
  s.deadReckoning = 1; // static
  CHECK(dis::deadReckon(s, 2).location == dis::Vec3d{10, 0, 0});
  // RVB: a body circling at angular rate w with speed v traces a circle of radius v / w.
  s = {};
  s.deadReckoning = 8;
  s.linearVelocity = {1, 0, 0};
  s.angularVelocity = {0, 0, 1};
  const auto half = dis::deadReckon(s, 3.14159265);
  CHECK(std::fabs(half.location.x) < 1e-6);
  CHECK(std::fabs(half.location.y - 2.0) < 1e-6);
  CHECK(near(std::fabs(half.orientation.psi), 3.14159265f));
}

TEST_CASE("DIS: a received timestamp becomes the scene time nearest its arrival") {
  // 2^31 - 1 units per hour in the upper 31 bits; the low bit marks absolute time.
  CHECK(dis::secondsPastHour(DisSystem::disTimestamp(900)) == doctest::Approx(900).epsilon(1e-6));
  CHECK(dis::secondsPastHour(0xFFFFFFFEu) == doctest::Approx(3600).epsilon(1e-6));
  CHECK(dis::secondsPastHour(DisSystem::disTimestamp(900) | 1u) ==
        doctest::Approx(900).epsilon(1e-6));
  const auto at = [](double sent, double arrival) {
    return dis::pduSceneTime(DisSystem::disTimestamp(sent), arrival);
  };
  CHECK(at(900, 12.25) == doctest::Approx(900).epsilon(1e-6));
  CHECK(at(900, 7200 + 905) == doctest::Approx(8100).epsilon(1e-6));
  // Across the hour: stamped at 59:59.5, arriving at 00:00.2 of the next hour.
  CHECK(at(3599.5, 3600.2) == doctest::Approx(3599.5).epsilon(1e-6));
  // Stamped at 00:00.1, arriving at 59:59.9 (the sender's clock runs ahead).
  CHECK(at(0.1, 3599.9) == doctest::Approx(3600.1).epsilon(1e-6));
}

TEST_CASE("DIS: mode flags follow networkMode") {
  World w("<EspduTransform DEF='E' networkMode='standAlone'/>", false);
  auto &e = w.def<x3d::nodes::EspduTransform>("E");
  CHECK(e.getIsStandAlone());
  CHECK_FALSE(e.getIsNetworkReader());
  CHECK_FALSE(e.getIsNetworkWriter());
  e.setNetworkMode(x3d::core::NetworkModeChoices::NETWORKWRITER);
  w.run(0.1);
  CHECK_FALSE(e.getIsStandAlone());
  CHECK(e.getIsNetworkWriter());
}

TEST_CASE("DIS: an EspduTransform writer sends its state and events") {
  World w("<EspduTransform DEF='E' networkMode='networkWriter' " + kNet +
          " siteID='1' applicationID='2' entityID='3' writeInterval='0.5' translation='1 2 3'"
          " rotation='0 1 0 1.5707963' linearVelocity='4 0 0' deadReckoning='2' marking='TANK'"
          " entityKind='1' entityDomain='1' entityCountry='225' forceID='2'/>");
  auto &e = w.def<x3d::nodes::EspduTransform>("E");
  REQUIRE(w.sent<dis::CreateEntityPdu>().size() == 1);
  auto states = w.sent<dis::EntityStatePdu>();
  REQUIRE(states.size() == 1);
  const auto &es = states[0];
  CHECK(es.entity == dis::EntityId{1, 2, 3});
  CHECK(es.location == dis::Vec3d{1, -3, 2});
  CHECK(near(es.orientation.psi, 1.5707963f));
  CHECK(es.linearVelocity == dis::Vec3{4, 0, 0});
  CHECK(es.deadReckoning == 2);
  CHECK(es.marking == "TANK");
  CHECK(es.type.country == 225);
  CHECK(es.forceId == 2);
  w.run(1.0);
  CHECK(w.sent<dis::EntityStatePdu>().size() == 3); // every writeInterval

  // Articulation input: the value lands in the array and its change indicator counts.
  REQUIRE(w.s->context().writeField(&e, "set_articulationParameterValue1", std::any(x3d::core::SFFloat{0.75f})) ==
          FieldWriteResult::Ok);
  w.run(0.5);
  const auto last = w.sent<dis::EntityStatePdu>().back();
  REQUIRE(last.articulation.size() == 2);
  CHECK(last.articulation[1].value() == 0.75f);
  CHECK(last.articulation[1].bits == 0x3F40000000000000ull); // the float, then 32 zero bits
  CHECK(last.articulation[1].changeIndicator == 1);
  CHECK(e.getArticulationParameterValue1_changed() == doctest::Approx(0.75)); // §28.3.3 output
  // The indicator is a byte: any SFInt32 the scene holds counts on from its low byte.
  REQUIRE(w.s->context().writeField(&e, "articulationParameterChangeIndicatorArray",
                                    std::any(x3d::core::MFInt32{0, std::numeric_limits<int>::max()})) ==
          FieldWriteResult::Ok);
  REQUIRE(w.s->context().writeField(&e, "set_articulationParameterValue1", std::any(x3d::core::SFFloat{0.5f})) ==
          FieldWriteResult::Ok);
  CHECK(e.getArticulationParameterChangeIndicatorArray().at(1) == 0);

  // Events: fired1, a detonation result and a collision type.
  e.setMunitionStartPoint({0, 0, 0});
  e.setMunitionEndPoint({0, 0, -10});
  e.setFiringRange(10);
  REQUIRE(w.s->context().writeField(&e, "fired1", std::any(x3d::core::SFBool{true})) == FieldWriteResult::Ok);
  w.run(0.05);
  auto fires = w.sent<dis::FirePdu>();
  REQUIRE(fires.size() == 1);
  CHECK(fires[0].firing == dis::EntityId{1, 2, 3});
  CHECK(fires[0].event.entity == 1);
  CHECK(fires[0].range == doctest::Approx(10));
  CHECK(e.getFiredTime() > 0);
  CHECK(e.getEventNumber() == 1);
  REQUIRE(w.s->context().writeField(&e, "detonationResult", std::any(x3d::core::SFInt32{5})) == FieldWriteResult::Ok);
  w.run(0.05);
  REQUIRE(w.sent<dis::DetonationPdu>().size() == 1);
  CHECK(w.sent<dis::DetonationPdu>()[0].result == 5);
  CHECK(e.getIsDetonated());
  REQUIRE(w.s->context().writeField(&e, "collisionType", std::any(x3d::core::SFInt32{1})) == FieldWriteResult::Ok);
  w.run(0.05);
  REQUIRE(w.sent<dis::CollisionPdu>().size() == 1);
  CHECK(e.getIsCollided());
  CHECK(e.getEventNumber() == 3);

  // Leaving networkWriter removes the entity.
  e.setNetworkMode(x3d::core::NetworkModeChoices::STANDALONE);
  w.run(0.05);
  CHECK(w.sent<dis::RemoveEntityPdu>().size() == 1);
}

TEST_CASE("DIS: an EspduTransform reader follows PDUs and dead-reckons between them") {
  World w("<EspduTransform DEF='E' networkMode='networkReader' " + kNet +
          " siteID='1' applicationID='2' entityID='3' readInterval='0.1'>"
          "<Transform DEF='C' translation='0 1 0'/></EspduTransform>");
  auto &e = w.def<x3d::nodes::EspduTransform>("E");
  CHECK(e.getIsNetworkReader());
  CHECK_FALSE(e.getIsActive());
  dis::EntityStatePdu es;
  es.entity = {1, 2, 3};
  es.location = {5, -6, 7}; // X3D (5, 7, 6)
  es.orientation = dis::eulerOfX3dRotation(0, 1, 0, 0.5);
  es.linearVelocity = {1, 0, 0};
  es.deadReckoning = 2;
  es.marking = "ALPHA";
  es.articulation = {dis::ArticulationParameter::articulated(0, 0, 0, 4096 + 11, 0.25f)};
  dis::EntityStatePdu other = es;
  other.entity = {1, 2, 4}; // another entity: ignored
  other.location = {100, 0, 0};
  w.net->inject(kEndpoint, pdu(other));
  dis::Pdu stamped = pdu(es);
  stamped.timestamp = DisSystem::disTimestamp(900); // the sender's clock: 15 minutes past the hour
  w.net->inject(kEndpoint, stamped);
  w.run(0.1);
  CHECK(e.getIsActive());
  // timestamp is the PDU's own (900 s past the hour), not its arrival tick
  // (0.05); read at 0.1 and dead-reckoned from its arrival.
  CHECK(e.getTimestamp() == doctest::Approx(900).epsilon(1e-6));
  CHECK(near(e.getTranslation(), {5.05f, 7, 6}));
  CHECK(near(e.getRotation().angle, 0.5f));
  CHECK(e.getMarking() == "ALPHA");
  CHECK(e.getArticulationParameterCount() == 1);
  CHECK(near(e.getArticulationParameterValue0_changed(), 0.25f));
  CHECK(e.getLinearVelocity() == SFVec3f{1, 0, 0});
  // The child sits in the entity's frame.
  const auto child = w.s->context().worldTransform(&w.def<x3d::nodes::Transform>("C")).transformPoint({0, 0, 0});
  CHECK(near(child.y, 8.0f));
  CHECK(near(child.x, 5.05f));

  // FPW dead reckoning moves the entity along +x between PDUs.
  w.run(1.0);
  CHECK(near(e.getTranslation().x, 6.0f, 0.06f));

  // A Fire, a Detonation and a Collision PDU from the entity.
  dis::FirePdu fire;
  fire.firing = {1, 2, 3};
  fire.range = 50;
  fire.event = {1, 2, 9};
  w.net->inject(kEndpoint, pdu(fire));
  dis::DetonationPdu det;
  det.firing = {1, 2, 3};
  det.location = {1, 2, 3};
  det.result = 4;
  det.event = {1, 2, 10};
  w.net->inject(kEndpoint, pdu(det));
  dis::CollisionPdu col;
  col.issuing = {1, 2, 3};
  col.type = 1;
  col.event = {1, 2, 11};
  w.net->inject(kEndpoint, pdu(col));
  w.run(0.1);
  CHECK(e.getFired1());
  CHECK(e.getFiringRange() == doctest::Approx(50));
  CHECK(e.getEventNumber() == 11); // the latest event
  CHECK(e.getIsDetonated());
  CHECK(e.getDetonationResult() == 4);
  CHECK(near(e.getDetonationLocation(), {1, 3, -2}));
  CHECK(e.getIsCollided());
  CHECK(e.getCollisionType() == 1);

  // Silence longer than the 12 s entity timeout: inactive.
  w.run(11.0);
  CHECK(e.getIsActive());
  w.run(1.2);
  CHECK_FALSE(e.getIsActive());
  // An inactive entity holds its last placement: no more dead reckoning.
  const SFVec3f held = e.getTranslation();
  w.run(1.0);
  CHECK(near(e.getTranslation(), held));
}

TEST_CASE("DIS: a writer and a reader in one scene, and readInterval 0") {
  World w("<EspduTransform DEF='W' networkMode='networkWriter' " + kNet +
          " siteID='7' applicationID='8' entityID='9' writeInterval='0.1' translation='3 4 5'/>"
          "<EspduTransform DEF='R' networkMode='networkReader' " + kNet +
          " siteID='7' applicationID='8' entityID='9'/>"
          "<EspduTransform DEF='Off' networkMode='networkReader' " + kNet +
          " siteID='7' applicationID='8' entityID='9' readInterval='0'/>");
  w.run(0.3);
  CHECK(near(w.def<x3d::nodes::EspduTransform>("R").getTranslation(), {3, 4, 5}));
  CHECK(w.def<x3d::nodes::EspduTransform>("R").getIsActive());
  CHECK_FALSE(w.def<x3d::nodes::EspduTransform>("Off").getIsActive());
  w.def<x3d::nodes::EspduTransform>("W").setTranslation({-1, 0, 0});
  w.run(0.3);
  CHECK(near(w.def<x3d::nodes::EspduTransform>("R").getTranslation(), {-1, 0, 0}));
}

TEST_CASE("DIS: TransmitterPdu, ReceiverPdu and SignalPdu") {
  World w("<TransmitterPdu DEF='TX' networkMode='networkWriter' " + kNet +
          " siteID='1' applicationID='1' entityID='5' radioID='2' writeInterval='0.5' frequency='121500000'"
          " transmitState='2' power='10' antennaLocation='1 2 3' cryptoKeyID='7'/>"
          "<TransmitterPdu DEF='TXR' networkMode='networkReader' " + kNet +
          " siteID='1' applicationID='1' entityID='5' radioID='2'/>"
          "<ReceiverPdu DEF='RX' networkMode='networkReader' " + kNet +
          " siteID='1' applicationID='1' entityID='6' radioID='1'/>"
          "<SignalPdu DEF='SG' networkMode='networkReader' " + kNet +
          " siteID='1' applicationID='1' entityID='6' radioID='1'/>");
  w.run(0.1);
  auto tx = w.sent<dis::TransmitterPdu>();
  REQUIRE(!tx.empty());
  CHECK(tx[0].frequency == doctest::Approx(121500000.0));
  CHECK(tx[0].transmitState == 2);
  CHECK(tx[0].antennaLocation == dis::Vec3d{1, 2, 3}); // the field is in DIS axes (§28.3.6)
  auto &txr = w.def<x3d::nodes::TransmitterPdu>("TXR");
  CHECK(txr.getIsActive());
  CHECK(txr.getTransmitState() == 2);
  CHECK(txr.getCryptoKeyID() == 7);
  CHECK(near(txr.getAntennaLocation(), {1, 2, 3}));

  dis::ReceiverPdu rx;
  rx.entity = {1, 1, 6};
  rx.radioId = 1;
  rx.receiverState = 2;
  rx.receivedPower = -40;
  rx.transmitter = {1, 1, 5};
  rx.transmitterRadioId = 2;
  w.net->inject(kEndpoint, pdu(rx));
  dis::SignalPdu sg;
  sg.entity = {1, 1, 6};
  sg.radioId = 1;
  sg.encodingScheme = 4;
  sg.sampleRate = 8000;
  sg.dataLength = 32;
  sg.samples = 2;
  sg.data = {1, 2, 3, 4};
  w.net->inject(kEndpoint, pdu(sg), true);
  w.run(0.1);
  auto &r = w.def<x3d::nodes::ReceiverPdu>("RX");
  CHECK(r.getReceiverState() == 2);
  CHECK(r.getReceivedPower() == doctest::Approx(-40));
  CHECK(r.getTransmitterEntityID() == 5);
  CHECK(r.getTransmitterRadioID() == 2);
  auto &g = w.def<x3d::nodes::SignalPdu>("SG");
  CHECK(g.getSampleRate() == 8000);
  CHECK(g.getData() == x3d::core::MFInt32{1, 2, 3, 4});
  CHECK(g.getIsRtpHeaderHeard());

  // The newest PDU decides, also when both kinds come between two reads.
  w.net->inject(kEndpoint, pdu(sg), true);
  w.net->inject(kEndpoint, pdu(sg), false);
  w.run(0.1);
  CHECK_FALSE(g.getIsRtpHeaderHeard());
  w.net->inject(kEndpoint, pdu(sg), true);
  w.run(0.1);
  CHECK(g.getIsRtpHeaderHeard());
}

TEST_CASE("DIS: DISEntityManager adds and removes entities with the most specific mapping") {
  World w("<Group DEF='G'/>"
          "<DISEntityManager DEF='M' " + kNet + ">"
          "<DISEntityTypeMapping url='\"generic.x3d\"' kind='1'/>"
          "<DISEntityTypeMapping url='\"tank.x3d\"' kind='1' domain='1' country='225' "
          "load='false' autoRefresh='2' autoRefreshTimeLimit='9'/>"
          "<DISEntityTypeMapping url='\"plane.x3d\"' kind='1' domain='2'/>"
          "</DISEntityManager>"
          "<ROUTE fromNode='M' fromField='addedEntities' toNode='G' toField='addChildren'/>"
          "<ROUTE fromNode='M' fromField='removedEntities' toNode='G' toField='removeChildren'/>");
  auto &m = w.def<x3d::nodes::DISEntityManager>("M");
  auto &g = w.def<x3d::nodes::Group>("G");
  dis::EntityStatePdu es;
  es.entity = {3, 4, 5};
  es.type = {1, 1, 225, 1, 2, 0, 0};
  es.location = {10, 0, 0};
  es.linearVelocity = {1, 0, 0};
  es.deadReckoning = 2;
  es.linearAcceleration = {0, 0, 2};
  es.articulation = {dis::ArticulationParameter::articulated(0, 1, 0, 4096 + 11, 0.25f)};
  dis::Pdu first = pdu(es);
  first.timestamp = DisSystem::disTimestamp(30) | 1u; // an absolute timestamp: the low bit does not change the time
  w.net->inject(kEndpoint, first);
  w.run(0.1);
  REQUIRE(m.getAddedEntities().size() == 1);
  REQUIRE(g.getChildren().size() == 1);
  auto *entity = dynamic_cast<x3d::nodes::EspduTransform *>(g.getChildren()[0].get());
  REQUIRE(entity != nullptr);
  CHECK(entity->getEntityID() == 5);
  CHECK(entity->getNetworkMode() == x3d::core::NetworkModeChoices::NETWORKREADER);
  REQUIRE(entity->getChildren().size() == 1);
  auto *model = dynamic_cast<x3d::nodes::Inline *>(entity->getChildren()[0].get());
  REQUIRE(model != nullptr);
  CHECK(model->getUrl() == x3d::core::MFString{"tank.x3d"});
  CHECK_FALSE(model->getLoad());
  CHECK(model->getAutoRefresh() == doctest::Approx(2.0));
  CHECK(model->getAutoRefreshTimeLimit() == doctest::Approx(9.0));
  CHECK(near(entity->getTranslation(), {10, 0, 0}, 0.11f)); // dead-reckoned since arrival
  // Everything else its first PDU carries is there before the next heartbeat.
  CHECK(near(entity->getLinearAcceleration(), {0, 2, 0}));
  CHECK(entity->getArticulationParameterCount() == 1);
  CHECK(entity->getArticulationParameterTypeArray() == x3d::core::MFInt32{4096 + 11});
  CHECK(entity->getArticulationParameterChangeIndicatorArray() == x3d::core::MFInt32{1});
  CHECK(entity->getArticulationParameterArray() == x3d::core::MFFloat{0.25f});
  // The created entity follows later PDUs and dead-reckons.
  w.run(0.5);
  CHECK(entity->getIsActive());
  CHECK(entity->getTimestamp() == doctest::Approx(30).epsilon(1e-6)); // its first PDU's timestamp
  CHECK(entity->getTranslation().x > 10.3f);
  CHECK(near(entity->getArticulationParameterValue0_changed(), 0.25f));
  es.location = {20, 0, 0};
  w.net->inject(kEndpoint, pdu(es));
  w.run(0.1);
  CHECK(entity->getTranslation().x == doctest::Approx(20.0f).epsilon(0.02));

  // A second entity with no specific match uses the generic mapping; a
  // RemoveEntity PDU removes the first; silence removes the second.
  dis::EntityStatePdu truck = es;
  truck.entity = {3, 4, 6};
  truck.type = {1, 3, 0, 0, 0, 0, 0};
  w.net->inject(kEndpoint, pdu(truck));
  w.run(0.1);
  REQUIRE(g.getChildren().size() == 2);
  auto *second = dynamic_cast<x3d::nodes::EspduTransform *>(g.getChildren()[1].get());
  REQUIRE(second != nullptr);
  CHECK(dynamic_cast<x3d::nodes::Inline *>(second->getChildren()[0].get())->getUrl() ==
        x3d::core::MFString{"generic.x3d"});
  dis::RemoveEntityPdu rm;
  rm.originating = {9, 9, 9}; // a simulation manager
  rm.receiving = {3, 4, 5};   // the entity removed
  w.net->inject(kEndpoint, pdu(rm));
  w.run(0.1);
  REQUIRE(m.getRemovedEntities().size() == 1);
  CHECK(m.getRemovedEntities()[0].get() == entity);
  CHECK(g.getChildren().size() == 1);
  w.run(12.5);
  CHECK(g.getChildren().empty());
}

TEST_CASE("DIS: a mapped Inline loads the tenth URL in its authoring scope") {
  namespace codec = x3d::codec;
  using extract::AssetKind;
  using extract::AssetResult;
  const std::string base = "memory://exercise";
  const std::string directory = base + "/sector";
  std::vector<std::string> expected;
  std::string candidates = "&quot;manager.x3d&quot;";
  for (int position = 2; position <= 10; ++position) {
    const std::string name = "model-" + std::to_string(position) + ".x3d";
    candidates += " &quot;" + name + "&quot;";
    expected.push_back(directory + "/" + name);
  }
  const std::string manager = "<X3D version='4.0' profile='Immersive'>"
      "<head><component name='DIS' level='2'/></head><Scene><Group DEF='Entities'/>"
      "<DISEntityManager DEF='Manager' " + kNet + "><DISEntityTypeMapping kind='1' url='" +
      candidates + "'/></DISEntityManager>"
      "<ROUTE fromNode='Manager' fromField='addedEntities' toNode='Entities' toField='addChildren'/>"
      "<ROUTE fromNode='Manager' fromField='removedEntities' toNode='Entities' toField='removeChildren'/>"
      "</Scene></X3D>";
  const std::string incompatible = "<X3D version='4.0' profile='Full'><Scene/></X3D>";
  const std::string model = "<X3D version='4.0' profile='Immersive'>"
      "<Scene><Shape><Box/></Shape></Scene></X3D>";
  std::vector<std::string> fetched;
  const auto loaders = codec::assetResolversFrom([&](const std::string &url, AssetKind kind) {
    CHECK(kind == AssetKind::Inline);
    fetched.push_back(url);
    if (url == directory + "/manager.x3d") return AssetResult::makeReady({manager.begin(), manager.end()});
    if (url == expected.front()) return AssetResult::makeReady({incompatible.begin(), incompatible.end()});
    if (url == expected.back()) return AssetResult::makeReady({model.begin(), model.end()});
    return AssetResult::makeFailed();
  });
  auto doc = codec::parseDocument(
      R"(<X3D version="4.0" profile="Full"><Scene><Inline url='"sector/manager.x3d"'/></Scene></X3D>)",
      codec::Encoding::XML, base, loaders.proto, loaders.inlineScene);
  REQUIRE(fetched == std::vector<std::string>{directory + "/manager.x3d"});
  fetched.clear();
  SessionOptions options;
  auto network = std::make_shared<dis::LoopbackNetwork>();
  options.disNetwork = network;
  options.inlineResolver = loaders.inlineScene;
  options.baseUrl = base;
  auto session = RuntimeSession::create(std::move(doc), options);
  session->tick(0);
  dis::EntityStatePdu state;
  state.entity = {3, 4, 5};
  state.type = {1, 0, 0, 0, 0, 0, 0};
  network->inject(kEndpoint, pdu(state));
  session->tick(0.05);
  session->tick(0.10);
  CHECK(fetched == expected);
  CHECK(session->fullSnapshot().added.size() == 1);
  CHECK(std::ranges::any_of(session->document().inlineWarnings, [](const auto &warning) {
    return warning.resource.reason == extract::ResourceDiagnostic::Reason::CapabilityMismatch &&
           warning.resource.url == "model-2.x3d";
  }));

  dis::RemoveEntityPdu removal;
  removal.receiving = state.entity;
  network->inject(kEndpoint, pdu(removal));
  session->tick(0.15);
  CHECK(session->fullSnapshot().added.empty());
  CHECK(fetched == expected);
}

TEST_CASE("DIS: readers that do not read keep no PDUs, and the buffer is capped") {
  World w("<EspduTransform DEF='Off' networkMode='networkReader' " + kNet +
          " siteID='1' applicationID='2' entityID='3' readInterval='0'/>"
          "<EspduTransform DEF='Slow' networkMode='networkReader' address='239.1.2.4' port='62040'"
          " siteID='1' applicationID='2' entityID='3' readInterval='1000'/>");
  auto dis = w.s->context().findSystem<DisSystem>();
  REQUIRE(dis != nullptr);
  const dis::Endpoint slow{"239.1.2.4", 62040, "", 0, false};
  dis::EntityStatePdu es;
  es.entity = {1, 2, 3};
  for (int i = 0; i < 50; ++i) {
    for (int j = 0; j < 200; ++j) {
      w.net->inject(kEndpoint, pdu(es));
      w.net->inject(slow, pdu(es));
    }
    w.run(0.05);
  }
  // readInterval 0 reads nothing and holds nothing; a slow reader holds at most maxLog.
  CHECK(dis->bufferedPdus() <= dis->options().maxLog);
  CHECK(dis->bufferedPdus() >= dis->options().maxLog - 200);
}

TEST_CASE("DIS: options cap entities, filter the exercise, and the appearance retires entities") {
  SessionOptions o;
  auto net = std::make_shared<dis::LoopbackNetwork>();
  o.disNetwork = net;
  o.disOptions.maxEntities = 2;
  o.disOptions.filterExercise = true;
  o.disOptions.exercise = 3;
  auto s = RuntimeSession::create(
      x3d::codec::parseDocument("<X3D profile='Full' version='4.0'><Scene>"
                                "<Group DEF='G'/><DISEntityManager DEF='M' " + kNet + "/>"
                                "<EspduTransform DEF='E' networkMode='networkReader' " + kNet +
                                " siteID='1' applicationID='1' entityID='1'/>"
                                "<ROUTE fromNode='M' fromField='addedEntities' toNode='G' toField='addChildren'/>"
                                "<ROUTE fromNode='M' fromField='removedEntities' toNode='G' toField='removeChildren'/>"
                                "</Scene></X3D>"),
      std::move(o));
  s->fullSnapshot();
  double t = 0;
  const auto run = [&](double seconds) {
    for (double end = t + seconds - 1e-9; t < end;) s->tick(t += 0.05);
  };
  auto &g = dynamic_cast<x3d::nodes::Group &>(*s->document().getScene().defs.at("G"));
  auto &e = dynamic_cast<x3d::nodes::EspduTransform &>(*s->document().getScene().defs.at("E"));
  const auto inject = [&](int entity, int exercise, std::uint32_t appearance = 0) {
    dis::EntityStatePdu es;
    es.entity = {1, 1, entity};
    es.appearance = appearance;
    dis::Pdu p = pdu(es);
    p.exercise = exercise;
    net->inject(kEndpoint, p);
  };
  inject(1, 1); // another exercise: ignored
  run(0.2);
  CHECK(g.getChildren().empty());
  CHECK_FALSE(e.getIsActive());
  inject(1, 3);
  inject(2, 3);
  inject(3, 3); // over maxEntities: not created
  run(0.2);
  CHECK(g.getChildren().size() == 2);
  CHECK(e.getIsActive());
  // A deactivated appearance retires the entity: the manager removes it and
  // the reader goes inactive.
  inject(1, 3, dis::kAppearanceDeactivated);
  run(0.2);
  CHECK(g.getChildren().size() == 1);
  CHECK_FALSE(e.getIsActive());
  // Room again: the refused entity is created when next heard.
  inject(3, 3);
  run(0.2);
  CHECK(g.getChildren().size() == 2);
}

TEST_CASE("DIS: a writer that stops sends a deactivated Entity State, then RemoveEntity") {
  World w("<EspduTransform DEF='W' networkMode='networkWriter' " + kNet +
          " siteID='1' applicationID='2' entityID='3' writeInterval='0.5'/>");
  w.run(0.1);
  REQUIRE(w.s->context().writeField(&w.def<x3d::nodes::EspduTransform>("W"), "networkMode",
                                    std::any(x3d::core::NetworkModeChoices::STANDALONE)) == FieldWriteResult::Ok);
  w.run(0.1);
  const auto &log = w.net->sent(kEndpoint);
  REQUIRE(log.size() >= 3);
  const auto *last = std::get_if<dis::EntityStatePdu>(&log[log.size() - 2].body);
  REQUIRE(last != nullptr);
  CHECK((last->appearance & dis::kAppearanceDeactivated) != 0);
  const auto *rm = std::get_if<dis::RemoveEntityPdu>(&log.back().body);
  REQUIRE(rm != nullptr);
  CHECK(rm->receiving == dis::EntityId{1, 2, 3});
}

TEST_CASE("DIS: geoCoords place a writer and a reader on the globe") {
  // Latitude 10, longitude 20, 100 m (geoSystem GD WE, the default).
  World w("<EspduTransform DEF='W' networkMode='networkWriter' " + kNet +
          " siteID='1' applicationID='2' entityID='3' writeInterval='0.1' geoCoords='10 20 100'"
          " translation='1 2 3' rotation='0 1 0 0.5' linearVelocity='4 0 0'/>"
          "<EspduTransform DEF='R' networkMode='networkReader' " + kNet +
          " siteID='1' applicationID='2' entityID='3' geoCoords='10 20 100'/>");
  w.run(0.2);
  const auto states = w.sent<dis::EntityStatePdu>();
  REQUIRE(!states.empty());
  const dis::Vec3d p = states[0].location;
  const double r = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
  CHECK(r > 6.37e6);
  CHECK(r < 6.38e6);
  // 1 m east, 2 m up, 3 m south of the anchor: east at longitude 20 is (-sin 20, cos 20, 0).
  const double lat = 10 * 3.14159265358979 / 180, lon = 20 * 3.14159265358979 / 180;
  const double a = 6378137.0, e2 = 6.69437999014e-3;
  const double nr = a / std::sqrt(1 - e2 * std::sin(lat) * std::sin(lat));
  const dis::Vec3d anchor{(nr + 100) * std::cos(lat) * std::cos(lon), (nr + 100) * std::cos(lat) * std::sin(lon),
                          (nr * (1 - e2) + 100) * std::sin(lat)};
  const dis::Vec3d east{-std::sin(lon), std::cos(lon), 0};
  const dis::Vec3d up{std::cos(lat) * std::cos(lon), std::cos(lat) * std::sin(lon), std::sin(lat)};
  const dis::Vec3d south{std::sin(lat) * std::cos(lon), std::sin(lat) * std::sin(lon), -std::cos(lat)};
  const dis::Vec3d want{anchor.x + east.x + 2 * up.x + 3 * south.x, anchor.y + east.y + 2 * up.y + 3 * south.y,
                        anchor.z + east.z + 2 * up.z + 3 * south.z};
  CHECK(std::fabs(p.x - want.x) < 1e-3);
  CHECK(std::fabs(p.y - want.y) < 1e-3);
  CHECK(std::fabs(p.z - want.z) < 1e-3);
  CHECK(std::fabs(states[0].linearVelocity.x - 4 * east.x) < 1e-4);
  // The reader at the same anchor recovers the local fields.
  auto &rd = w.def<x3d::nodes::EspduTransform>("R");
  CHECK(near(rd.getTranslation(), {1, 2, 3}, 0.02f));
  CHECK(near(rd.getRotation().y, 1.0f));
  CHECK(near(rd.getRotation().angle, 0.5f));
  CHECK(near(rd.getLinearVelocity(), {4, 0, 0}));
}

TEST_CASE("DIS: DISEntityManager anchors a geocentric entity with geoCoords") {
  World w("<Group DEF='G'/><DISEntityManager DEF='M' " + kNet + "/>"
          "<ROUTE fromNode='M' fromField='addedEntities' toNode='G' toField='addChildren'/>");
  dis::EntityStatePdu es;
  es.entity = {1, 1, 1};
  es.location = {4.0e6, 3.0e6, 3.5e6};
  w.net->inject(kEndpoint, pdu(es));
  w.run(0.1);
  auto &g = w.def<x3d::nodes::Group>("G");
  REQUIRE(g.getChildren().size() == 1);
  auto *entity = dynamic_cast<x3d::nodes::EspduTransform *>(g.getChildren()[0].get());
  REQUIRE(entity != nullptr);
  CHECK(entity->getGeoSystem() == x3d::core::MFString{"GC"});
  CHECK(entity->getGeoCoords().x == doctest::Approx(4.0e6));
  CHECK(near(entity->getTranslation(), {0, 0, 0}, 0.01f));
}

TEST_CASE("DIS: non-finite numbers from the network become zero") {
  World w("<EspduTransform DEF='E' networkMode='networkReader' " + kNet +
          " siteID='1' applicationID='2' entityID='3'/>");
  dis::EntityStatePdu es;
  es.entity = {1, 2, 3};
  es.location = {std::nan(""), 1, INFINITY};
  es.linearVelocity = {NAN, 0, 0};
  es.deadReckoning = 2;
  w.net->inject(kEndpoint, pdu(es));
  w.run(0.3);
  const SFVec3f t = w.def<x3d::nodes::EspduTransform>("E").getTranslation();
  CHECK(std::isfinite(t.x));
  CHECK(std::isfinite(t.y));
  CHECK(std::isfinite(t.z));
  CHECK(near(t, {0, 0, -1}));
}

TEST_CASE("DIS: rotating body-axis dead reckoning is accurate for a small turn") {
  dis::EntityStatePdu es;
  es.deadReckoning = 8; // RVB
  es.linearVelocity = {10, 0, 0};
  es.linearAcceleration = {5, 0, 0};
  for (float w : {0.0f, 1e-8f, 1e-6f, 1.99e-3f, 2.01e-3f}) {
    es.angularVelocity = {0, 0, w};
    const auto out = dis::deadReckon(es, 5.0);
    INFO("omega " << w);
    CHECK(out.location.x == doctest::Approx(112.5).epsilon(1e-4)); // 10*5 + 5*25/2
    CHECK(std::fabs(out.location.y) < 112.5 * 5 * w + 1e-6);       // the turn's sideways drift
  }
}

TEST_CASE("DIS: a writer that turns reader retires its entity") {
  World w("<EspduTransform DEF='W' networkMode='networkWriter' " + kNet +
          " siteID='1' applicationID='2' entityID='3' writeInterval='0.5'/>");
  w.run(0.1);
  REQUIRE(w.sent<dis::CreateEntityPdu>().size() == 1);
  REQUIRE(w.s->context().writeField(&w.def<x3d::nodes::EspduTransform>("W"), "networkMode",
                                    std::any(x3d::core::NetworkModeChoices::NETWORKREADER)) == FieldWriteResult::Ok);
  w.run(0.1);
  const auto removed = w.sent<dis::RemoveEntityPdu>();
  REQUIRE(removed.size() == 1);
  CHECK(removed.front().receiving == dis::EntityId{1, 2, 3});
}

TEST_CASE("DIS: a half turn keeps its axis") {
  for (const auto &axis : {dis::Vec3d{0, 0.6, 0.8}, dis::Vec3d{0, 0.6, -0.8}, dis::Vec3d{0.6, -0.8, 0},
                           dis::Vec3d{-0.48, 0.6, 0.64}})
    for (const double angle : {3.14159265358979, 3.1415926}) {
      const dis::Mat3 turn = dis::axisAngle(axis.x, axis.y, axis.z, angle);
      const auto a = dis::toAxisAngle(turn);
      const dis::Mat3 back = dis::axisAngle(a[0], a[1], a[2], a[3]);
      CHECK(a[3] == doctest::Approx(angle));
      for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) CHECK(std::fabs(back.m[i][j] - turn.m[i][j]) < 1e-9);
    }
}

TEST_CASE("DIS: a disabled node neither sends nor reads until it is enabled") {
  World w("<EspduTransform DEF='W' networkMode='networkWriter' " + kNet +
          " siteID='1' applicationID='1' entityID='5' writeInterval='0.05'/>"
          "<EspduTransform DEF='R' networkMode='networkReader' " + kNet +
          " siteID='1' applicationID='1' entityID='6' readInterval='0.05'/>");
  w.run(0.2);
  dis::EntityStatePdu es;
  es.entity = {1, 1, 6};
  es.location = {1, 0, 0};
  w.net->inject(kEndpoint, pdu(es));
  w.run(0.1);
  auto &writer = w.def<x3d::nodes::EspduTransform>("W"), &reader = w.def<x3d::nodes::EspduTransform>("R");
  CHECK(reader.getIsActive());
  w.s->context().postEvent(&writer, "enabled", std::any(false));
  w.s->context().postEvent(&reader, "enabled", std::any(false));
  w.run(0.1);
  CHECK_FALSE(reader.getIsActive());
  const auto sent = w.net->sent(kEndpoint).size();
  es.location = {2, 0, 0};
  w.net->inject(kEndpoint, pdu(es));
  w.run(0.3);
  CHECK(w.net->sent(kEndpoint).size() == sent);
  CHECK(reader.getTranslation().x == 1.0f);
  w.s->context().postEvent(&writer, "enabled", std::any(true));
  w.s->context().postEvent(&reader, "enabled", std::any(true));
  w.run(0.2);
  CHECK(w.net->sent(kEndpoint).size() > sent);
  CHECK(reader.getTranslation().x == 1.0f); // what it missed stays missed
  w.net->inject(kEndpoint, pdu(es));
  w.run(0.1);
  CHECK(reader.getIsActive());
  CHECK(reader.getTranslation().x == 2.0f);
}

TEST_CASE("DIS: a writer sends at most 255 articulation parameters") {
  World w("<EspduTransform DEF='W' networkMode='networkWriter' " + kNet +
          " siteID='1' applicationID='2' entityID='3' writeInterval='0.5' "
          "articulationParameterCount='100000'/>");
  w.run(0.1);
  const auto states = w.sent<dis::EntityStatePdu>();
  REQUIRE_FALSE(states.empty());
  CHECK(states.back().articulation.size() == 255);
}

namespace {

const std::string kManaged = "<Group DEF='G'/><DISEntityManager DEF='M' " + kNet + "/>"
                             "<ROUTE fromNode='M' fromField='addedEntities' toNode='G' toField='addChildren'/>"
                             "<ROUTE fromNode='M' fromField='removedEntities' toNode='G' toField='removeChildren'/>";

dis::Pdu stateOf(int application, int entity) {
  dis::EntityStatePdu es;
  es.entity = {1, application, entity};
  return pdu(es);
}
dis::Pdu removalOf(int application, int entity) {
  dis::RemoveEntityPdu rm;
  rm.receiving = {1, application, entity};
  return pdu(rm);
}

} // namespace

TEST_CASE("DIS: a manager creates a flood of entities over several ticks, and loses none") {
  World w(kManaged);
  auto &g = w.def<x3d::nodes::Group>("G");
  const std::size_t perTick = w.s->context().findSystem<DisSystem>()->options().maxNewEntities;
  for (int i = 0; i < 50; ++i) w.net->inject(kEndpoint, stateOf(1, i));
  // One that leaves before its turn is never created.
  w.net->inject(kEndpoint, removalOf(1, 49));
  std::vector<std::size_t> counts;
  for (int i = 0; i < 5; ++i) {
    w.s->tick(w.t += 0.05);
    counts.push_back(g.getChildren().size());
  }
  REQUIRE(perTick == 16);
  CHECK(counts == std::vector<std::size_t>{16, 32, 48, 49, 49});
  // A waiting entity starts from the newest state heard before its creation.
  for (int i = 0; i < 20; ++i) w.net->inject(kEndpoint, stateOf(2, i));
  w.s->tick(w.t += 0.05);
  dis::EntityStatePdu moved;
  moved.entity = {1, 2, 19};
  moved.location = {7, 0, 0};
  w.net->inject(kEndpoint, pdu(moved));
  w.s->tick(w.t += 0.05);
  REQUIRE(g.getChildren().size() == 69);
  CHECK(near(dynamic_cast<x3d::nodes::EspduTransform &>(*g.getChildren().back()).getTranslation(), {7, 0, 0}));
}

TEST_CASE("DIS: an entity removed and heard again in one read is in the scene") {
  World w(kManaged);
  auto &g = w.def<x3d::nodes::Group>("G");
  // New to the scene: the removal is of an earlier entity with this ID.
  w.net->inject(kEndpoint, removalOf(1, 1));
  w.net->inject(kEndpoint, stateOf(1, 1));
  w.run(0.1);
  REQUIRE(g.getChildren().size() == 1);
  const auto first = g.getChildren().front();
  w.net->inject(kEndpoint, removalOf(1, 1));
  w.net->inject(kEndpoint, stateOf(1, 1));
  w.run(0.1);
  REQUIRE(g.getChildren().size() == 1);
  CHECK(g.getChildren().front() != first);
  // The other order removes it.
  w.net->inject(kEndpoint, stateOf(1, 1));
  w.net->inject(kEndpoint, removalOf(1, 1));
  w.run(0.1);
  CHECK(g.getChildren().empty());
}

TEST_CASE("DIS: PDUs for other entities neither fill the buffer nor push out a reader's own") {
  World w("<EspduTransform DEF='Slow' networkMode='networkReader' " + kNet +
          " siteID='1' applicationID='2' entityID='3' readInterval='5'/>"
          "<TransmitterPdu networkMode='networkReader' " + kNet +
          " siteID='1' applicationID='2' entityID='3' radioID='4' readInterval='1000'/>");
  const auto dis = w.s->context().findSystem<DisSystem>();
  dis::FirePdu fire;
  fire.firing = {1, 2, 3};
  fire.fireMissionIndex = 42;
  w.net->inject(kEndpoint, pdu(fire));
  for (std::size_t i = 0; i < dis->options().maxLog + 10; ++i) w.net->inject(kEndpoint, stateOf(9, static_cast<int>(i)));
  dis::TransmitterPdu radio; // another radio of the entity
  radio.entity = {1, 2, 3};
  radio.radioId = 5;
  w.net->inject(kEndpoint, pdu(radio));
  w.run(0.1);
  CHECK(dis->bufferedPdus() == 1);
  w.run(5);
  const auto &slow = w.def<x3d::nodes::EspduTransform>("Slow");
  CHECK(slow.getFired1());
  CHECK(slow.getFireMissionIndex() == 42);
}

TEST_CASE("DIS: huge numbers from the network stay finite in the scene") {
  World w(kManaged + "<EspduTransform DEF='R' networkMode='networkReader' " + kNet +
          " siteID='1' applicationID='1' entityID='1'/>"
          "<EspduTransform DEF='Geo' networkMode='networkReader' geoCoords='10 20 100' " + kNet +
          " siteID='1' applicationID='1' entityID='1'/>"
          "<TransmitterPdu DEF='T' networkMode='networkReader' " + kNet +
          " siteID='1' applicationID='1' entityID='1'/>");
  const auto finite = [](const auto &v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); };
  const auto &g = w.def<x3d::nodes::Group>("G");
  const auto &r = w.def<x3d::nodes::EspduTransform>("R"), &geo = w.def<x3d::nodes::EspduTransform>("Geo");
  for (const double location : {0.0, 1e39, 1e300})
    for (int algorithm = 1; algorithm <= 9; ++algorithm) {
      CAPTURE(location);
      CAPTURE(algorithm);
      dis::EntityStatePdu es;
      es.entity = {1, 1, 1};
      es.location = {location, -location, location};
      es.deadReckoning = algorithm;
      es.linearVelocity = es.linearAcceleration = es.angularVelocity = {3e38f, -3e38f, 3e38f};
      w.net->inject(kEndpoint, removalOf(1, 1));
      w.net->inject(kEndpoint, pdu(es));
      w.run(1);
      CHECK(finite(r.getTranslation()));
      CHECK(finite(r.getRotation()));
      CHECK(finite(geo.getTranslation()));
      REQUIRE(g.getChildren().size() == 1);
      const auto &managed = dynamic_cast<const x3d::nodes::EspduTransform &>(*g.getChildren().front());
      CHECK(finite(managed.getTranslation()));
      CHECK(finite(managed.getGeoCoords()));
    }
  dis::FirePdu fire;
  fire.firing = {1, 1, 1};
  fire.location = {1e300, 0, 0};
  fire.velocity = {1e-30f, 0, 0};
  fire.range = 3e38f;
  w.net->inject(kEndpoint, pdu(fire));
  dis::TransmitterPdu radio;
  radio.entity = {1, 1, 1};
  radio.antennaLocation = {1e300, 0, 0};
  w.net->inject(kEndpoint, pdu(radio));
  w.run(0.3);
  CHECK(r.getFired1());
  CHECK(finite(r.getMunitionStartPoint()));
  CHECK(finite(r.getMunitionEndPoint()));
  CHECK(finite(w.def<x3d::nodes::TransmitterPdu>("T").getAntennaLocation()));
}

TEST_CASE("DIS: entities outside the scene are freed with their manager") {
  // Without the ROUTE nothing takes the entities in.
  World w("<Group DEF='G'><DISEntityManager DEF='M' " + kNet + "/></Group>");
  w.net->inject(kEndpoint, stateOf(1, 1));
  w.run(0.1);
  std::weak_ptr<x3d::nodes::X3DNode> entity;
  {
    const auto &added = w.def<x3d::nodes::DISEntityManager>("M").getAddedEntities();
    REQUIRE(added.size() == 1);
    entity = added.front();
  }
  w.s->document().getScene().defs.erase("M");
  REQUIRE(w.s->context().writeField(&w.def<x3d::nodes::Group>("G"), "children", std::any(x3d::core::MFNode{})) ==
          FieldWriteResult::Ok);
  w.run(0.2);
  CHECK(entity.expired());
}
