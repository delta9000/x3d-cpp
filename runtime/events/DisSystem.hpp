// §28 DIS: EspduTransform, ReceiverPdu, SignalPdu, TransmitterPdu and
// DISEntityManager over a host dis::Network. Without a network every node runs
// standAlone behaviour (mode flags only). With one, readers apply received
// PDUs every readInterval and dead-reckon between them; writers send their
// state every writeInterval and send Fire, Detonation and Collision PDUs when
// those events happen; a DISEntityManager creates and removes EspduTransforms
// for the entities it hears.
//
// Where clause 28 leaves a rule open, the system does this:
//   - A reader accepts the PDUs of its own siteID/applicationID/entityID
//     (and radioID for the radio nodes); Fire and Detonation PDUs by their
//     firing entity, Collision PDUs by their issuing entity.
//   - A Fire PDU carries no weapon slot: a received one sets fired1; a writer
//     sends one when fired1 or fired2 becomes TRUE.
//   - A writer sends a Detonation PDU when detonationResult or
//     detonationLocation is written and a Collision PDU when collisionType is
//     written, and reports isDetonated/detonateTime or isCollided/collideTime.
//   - A writer sends CreateEntity before its first Entity State PDU and
//     RemoveEntity when it stops writing or leaves the scene.
//   - Entities heard nothing from for Options::entityTimeout seconds (5, as
//     IEEE 1278) become inactive, and a DISEntityManager removes them.
//   - A written angular velocity is the rotation change since the last write.
#ifndef X3D_RUNTIME_DIS_SYSTEM_HPP
#define X3D_RUNTIME_DIS_SYSTEM_HPP

#include "DisMath.hpp"
#include "DisPdu.hpp"
#include "FieldRead.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"

#include "x3d/nodes/DISEntityManager.hpp"
#include "x3d/nodes/DISEntityTypeMapping.hpp"
#include "x3d/nodes/EspduTransform.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/ReceiverPdu.hpp"
#include "x3d/nodes/SignalPdu.hpp"
#include "x3d/nodes/TransmitterPdu.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace x3d::runtime {

/** @brief DisSystem settings. */
struct DisOptions {
  double entityTimeout = 5.0; ///< seconds without a PDU before an entity is inactive
  int exercise = 1;           ///< exerciseID of written PDUs
};

class DisSystem : public System {
public:
  using Options = DisOptions;

  explicit DisSystem(std::shared_ptr<dis::Network> network = nullptr, Options options = {})
      : network_(std::move(network)), options_(options) {}
  ~DisSystem() override { retireCallbacksBeforeDestruction(); }

  /** @brief Replace the network; endpoints reopen on the next update. */
  void setNetwork(std::shared_ptr<dis::Network> network) {
    network_ = std::move(network);
    endpoints_.clear();
    for (auto &[node, s] : nodes_) s.channelOpen = false;
  }
  const std::shared_ptr<dis::Network> &network() const { return network_; }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    const Kind kind = kindOf(node);
    if (kind == Kind::None) return;
    NodeState &s = nodes_[node];
    if (s.attached) return;
    s.kind = kind;
    s.attached = true;
    if (kind != Kind::Espdu) return;
    ctx.addNodeFieldWriteListener(
        node, ctx.guardCallback(*this, [this, node](const FieldAddress &a) { onWrite(node, a); }));
    auto *e = dynamic_cast<x3d::nodes::EspduTransform *>(node);
    const auto handler = [&, e](std::size_t i) {
      return ctx.guardCallback(*this, [this, e, i](const SFFloat &v) { setArticulation(*e, i, v); });
    };
    e->setOnSet_articulationParameterValue0Handler(handler(0));
    e->setOnSet_articulationParameterValue1Handler(handler(1));
    e->setOnSet_articulationParameterValue2Handler(handler(2));
    e->setOnSet_articulationParameterValue3Handler(handler(3));
    e->setOnSet_articulationParameterValue4Handler(handler(4));
    e->setOnSet_articulationParameterValue5Handler(handler(5));
    e->setOnSet_articulationParameterValue6Handler(handler(6));
    e->setOnSet_articulationParameterValue7Handler(handler(7));
  }

  void detach(X3DNode *node, X3DExecutionContext &ctx) override {
    auto it = nodes_.find(node);
    if (it == nodes_.end()) return;
    if (it->second.created && it->second.mode == Mode::Writer) sendRemove(*it->second.espdu(node), ctx);
    if (it->second.kind == Kind::Espdu) {
      ctx.removeFieldWriteListeners(node);
      auto *e = dynamic_cast<x3d::nodes::EspduTransform *>(node);
      e->setOnSet_articulationParameterValue0Handler(nullptr);
      e->setOnSet_articulationParameterValue1Handler(nullptr);
      e->setOnSet_articulationParameterValue2Handler(nullptr);
      e->setOnSet_articulationParameterValue3Handler(nullptr);
      e->setOnSet_articulationParameterValue4Handler(nullptr);
      e->setOnSet_articulationParameterValue5Handler(nullptr);
      e->setOnSet_articulationParameterValue6Handler(nullptr);
      e->setOnSet_articulationParameterValue7Handler(nullptr);
    }
    nodes_.erase(it);
  }

  void update(double now, X3DExecutionContext &ctx) override {
    pump();
    for (auto &[node, s] : nodes_) {
      if (!s.attached) continue; // created by a manager, not yet in the scene
      announceMode(node, s, ctx);
      if (s.kind == Kind::Manager) manage(node, s, now, ctx);
      else if (s.mode == Mode::Reader) read(node, s, now, ctx);
      else if (s.mode == Mode::Writer) write(node, s, now, ctx);
      else if (s.created && s.kind == Kind::Espdu) {
        sendRemove(*s.espdu(node), ctx); // left networkWriter
        s.created = false;
      }
    }
    // Entities a manager created or dropped during the loop.
    for (auto &[node, state] : born_) nodes_.try_emplace(node, std::move(state));
    born_.clear();
    for (X3DNode *node : dropped_)
      if (auto it = nodes_.find(node); it != nodes_.end() && !it->second.attached) nodes_.erase(it);
    dropped_.clear();
    trimLogs();
  }

  /** @brief DIS timestamp (relative, 2^31 units per hour) of a scene time. */
  static std::uint32_t disTimestamp(double seconds) {
    const double hour = std::fmod(std::max(0.0, seconds), 3600.0) / 3600.0;
    return static_cast<std::uint32_t>(hour * 2147483647.0) << 1;
  }

private:
  enum class Kind { None, Espdu, Receiver, Signal, Transmitter, Manager };
  enum class Mode { StandAlone, Reader, Writer };

  struct LogEntry {
    std::uint64_t seq;
    dis::Received received;
  };
  struct EndpointState {
    std::shared_ptr<dis::Channel> channel;
    std::vector<LogEntry> log;
    std::uint64_t nextSeq = 1;
  };

  struct NodeState {
    Kind kind = Kind::None;
    bool attached = false;
    bool primed = false; // created by a manager from a PDU: active on first update
    std::optional<Mode> announced;
    Mode mode = Mode::StandAlone;
    dis::Endpoint endpoint;
    bool channelOpen = false;
    std::uint64_t readSeq = 0;
    double lastRead = -1e300, lastWrite = -1e300, lastHeard = 0, lastDr = -1e300;
    bool active = false;
    // Reader dead reckoning.
    std::optional<dis::EntityStatePdu> state;
    double stateTime = 0;
    // Writer.
    bool created = false;
    bool fired1 = false, fired2 = false;
    std::optional<dis::Mat3> lastRotation;
    double lastRotationTime = 0;
    bool detonationPending = false, collisionPending = false;
    // Manager.
    std::map<dis::EntityId, std::shared_ptr<X3DNode>> entities;
    std::map<dis::EntityId, double> entityHeard;

    x3d::nodes::EspduTransform *espdu(X3DNode *n) const {
      return dynamic_cast<x3d::nodes::EspduTransform *>(n);
    }
  };

  static Kind kindOf(const X3DNode *n) {
    if (dynamic_cast<const x3d::nodes::EspduTransform *>(n)) return Kind::Espdu;
    if (dynamic_cast<const x3d::nodes::ReceiverPdu *>(n)) return Kind::Receiver;
    if (dynamic_cast<const x3d::nodes::SignalPdu *>(n)) return Kind::Signal;
    if (dynamic_cast<const x3d::nodes::TransmitterPdu *>(n)) return Kind::Transmitter;
    if (dynamic_cast<const x3d::nodes::DISEntityManager *>(n)) return Kind::Manager;
    return Kind::None;
  }

  // ── Field access shared by the four PDU nodes ───────────────────────────

  template <class F> static void withPduNode(X3DNode *n, F &&f) {
    if (auto *e = dynamic_cast<x3d::nodes::EspduTransform *>(n)) f(*e);
    else if (auto *r = dynamic_cast<x3d::nodes::ReceiverPdu *>(n)) f(*r);
    else if (auto *s = dynamic_cast<x3d::nodes::SignalPdu *>(n)) f(*s);
    else if (auto *t = dynamic_cast<x3d::nodes::TransmitterPdu *>(n)) f(*t);
  }

  static Mode modeOf(X3DNode *n) {
    Mode m = Mode::StandAlone;
    withPduNode(n, [&](auto &p) {
      switch (p.getNetworkMode()) {
      case NetworkModeChoices::NETWORKREADER: m = Mode::Reader; break;
      case NetworkModeChoices::NETWORKWRITER: m = Mode::Writer; break;
      default: break;
      }
    });
    if (kindOf(n) == Kind::Manager) m = Mode::Reader;
    return m;
  }

  static dis::Endpoint endpointOf(X3DNode *n) {
    dis::Endpoint e;
    withPduNode(n, [&](auto &p) {
      e.address = p.getAddress();
      e.port = p.getPort();
      e.multicastRelayHost = p.getMulticastRelayHost();
      e.multicastRelayPort = p.getMulticastRelayPort();
      e.rtpHeaderExpected = p.getRtpHeaderExpected();
    });
    if (auto *m = dynamic_cast<x3d::nodes::DISEntityManager *>(n)) {
      e.address = m->getAddress();
      e.port = m->getPort();
    }
    return e;
  }

  static dis::EntityId idOf(X3DNode *n) {
    dis::EntityId id;
    withPduNode(n, [&](auto &p) { id = {p.getSiteID(), p.getApplicationID(), p.getEntityID()}; });
    return id;
  }

  /// Post through the cascade: outputOnly fields as productions, the rest as events.
  static void post(X3DExecutionContext &ctx, X3DNode *n, const char *field, std::any value) {
    const auto *info = findField(*n, field);
    if (!info) return;
    if (info->access == x3d::core::AccessType::OutputOnly) ctx.postOutputEvent(n, field, std::move(value));
    else (void)ctx.postEvent(n, field, std::move(value));
  }

  // ── Network plumbing ────────────────────────────────────────────────────

  EndpointState *channelFor(NodeState &s, X3DNode *n) {
    const dis::Endpoint e = endpointOf(n);
    if (!(e == s.endpoint) || !s.channelOpen) {
      s.endpoint = e;
      s.channelOpen = true;
      auto &ep = endpoints_[e];
      if (!ep.channel && network_) ep.channel = network_->open(e);
      s.readSeq = ep.nextSeq - 1; // a reader hears what arrives from now on
    }
    auto it = endpoints_.find(s.endpoint);
    return it == endpoints_.end() || !it->second.channel ? nullptr : &it->second;
  }

  void pump() {
    for (auto &[e, ep] : endpoints_) {
      if (!ep.channel) continue;
      for (auto &r : ep.channel->receive()) ep.log.push_back({ep.nextSeq++, std::move(r)});
    }
  }

  void trimLogs() {
    for (auto &[e, ep] : endpoints_) {
      std::uint64_t keepFrom = ep.nextSeq;
      for (const auto &[n, s] : nodes_)
        if (s.channelOpen && s.endpoint == e && s.mode == Mode::Reader) keepFrom = std::min(keepFrom, s.readSeq + 1);
      std::erase_if(ep.log, [&](const LogEntry &l) { return l.seq < keepFrom; });
    }
  }

  template <class F> void consume(NodeState &s, EndpointState &ep, F &&f) {
    for (const LogEntry &l : ep.log)
      if (l.seq > s.readSeq) f(l.received);
    if (!ep.log.empty()) s.readSeq = std::max(s.readSeq, ep.log.back().seq);
  }

  void announceMode(X3DNode *n, NodeState &s, X3DExecutionContext &ctx) {
    s.mode = modeOf(n);
    if (s.kind == Kind::Manager || (s.announced && *s.announced == s.mode)) return;
    s.announced = s.mode;
    post(ctx, n, "isStandAlone", std::any(SFBool{s.mode == Mode::StandAlone}));
    post(ctx, n, "isNetworkReader", std::any(SFBool{s.mode == Mode::Reader}));
    post(ctx, n, "isNetworkWriter", std::any(SFBool{s.mode == Mode::Writer}));
  }

  void setActive(X3DNode *n, NodeState &s, bool active, X3DExecutionContext &ctx) {
    if (s.active == active) return;
    s.active = active;
    post(ctx, n, "isActive", std::any(SFBool{active}));
  }

  // ── Readers ─────────────────────────────────────────────────────────────

  void read(X3DNode *n, NodeState &s, double now, X3DExecutionContext &ctx) {
    EndpointState *ep = channelFor(s, n);
    double interval = 0;
    withPduNode(n, [&](auto &p) { interval = p.getReadInterval(); });
    if (s.primed) {
      s.primed = false;
      s.lastHeard = now;
      setActive(n, s, true, ctx);
      post(ctx, n, "timestamp", std::any(SFTime{now}));
    }
    if (ep && interval > 0 && now - s.lastRead >= interval - 1e-9) {
      s.lastRead = now;
      const dis::EntityId id = idOf(n);
      int radio = 0;
      if (auto *r = dynamic_cast<x3d::nodes::ReceiverPdu *>(n)) radio = r->getRadioID();
      if (auto *g = dynamic_cast<x3d::nodes::SignalPdu *>(n)) radio = g->getRadioID();
      if (auto *t = dynamic_cast<x3d::nodes::TransmitterPdu *>(n)) radio = t->getRadioID();
      consume(s, *ep, [&](const dis::Received &r) {
        if (!applies(r.pdu, id, radio, s.kind)) return;
        s.lastHeard = now;
        setActive(n, s, true, ctx);
        post(ctx, n, "timestamp", std::any(SFTime{now}));
        if (r.rtpHeader) post(ctx, n, "isRtpHeaderHeard", std::any(SFBool{true}));
        apply(n, s, r.pdu, now, ctx);
      });
    }
    if (s.active && now - s.lastHeard > options_.entityTimeout) setActive(n, s, false, ctx);
    if (s.kind == Kind::Espdu && s.state && now > s.lastDr) {
      s.lastDr = now;
      placeEntity(*s.espdu(n), dis::deadReckon(*s.state, now - s.stateTime), ctx, n);
    }
  }

  static bool applies(const dis::Pdu &pdu, const dis::EntityId &id, int radio, Kind kind) {
    using namespace dis;
    return std::visit([&](const auto &b) -> bool {
      using T = std::decay_t<decltype(b)>;
      if constexpr (std::is_same_v<T, EntityStatePdu>) return kind == Kind::Espdu && b.entity == id;
      else if constexpr (std::is_same_v<T, FirePdu> || std::is_same_v<T, DetonationPdu>)
        return kind == Kind::Espdu && b.firing == id;
      else if constexpr (std::is_same_v<T, CollisionPdu>) return kind == Kind::Espdu && b.issuing == id;
      else if constexpr (std::is_same_v<T, CreateEntityPdu> || std::is_same_v<T, RemoveEntityPdu>)
        return false;
      else if constexpr (std::is_same_v<T, TransmitterPdu>)
        return kind == Kind::Transmitter && b.entity == id && b.radioId == radio;
      else if constexpr (std::is_same_v<T, ReceiverPdu>)
        return kind == Kind::Receiver && b.entity == id && b.radioId == radio;
      else if constexpr (std::is_same_v<T, SignalPdu>)
        return kind == Kind::Signal && b.entity == id && b.radioId == radio;
      return false;
    }, pdu.body);
  }

  static SFVec3f x3dOf(const dis::Vec3d &v) {
    const dis::Vec3d x = dis::fromDis(v);
    return {static_cast<float>(x.x), static_cast<float>(x.y), static_cast<float>(x.z)};
  }
  static SFVec3f x3dOf(const dis::Vec3 &v) { return x3dOf(dis::toD(v)); }
  static dis::Vec3d disOf(const SFVec3f &v) { return dis::toDis(v.x, v.y, v.z); }
  static dis::Vec3 disOfF(const SFVec3f &v) { return dis::toF(disOf(v)); }

  static void placeEntity(x3d::nodes::EspduTransform &e, const dis::DeadReckoned &at,
                          X3DExecutionContext &ctx, X3DNode *n) {
    const SFVec3f t = x3dOf(at.location);
    const auto r = dis::x3dRotationOfEuler(at.orientation);
    const SFRotation rot{static_cast<float>(r[0]), static_cast<float>(r[1]), static_cast<float>(r[2]),
                         static_cast<float>(r[3])};
    if (!(e.getTranslation() == t)) post(ctx, n, "translation", std::any(t));
    if (!(e.getRotation() == rot)) post(ctx, n, "rotation", std::any(rot));
  }

  void apply(X3DNode *n, NodeState &s, const dis::Pdu &pdu, double now, X3DExecutionContext &ctx) {
    using namespace dis;
    std::visit([&](const auto &b) {
      using T = std::decay_t<decltype(b)>;
      if constexpr (std::is_same_v<T, EntityStatePdu>) {
        s.state = b;
        s.stateTime = now;
        s.lastDr = now;
        applyEntityState(*s.espdu(n), b, ctx, n);
      } else if constexpr (std::is_same_v<T, FirePdu>) {
        applyFire(b, ctx, n, now);
      } else if constexpr (std::is_same_v<T, DetonationPdu>) {
        applyDetonation(b, ctx, n, now);
      } else if constexpr (std::is_same_v<T, CollisionPdu>) {
        post(ctx, n, "collisionType", std::any(SFInt32{b.type}));
        post(ctx, n, "eventApplicationID", std::any(SFInt32{b.event.application}));
        post(ctx, n, "eventSiteID", std::any(SFInt32{b.event.site}));
        post(ctx, n, "eventNumber", std::any(SFInt32{b.event.entity}));
        post(ctx, n, "isCollided", std::any(SFBool{true}));
        post(ctx, n, "collideTime", std::any(SFTime{now}));
      } else if constexpr (std::is_same_v<T, TransmitterPdu>) {
        applyTransmitter(b, ctx, n);
      } else if constexpr (std::is_same_v<T, ReceiverPdu>) {
        post(ctx, n, "receiverState", std::any(SFInt32{b.receiverState}));
        post(ctx, n, "receivedPower", std::any(SFFloat{b.receivedPower}));
        post(ctx, n, "transmitterSiteID", std::any(SFInt32{b.transmitter.site}));
        post(ctx, n, "transmitterApplicationID", std::any(SFInt32{b.transmitter.application}));
        post(ctx, n, "transmitterEntityID", std::any(SFInt32{b.transmitter.entity}));
        post(ctx, n, "transmitterRadioID", std::any(SFInt32{b.transmitterRadioId}));
      } else if constexpr (std::is_same_v<T, SignalPdu>) {
        post(ctx, n, "encodingScheme", std::any(SFInt32{b.encodingScheme}));
        post(ctx, n, "tdlType", std::any(SFInt32{b.tdlType}));
        post(ctx, n, "sampleRate", std::any(SFInt32{b.sampleRate}));
        post(ctx, n, "samples", std::any(SFInt32{b.samples}));
        post(ctx, n, "dataLength", std::any(SFInt32{b.dataLength}));
        post(ctx, n, "data", std::any(MFInt32(b.data.begin(), b.data.end())));
      }
    }, pdu.body);
  }

  static void applyEntityState(x3d::nodes::EspduTransform &e, const dis::EntityStatePdu &b,
                               X3DExecutionContext &ctx, X3DNode *n) {
    placeEntity(e, {b.location, b.orientation}, ctx, n);
    post(ctx, n, "linearVelocity", std::any(x3dOf(b.linearVelocity)));
    post(ctx, n, "linearAcceleration", std::any(x3dOf(b.linearAcceleration)));
    post(ctx, n, "deadReckoning", std::any(SFInt32{b.deadReckoning}));
    post(ctx, n, "forceID", std::any(SFInt32{b.forceId}));
    post(ctx, n, "entityKind", std::any(SFInt32{b.type.kind}));
    post(ctx, n, "entityDomain", std::any(SFInt32{b.type.domain}));
    post(ctx, n, "entityCountry", std::any(SFInt32{b.type.country}));
    post(ctx, n, "entityCategory", std::any(SFInt32{b.type.category}));
    post(ctx, n, "entitySubcategory", std::any(SFInt32{b.type.subcategory}));
    post(ctx, n, "entitySpecific", std::any(SFInt32{b.type.specific}));
    post(ctx, n, "entityExtra", std::any(SFInt32{b.type.extra}));
    if (b.marking != e.getMarking()) post(ctx, n, "marking", std::any(SFString{b.marking}));
    // Articulation parameters: the parallel arrays, and the first eight values.
    MFInt32 designator, change, attached, type;
    MFFloat values;
    for (const auto &a : b.articulation) {
      designator.push_back(a.designator);
      change.push_back(a.changeIndicator);
      attached.push_back(a.attachedTo);
      type.push_back(a.type);
      values.push_back(static_cast<float>(a.value));
    }
    const MFFloat previous = e.getArticulationParameterArray();
    post(ctx, n, "articulationParameterCount", std::any(SFInt32{static_cast<int>(values.size())}));
    post(ctx, n, "articulationParameterDesignatorArray", std::any(designator));
    post(ctx, n, "articulationParameterChangeIndicatorArray", std::any(change));
    post(ctx, n, "articulationParameterIdPartAttachedToArray", std::any(attached));
    post(ctx, n, "articulationParameterTypeArray", std::any(type));
    post(ctx, n, "articulationParameterArray", std::any(values));
    static const char *kChanged[8] = {
        "articulationParameterValue0_changed", "articulationParameterValue1_changed",
        "articulationParameterValue2_changed", "articulationParameterValue3_changed",
        "articulationParameterValue4_changed", "articulationParameterValue5_changed",
        "articulationParameterValue6_changed", "articulationParameterValue7_changed"};
    for (std::size_t i = 0; i < std::min<std::size_t>(8, values.size()); ++i)
      if (i >= previous.size() || previous[i] != values[i]) post(ctx, n, kChanged[i], std::any(SFFloat{values[i]}));
  }

  static void applyMunition(const dis::EntityId &target, const dis::EntityId &munition,
                            const dis::EntityId &event, const dis::BurstDescriptor &burst,
                            X3DExecutionContext &ctx, X3DNode *n) {
    post(ctx, n, "eventSiteID", std::any(SFInt32{target.site}));
    post(ctx, n, "eventApplicationID", std::any(SFInt32{target.application}));
    post(ctx, n, "eventEntityID", std::any(SFInt32{target.entity}));
    post(ctx, n, "munitionSiteID", std::any(SFInt32{munition.site}));
    post(ctx, n, "munitionApplicationID", std::any(SFInt32{munition.application}));
    post(ctx, n, "munitionEntityID", std::any(SFInt32{munition.entity}));
    post(ctx, n, "eventNumber", std::any(SFInt32{event.entity}));
    post(ctx, n, "warhead", std::any(SFInt32{burst.warhead}));
    post(ctx, n, "fuse", std::any(SFInt32{burst.fuse}));
    post(ctx, n, "munitionQuantity", std::any(SFInt32{burst.quantity}));
    post(ctx, n, "firingRate", std::any(SFInt32{burst.rate}));
  }

  static void applyFire(const dis::FirePdu &b, X3DExecutionContext &ctx, X3DNode *n, double now) {
    applyMunition(b.target, b.munition, b.event, b.burst, ctx, n);
    post(ctx, n, "fireMissionIndex", std::any(SFInt32{b.fireMissionIndex}));
    post(ctx, n, "firingRange", std::any(SFFloat{b.range}));
    post(ctx, n, "munitionStartPoint", std::any(x3dOf(b.location)));
    // The end point follows the munition's velocity over the firing range.
    const dis::Vec3d v = dis::toD(b.velocity);
    const double speed = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    const dis::Vec3d end = speed > 0 ? dis::add(b.location, dis::scale(v, b.range / speed)) : b.location;
    post(ctx, n, "munitionEndPoint", std::any(x3dOf(end)));
    post(ctx, n, "fired1", std::any(SFBool{true}));
    post(ctx, n, "firedTime", std::any(SFTime{now}));
  }

  static void applyDetonation(const dis::DetonationPdu &b, X3DExecutionContext &ctx, X3DNode *n, double now) {
    applyMunition(b.target, b.munition, b.event, b.burst, ctx, n);
    post(ctx, n, "detonationLocation", std::any(x3dOf(b.location)));
    post(ctx, n, "detonationRelativeLocation", std::any(x3dOf(b.relativeLocation)));
    post(ctx, n, "detonationResult", std::any(SFInt32{b.result}));
    post(ctx, n, "isDetonated", std::any(SFBool{true}));
    post(ctx, n, "detonateTime", std::any(SFTime{now}));
  }

  static void applyTransmitter(const dis::TransmitterPdu &b, X3DExecutionContext &ctx, X3DNode *n) {
    post(ctx, n, "radioEntityTypeKind", std::any(SFInt32{b.radioType.kind}));
    post(ctx, n, "radioEntityTypeDomain", std::any(SFInt32{b.radioType.domain}));
    post(ctx, n, "radioEntityTypeCountry", std::any(SFInt32{b.radioType.country}));
    post(ctx, n, "radioEntityTypeCategory", std::any(SFInt32{b.radioType.category}));
    post(ctx, n, "radioEntityTypeNomenclatureVersion", std::any(SFInt32{b.radioType.subcategory}));
    post(ctx, n, "radioEntityTypeNomenclature", std::any(SFInt32{b.radioType.specific}));
    post(ctx, n, "transmitState", std::any(SFInt32{b.transmitState}));
    post(ctx, n, "inputSource", std::any(SFInt32{b.inputSource}));
    post(ctx, n, "antennaLocation", std::any(x3dOf(b.antennaLocation)));
    post(ctx, n, "relativeAntennaLocation", std::any(x3dOf(b.relativeAntennaLocation)));
    post(ctx, n, "antennaPatternType", std::any(SFInt32{b.antennaPatternType}));
    post(ctx, n, "antennaPatternLength", std::any(SFInt32{b.antennaPatternLength}));
    post(ctx, n, "frequency", std::any(SFInt32{static_cast<int>(b.frequency)}));
    post(ctx, n, "transmitFrequencyBandwidth", std::any(SFFloat{b.transmitFrequencyBandwidth}));
    post(ctx, n, "power", std::any(SFFloat{b.power}));
    post(ctx, n, "modulationTypeSpreadSpectrum", std::any(SFInt32{b.modulationSpreadSpectrum}));
    post(ctx, n, "modulationTypeMajor", std::any(SFInt32{b.modulationMajor}));
    post(ctx, n, "modulationTypeDetail", std::any(SFInt32{b.modulationDetail}));
    post(ctx, n, "modulationTypeSystem", std::any(SFInt32{b.modulationSystem}));
    post(ctx, n, "cryptoSystem", std::any(SFInt32{b.cryptoSystem}));
    post(ctx, n, "cryptoKeyID", std::any(SFInt32{b.cryptoKeyId}));
    post(ctx, n, "lengthOfModulationParameters", std::any(SFInt32{b.lengthOfModulationParameters}));
  }

  // ── Writers ─────────────────────────────────────────────────────────────

  void onWrite(X3DNode *n, const FieldAddress &a) {
    auto it = nodes_.find(n);
    if (it == nodes_.end()) return;
    NodeState &s = it->second;
    auto *e = s.espdu(n);
    if (!e) return;
    if (a.field == "detonationResult" || a.field == "detonationLocation") s.detonationPending = true;
    else if (a.field == "collisionType") s.collisionPending = true;
  }

  /** @brief set_articulationParameterValueN (§28.3.3): store the value and bump its change indicator. */
  static void setArticulation(x3d::nodes::EspduTransform &e, std::size_t i, SFFloat value) {
    MFFloat values = e.getArticulationParameterArray();
    MFInt32 change = e.getArticulationParameterChangeIndicatorArray();
    if (values.size() <= i) values.resize(i + 1, 0.0f);
    if (change.size() <= i) change.resize(i + 1, 0);
    values[i] = value;
    change[i] = (change[i] + 1) & 0xff;
    e.setArticulationParameterArray(values);
    e.setArticulationParameterChangeIndicatorArray(change);
    if (e.getArticulationParameterCount() < static_cast<int>(i + 1))
      e.setArticulationParameterCount(static_cast<int>(i + 1));
  }

  dis::Pdu header(double now, dis::PduBody body) const {
    dis::Pdu p;
    p.exercise = options_.exercise;
    p.timestamp = disTimestamp(now);
    p.body = std::move(body);
    return p;
  }

  void sendRemove(x3d::nodes::EspduTransform &e, X3DExecutionContext &) {
    auto it = endpoints_.find(endpointOf(&e));
    if (it == endpoints_.end() || !it->second.channel) return;
    dis::RemoveEntityPdu r;
    r.originating = idOf(&e);
    r.receiving = r.originating;
    it->second.channel->send(header(lastNow_, r));
  }

  void write(X3DNode *n, NodeState &s, double now, X3DExecutionContext &ctx) {
    lastNow_ = now;
    EndpointState *ep = channelFor(s, n);
    if (!ep) return;
    double interval = 0;
    withPduNode(n, [&](auto &p) { interval = p.getWriteInterval(); });
    if (auto *e = s.espdu(n)) {
      if (!s.created) {
        dis::CreateEntityPdu c;
        c.originating = idOf(n);
        c.receiving = c.originating;
        ep->channel->send(header(now, c));
        s.created = true;
      }
      writeEvents(*e, s, *ep, now, ctx, n);
    }
    if (interval <= 0 || now - s.lastWrite < interval - 1e-9) return;
    s.lastWrite = now;
    switch (s.kind) {
    case Kind::Espdu: ep->channel->send(header(now, entityState(*s.espdu(n), s, now))); break;
    case Kind::Transmitter: ep->channel->send(header(now, transmitter(*dynamic_cast<x3d::nodes::TransmitterPdu *>(n)))); break;
    case Kind::Receiver: {
      auto &r = *dynamic_cast<x3d::nodes::ReceiverPdu *>(n);
      dis::ReceiverPdu b;
      b.entity = idOf(n);
      b.radioId = r.getRadioID();
      b.receiverState = r.getReceiverState();
      b.receivedPower = r.getReceivedPower();
      b.transmitter = {r.getTransmitterSiteID(), r.getTransmitterApplicationID(), r.getTransmitterEntityID()};
      b.transmitterRadioId = r.getTransmitterRadioID();
      ep->channel->send(header(now, b));
      break;
    }
    case Kind::Signal: {
      auto &g = *dynamic_cast<x3d::nodes::SignalPdu *>(n);
      dis::SignalPdu b;
      b.entity = idOf(n);
      b.radioId = g.getRadioID();
      b.encodingScheme = g.getEncodingScheme();
      b.tdlType = g.getTdlType();
      b.sampleRate = g.getSampleRate();
      b.samples = g.getSamples();
      b.dataLength = g.getDataLength();
      for (int v : g.getData()) b.data.push_back(static_cast<std::uint8_t>(v));
      ep->channel->send(header(now, b));
      break;
    }
    default: break;
    }
  }

  dis::EntityStatePdu entityState(x3d::nodes::EspduTransform &e, NodeState &s, double now) {
    dis::EntityStatePdu b;
    b.entity = idOf(&e);
    b.forceId = e.getForceID();
    b.type = {e.getEntityKind(), e.getEntityDomain(), e.getEntityCountry(), e.getEntityCategory(),
              e.getEntitySubcategory(), e.getEntitySpecific(), e.getEntityExtra()};
    b.location = disOf(e.getTranslation());
    const SFRotation &r = e.getRotation();
    b.orientation = dis::eulerOfX3dRotation(r.x, r.y, r.z, r.angle);
    b.linearVelocity = disOfF(e.getLinearVelocity());
    b.linearAcceleration = disOfF(e.getLinearAcceleration());
    b.deadReckoning = e.getDeadReckoning();
    const dis::Mat3 now3 = dis::fromEuler(b.orientation);
    if (s.lastRotation) b.angularVelocity = dis::angularVelocity(*s.lastRotation, now3, now - s.lastRotationTime);
    s.lastRotation = now3;
    s.lastRotationTime = now;
    b.marking = e.getMarking().substr(0, 11);
    const auto count = static_cast<std::size_t>(std::max(0, e.getArticulationParameterCount()));
    const auto &values = e.getArticulationParameterArray();
    const auto at = [](const MFInt32 &v, std::size_t i) { return i < v.size() ? v[i] : 0; };
    for (std::size_t i = 0; i < count; ++i)
      b.articulation.push_back({at(e.getArticulationParameterDesignatorArray(), i),
                                at(e.getArticulationParameterChangeIndicatorArray(), i),
                                at(e.getArticulationParameterIdPartAttachedToArray(), i),
                                at(e.getArticulationParameterTypeArray(), i),
                                i < values.size() ? values[i] : 0.0});
    return b;
  }

  static dis::TransmitterPdu transmitter(x3d::nodes::TransmitterPdu &t) {
    dis::TransmitterPdu b;
    b.entity = idOf(&t);
    b.radioId = t.getRadioID();
    b.radioType = {t.getRadioEntityTypeKind(), t.getRadioEntityTypeDomain(), t.getRadioEntityTypeCountry(),
                   t.getRadioEntityTypeCategory(), t.getRadioEntityTypeNomenclatureVersion(),
                   t.getRadioEntityTypeNomenclature(), 0};
    b.transmitState = t.getTransmitState();
    b.inputSource = t.getInputSource();
    b.antennaLocation = disOf(t.getAntennaLocation());
    b.relativeAntennaLocation = disOfF(t.getRelativeAntennaLocation());
    b.antennaPatternType = t.getAntennaPatternType();
    b.antennaPatternLength = t.getAntennaPatternLength();
    b.frequency = t.getFrequency();
    b.transmitFrequencyBandwidth = t.getTransmitFrequencyBandwidth();
    b.power = t.getPower();
    b.modulationSpreadSpectrum = t.getModulationTypeSpreadSpectrum();
    b.modulationMajor = t.getModulationTypeMajor();
    b.modulationDetail = t.getModulationTypeDetail();
    b.modulationSystem = t.getModulationTypeSystem();
    b.cryptoSystem = t.getCryptoSystem();
    b.cryptoKeyId = t.getCryptoKeyID();
    b.lengthOfModulationParameters = t.getLengthOfModulationParameters();
    return b;
  }

  void writeEvents(x3d::nodes::EspduTransform &e, NodeState &s, EndpointState &ep, double now,
                   X3DExecutionContext &ctx, X3DNode *n) {
    const dis::EntityId self = idOf(n);
    const dis::EntityId target{e.getEventSiteID(), e.getEventApplicationID(), e.getEventEntityID()};
    const dis::EntityId munition{e.getMunitionSiteID(), e.getMunitionApplicationID(), e.getMunitionEntityID()};
    const dis::BurstDescriptor burst{{}, e.getWarhead(), e.getFuse(), e.getMunitionQuantity(), e.getFiringRate()};
    const auto nextEvent = [&] {
      const int number = e.getEventNumber() + 1;
      post(ctx, n, "eventNumber", std::any(SFInt32{number}));
      return dis::EntityId{self.site, self.application, number};
    };
    const bool fire = (e.getFired1() && !s.fired1) || (e.getFired2() && !s.fired2);
    s.fired1 = e.getFired1();
    s.fired2 = e.getFired2();
    if (fire) {
      dis::FirePdu f;
      f.firing = self;
      f.target = target;
      f.munition = munition;
      f.event = nextEvent();
      f.fireMissionIndex = e.getFireMissionIndex();
      f.location = disOf(e.getMunitionStartPoint());
      f.burst = burst;
      f.range = e.getFiringRange();
      const SFVec3f d{e.getMunitionEndPoint().x - e.getMunitionStartPoint().x,
                      e.getMunitionEndPoint().y - e.getMunitionStartPoint().y,
                      e.getMunitionEndPoint().z - e.getMunitionStartPoint().z};
      f.velocity = disOfF(d);
      ep.channel->send(header(now, f));
      post(ctx, n, "firedTime", std::any(SFTime{now}));
    }
    if (s.detonationPending) {
      s.detonationPending = false;
      dis::DetonationPdu d;
      d.firing = self;
      d.target = target;
      d.munition = munition;
      d.event = nextEvent();
      d.location = disOf(e.getDetonationLocation());
      d.relativeLocation = disOfF(e.getDetonationRelativeLocation());
      d.burst = burst;
      d.result = e.getDetonationResult();
      ep.channel->send(header(now, d));
      post(ctx, n, "isDetonated", std::any(SFBool{true}));
      post(ctx, n, "detonateTime", std::any(SFTime{now}));
    }
    if (s.collisionPending) {
      s.collisionPending = false;
      dis::CollisionPdu c;
      c.issuing = self;
      c.colliding = target;
      c.event = nextEvent();
      c.type = e.getCollisionType();
      c.velocity = disOfF(e.getLinearVelocity());
      ep.channel->send(header(now, c));
      post(ctx, n, "isCollided", std::any(SFBool{true}));
      post(ctx, n, "collideTime", std::any(SFTime{now}));
    }
  }

  // ── DISEntityManager ────────────────────────────────────────────────────

  /// §28.3.1: the most specific mapping; a 0 is a wildcard for it and the rest.
  static const x3d::nodes::DISEntityTypeMapping *mappingFor(const x3d::nodes::DISEntityManager &m,
                                                           const dis::EntityType &t) {
    const x3d::nodes::DISEntityTypeMapping *best = nullptr;
    int bestScore = -1;
    for (const auto &c : m.getChildren()) {
      const auto *map = dynamic_cast<const x3d::nodes::DISEntityTypeMapping *>(c.get());
      if (!map) continue;
      const int want[7] = {map->getKind(), map->getDomain(), map->getCountry(), map->getCategory(),
                           map->getSubcategory(), map->getSpecific(), map->getExtra()};
      const int have[7] = {t.kind, t.domain, t.country, t.category, t.subcategory, t.specific, t.extra};
      int score = 0;
      bool match = true;
      for (int i = 0; i < 7 && want[i] != 0; ++i, ++score)
        if (want[i] != have[i]) { match = false; break; }
      if (match && score > bestScore) {
        best = map;
        bestScore = score;
      }
    }
    return best;
  }

  void manage(X3DNode *n, NodeState &s, double now, X3DExecutionContext &ctx) {
    auto &m = *dynamic_cast<x3d::nodes::DISEntityManager *>(n);
    EndpointState *ep = channelFor(s, n);
    MFNode added, removed;
    const auto remove = [&](const dis::EntityId &id) {
      auto it = s.entities.find(id);
      if (it == s.entities.end()) return;
      removed.push_back(it->second);
      if (auto st = nodes_.find(it->second.get()); st != nodes_.end() && st->second.attached) setActive(it->second.get(), st->second, false, ctx);
      dropped_.push_back(it->second.get());
      s.entities.erase(it);
      s.entityHeard.erase(id);
    };
    if (ep) {
      const auto accepts = [&](const dis::EntityId &id) {
        return (m.getSiteID() == 0 || m.getSiteID() == id.site) &&
               (m.getApplicationID() == 0 || m.getApplicationID() == id.application);
      };
      std::vector<dis::EntityId> gone;
      std::vector<std::pair<dis::EntityId, dis::EntityStatePdu>> born;
      consume(s, *ep, [&](const dis::Received &r) {
        if (const auto *es = std::get_if<dis::EntityStatePdu>(&r.pdu.body); es && accepts(es->entity)) {
          s.entityHeard[es->entity] = now;
          if (!s.entities.contains(es->entity)) born.emplace_back(es->entity, *es);
        } else if (const auto *rm = std::get_if<dis::RemoveEntityPdu>(&r.pdu.body)) {
          gone.push_back(rm->originating);
        }
      });
      for (const auto &[id, state] : born) {
        if (s.entities.contains(id)) continue;
        auto node = createEntity(m, state, now);
        s.entities[id] = node;
        added.push_back(node);
      }
      for (const auto &id : gone) remove(id);
    }
    std::vector<dis::EntityId> stale;
    for (const auto &[id, heard] : s.entityHeard)
      if (now - heard > options_.entityTimeout) stale.push_back(id);
    for (const auto &id : stale) remove(id);
    if (!added.empty()) post(ctx, n, "addedEntities", std::any(added));
    if (!removed.empty()) post(ctx, n, "removedEntities", std::any(removed));
  }

  /// A networkReader EspduTransform for the entity, its model the mapping's
  /// url in an Inline (§28.3.1), placed at the entity's first state.
  std::shared_ptr<X3DNode> createEntity(const x3d::nodes::DISEntityManager &m,
                                        const dis::EntityStatePdu &state, double now) {
    auto node = x3d::nodes::X3DNodeFactory::create("EspduTransform");
    auto *e = dynamic_cast<x3d::nodes::EspduTransform *>(node.get());
    e->setNetworkMode(NetworkModeChoices::NETWORKREADER);
    e->setAddress(m.getAddress());
    e->setPort(m.getPort());
    e->setSiteID(state.entity.site);
    e->setApplicationID(state.entity.application);
    e->setEntityID(state.entity.entity);
    e->setTranslation(x3dOf(state.location));
    const auto r = dis::x3dRotationOfEuler(state.orientation);
    e->setRotation({static_cast<float>(r[0]), static_cast<float>(r[1]), static_cast<float>(r[2]),
                    static_cast<float>(r[3])});
    e->setLinearVelocity(x3dOf(state.linearVelocity));
    e->setDeadReckoning(state.deadReckoning);
    e->setForceID(state.forceId);
    e->setEntityKind(state.type.kind);
    e->setEntityDomain(state.type.domain);
    e->setEntityCountry(state.type.country);
    e->setEntityCategory(state.type.category);
    e->setEntitySubcategory(state.type.subcategory);
    e->setEntitySpecific(state.type.specific);
    e->setEntityExtra(state.type.extra);
    e->setMarking(state.marking);
    if (const auto *map = mappingFor(m, state.type)) {
      auto in = x3d::nodes::X3DNodeFactory::create("Inline");
      if (auto *inl = dynamic_cast<x3d::nodes::Inline *>(in.get())) inl->setUrl(map->getUrl());
      e->setChildren(MFNode{in});
    }
    // The entity is heard and dead-reckoned from its first PDU once attached.
    NodeState s;
    s.kind = Kind::Espdu;
    s.state = state;
    s.stateTime = now;
    s.lastHeard = now;
    s.primed = true;
    born_.emplace_back(node.get(), std::move(s));
    return node;
  }

  std::shared_ptr<dis::Network> network_;
  Options options_;
  std::map<dis::Endpoint, EndpointState> endpoints_;
  std::unordered_map<X3DNode *, NodeState> nodes_;
  std::vector<std::pair<X3DNode *, NodeState>> born_;
  std::vector<X3DNode *> dropped_;
  double lastNow_ = 0;
};

/** @brief Attach a DisSystem to `ctx` (attachStandardRuntime does). */
inline std::shared_ptr<DisSystem> installDis(X3DExecutionContext &ctx,
                                             std::shared_ptr<dis::Network> network = nullptr) {
  auto sys = std::make_shared<DisSystem>(std::move(network));
  ctx.addSystem(sys);
  return sys;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_DIS_SYSTEM_HPP
