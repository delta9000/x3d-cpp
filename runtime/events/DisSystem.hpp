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
//   - A writer sends CreateEntity before its first Entity State PDU. When it
//     stops writing or leaves the scene it sends a last Entity State with the
//     deactivated appearance bit, then RemoveEntity.
//   - Entities heard nothing from for DisOptions::entityTimeout seconds
//     (12, the IEEE 1278.1 timeout of 2.4 heartbeats; clause 28 quotes 5 s
//     and allows another value) become inactive, as do entities whose
//     appearance says deactivated. A DISEntityManager removes both, and
//     entities a RemoveEntity PDU names as its receiving entity.
//   - A written angular velocity is the rotation change since the last write.
//   - An EspduTransform with non-zero geoCoords is placed on the globe: its
//     DIS location is geocentric, geoCoords plus translation in the local
//     tangent frame, and a reader keeps translation relative to geoCoords.
//     A DISEntityManager gives an entity heard farther than 1000 km from the
//     origin geoSystem "GC" and geoCoords at its first location.
#ifndef X3D_RUNTIME_DIS_SYSTEM_HPP
#define X3D_RUNTIME_DIS_SYSTEM_HPP

#include "OrderedNodeMap.hpp"
#include "DisMath.hpp"
#include "NodeKind.hpp"
#include "DisPdu.hpp"
#include "FieldRead.hpp"
#include "GeoNodes.hpp"
#include "InlineExpand.hpp"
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
#include <vector>

namespace x3d::runtime {

/** @brief DisSystem settings. */
struct DisOptions {
  double entityTimeout = 12.0; ///< seconds without a PDU before an entity is inactive
  int exercise = 1;            ///< exerciseID of written PDUs
  bool filterExercise = false; ///< read only PDUs of `exercise`
  std::size_t maxEntities = 1024; ///< entities one DISEntityManager creates at most
  std::size_t maxLog = 4096;   ///< PDUs buffered per endpoint between reads
};

class DisSystem : public System {
public:
  using Options = DisOptions;

  explicit DisSystem(std::shared_ptr<dis::Network> network = nullptr, Options options = {},
                     Scene *scene = nullptr)
      : network_(std::move(network)), options_(options), scene_(scene) {}
  ~DisSystem() override { retireCallbacksBeforeDestruction(); }

  /** @brief Replace the network; endpoints reopen on the next update. */
  void setNetwork(std::shared_ptr<dis::Network> network) {
    network_ = std::move(network);
    endpoints_.clear();
    // The new network has not heard any entity: writers send CreateEntity again.
    for (auto &[node, s] : nodes_) {
      s.channelOpen = false;
      s.created = false;
    }
  }
  const std::shared_ptr<dis::Network> &network() const { return network_; }

  void setOptions(const Options &options) { options_ = options; }
  const Options &options() const { return options_; }

  /** @brief PDUs held for readers that have not yet read them, over all endpoints. */
  std::size_t bufferedPdus() const {
    std::size_t n = 0;
    for (const auto &[e, ep] : endpoints_) n += ep.log.size();
    return n;
  }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (!hasNodeKind(node, kKindDis)) return;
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
      return ctx.guardCallback(*this, [&ctx, e, i](const SFFloat &v) { setArticulation(ctx, *e, i, v); });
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
    if (it->second.created && it->second.mode == Mode::Writer) retire(*it->second.espdu(node), it->second, ctx);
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
    nodes_.erase(node);
  }

  void update(double now, X3DExecutionContext &ctx) override {
    lastNow_ = now;
    pump(now);
    for (auto &[node, s] : nodes_) {
      if (!s.attached) continue; // created by a manager, not yet in the scene
      announceMode(node, s, ctx);
      if (s.kind == Kind::Manager) manage(node, s, now, ctx);
      else if (s.mode == Mode::Reader) {
        if (s.created && s.kind == Kind::Espdu) { // was a writer: retire its entity
          retire(*s.espdu(node), s, ctx);
          s.created = false;
        }
        read(node, s, now, ctx);
      }
      else if (s.mode == Mode::Writer) write(node, s, now, ctx);
      else if (s.created && s.kind == Kind::Espdu) {
        retire(*s.espdu(node), s, ctx); // left networkWriter
        s.created = false;
      }
    }
    // Entities a manager created or dropped during the loop.
    for (auto &[node, state] : born_) nodes_.try_emplace(node, std::move(state));
    born_.clear();
    for (X3DNode *node : dropped_)
      if (auto it = nodes_.find(node); it != nodes_.end() && !it->second.attached) nodes_.erase(node);
    dropped_.clear();
    trimLogs();
  }

  /** @brief DIS timestamp (relative, 2^31 - 1 units per hour) of a scene time. */
  static std::uint32_t disTimestamp(double seconds) {
    const double hour = std::fmod(std::max(0.0, seconds), 3600.0) / 3600.0;
    return static_cast<std::uint32_t>(hour * dis::kTimestampUnitsPerHour) << 1;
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
    double primedTime = 0; // that PDU's timestamp (Received::pduTime)
    std::optional<Mode> announced;
    Mode mode = Mode::StandAlone;
    dis::Endpoint endpoint;
    bool channelOpen = false;
    std::uint64_t readSeq = 0;
    bool consumes = false; // reads its endpoint's log (a manager, or readInterval > 0)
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
    dis::Vec3 angularVelocity;
    bool detonationPending = false, collisionPending = false;
    // Manager.
    std::map<dis::EntityId, std::shared_ptr<X3DNode>> entities;
    std::map<dis::EntityId, double> entityHeard;
    std::size_t refused = 0; // new entities dropped at maxEntities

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
    else (void)ctx.postPhysicalEvent(n, field, std::move(value));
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

  void pump(double now) {
    for (auto &[e, ep] : endpoints_) {
      if (!ep.channel) continue;
      for (auto &r : ep.channel->receive()) {
        if (options_.filterExercise && r.pdu.exercise != options_.exercise) continue;
        dis::sanitize(r.pdu);
        r.arrival = now;
        r.pduTime = dis::pduSceneTime(r.pdu.timestamp, now);
        ep.log.push_back({ep.nextSeq++, std::move(r)});
      }
      // A slow reader loses the oldest PDUs rather than growing the log.
      if (ep.log.size() > options_.maxLog)
        ep.log.erase(ep.log.begin(), ep.log.begin() + static_cast<std::ptrdiff_t>(ep.log.size() - options_.maxLog));
    }
  }

  void trimLogs() {
    for (auto &[e, ep] : endpoints_) {
      std::uint64_t keepFrom = ep.nextSeq;
      for (const auto &[n, s] : nodes_)
        if (s.channelOpen && s.endpoint == e && s.mode == Mode::Reader && s.consumes)
          keepFrom = std::min(keepFrom, s.readSeq + 1);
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
      post(ctx, n, "timestamp", std::any(SFTime{s.primedTime}));
    }
    s.consumes = interval > 0;
    if (ep && interval > 0 && now - s.lastRead >= interval - 1e-9) {
      s.lastRead = now;
      const dis::EntityId id = idOf(n);
      int radio = 0;
      if (auto *r = dynamic_cast<x3d::nodes::ReceiverPdu *>(n)) radio = r->getRadioID();
      if (auto *g = dynamic_cast<x3d::nodes::SignalPdu *>(n)) radio = g->getRadioID();
      if (auto *t = dynamic_cast<x3d::nodes::TransmitterPdu *>(n)) radio = t->getRadioID();
      // Discrete PDUs apply in order; of the Entity States only the newest.
      const dis::Received *latest = nullptr;
      const auto heard = [&](const dis::Received &r) {
        s.lastHeard = r.arrival;
        post(ctx, n, "timestamp", std::any(SFTime{r.pduTime}));
        if (r.rtpHeader) post(ctx, n, "isRtpHeaderHeard", std::any(SFBool{true}));
      };
      consume(s, *ep, [&](const dis::Received &r) {
        if (!applies(r.pdu, id, radio, s.kind)) return;
        if (std::holds_alternative<dis::EntityStatePdu>(r.pdu.body)) {
          latest = &r;
          return;
        }
        heard(r);
        setActive(n, s, true, ctx);
        apply(n, s, r, ctx);
      });
      if (latest) {
        heard(*latest);
        const auto &es = std::get<dis::EntityStatePdu>(latest->pdu.body);
        setActive(n, s, (es.appearance & dis::kAppearanceDeactivated) == 0, ctx);
        apply(n, s, *latest, ctx);
      }
    }
    if (s.active && now - s.lastHeard > options_.entityTimeout) setActive(n, s, false, ctx);
    // Dead reckoning extrapolates a live entity; an inactive one (timed out or
    // flagged deactivated) holds its last placement.
    if (s.kind == Kind::Espdu && s.active && s.state && now > s.lastDr) {
      s.lastDr = now;
      auto &e = *s.espdu(n);
      placeEntity(e, frameOf(e, ctx), dis::deadReckon(*s.state, now - s.stateTime), ctx, n);
    }
  }

  static bool applies(const dis::Pdu &pdu, const dis::EntityId &id, int radio, Kind kind) {
    using dis::CollisionPdu;
    using dis::CreateEntityPdu;
    using dis::DetonationPdu;
    using dis::EntityStatePdu;
    using dis::FirePdu;
    using dis::ReceiverPdu;
    using dis::RemoveEntityPdu;
    using dis::SignalPdu;
    using dis::TransmitterPdu;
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

  /**
   * @brief How an EspduTransform's X3D fields map to DIS world coordinates:
   *        DIS = origin + w · (X3D local), body R_dis = w · R · bᵀ (b the
   *        §28.3.3 axis change). Without geoCoords w is b and origin 0; with
   *        them origin is geoCoords as geocentric metres and w the local
   *        tangent frame (east, up, south).
   */
  struct Frame {
    dis::Vec3d origin;
    dis::Mat3 w = dis::x3dToDisBasis();

    dis::Vec3d point(const SFVec3f &v) const { return dis::add(origin, w * dis::Vec3d{v.x, v.y, v.z}); }
    dis::Vec3 direction(const SFVec3f &v) const { return dis::toF(w * dis::Vec3d{v.x, v.y, v.z}); }
    SFVec3f localPoint(const dis::Vec3d &p) const {
      return f3(w.transposed() * dis::Vec3d{p.x - origin.x, p.y - origin.y, p.z - origin.z});
    }
    SFVec3f localDirection(const dis::Vec3 &v) const { return f3(w.transposed() * dis::toD(v)); }
    dis::Orientation orientation(const SFRotation &r) const {
      return dis::toEuler(w * dis::axisAngle(r.x, r.y, r.z, r.angle) * dis::x3dToDisBasis().transposed());
    }
    SFRotation localRotation(const dis::Orientation &o) const {
      const auto a = dis::toAxisAngle(w.transposed() * dis::fromEuler(o) * dis::x3dToDisBasis());
      return {static_cast<float>(a[0]), static_cast<float>(a[1]), static_cast<float>(a[2]),
              static_cast<float>(a[3])};
    }
    static SFVec3f f3(const dis::Vec3d &v) {
      return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
    }
  };

  static Frame frameOf(const x3d::nodes::EspduTransform &e, X3DExecutionContext &ctx) {
    Frame f;
    const SFVec3d c = e.getGeoCoords();
    if (c.x == 0 && c.y == 0 && c.z == 0) return f;
    const geo::GeoSystem sys = geo::systemOf(e);
    const auto &p = ctx.geoProjection();
    double lat = 0, lon = 0, h = 0;
    SFVec3d gc;
    if (!geo::toGeodetic(sys, c, lat, lon, h, p) || !p.geodeticToGeocentric(sys.ellipsoid, lat, lon, h, gc))
      return f;
    const geo::LocalBasis b = geo::localBasis(lat, lon);
    const SFVec3d cols[3] = {b.east, b.up, b.south};
    for (int j = 0; j < 3; ++j) {
      f.w.m[0][j] = cols[j].x;
      f.w.m[1][j] = cols[j].y;
      f.w.m[2][j] = cols[j].z;
    }
    f.origin = {gc.x, gc.y, gc.z};
    return f;
  }

  static void placeEntity(x3d::nodes::EspduTransform &e, const Frame &f, const dis::DeadReckoned &at,
                          X3DExecutionContext &ctx, X3DNode *n) {
    const SFVec3f t = f.localPoint(at.location);
    const SFRotation rot = f.localRotation(at.orientation);
    if (!(e.getTranslation() == t)) post(ctx, n, "translation", std::any(t));
    if (!(e.getRotation() == rot)) post(ctx, n, "rotation", std::any(rot));
  }

  void apply(X3DNode *n, NodeState &s, const dis::Received &r, X3DExecutionContext &ctx) {
    using dis::CollisionPdu;
    using dis::DetonationPdu;
    using dis::EntityStatePdu;
    using dis::FirePdu;
    using dis::ReceiverPdu;
    using dis::SignalPdu;
    using dis::TransmitterPdu;
    const double now = r.arrival;
    std::visit([&](const auto &b) {
      using T = std::decay_t<decltype(b)>;
      if constexpr (std::is_same_v<T, EntityStatePdu>) {
        // Dead reckoning runs from the arrival time, not the poll time.
        s.state = b;
        s.stateTime = now;
        s.lastDr = -1e300;
        applyEntityState(*s.espdu(n), frameOf(*s.espdu(n), ctx), b, ctx, n);
      } else if constexpr (std::is_same_v<T, FirePdu>) {
        applyFire(b, frameOf(*s.espdu(n), ctx), ctx, n, now);
      } else if constexpr (std::is_same_v<T, DetonationPdu>) {
        applyDetonation(b, frameOf(*s.espdu(n), ctx), ctx, n, now);
      } else if constexpr (std::is_same_v<T, CollisionPdu>) {
        // As Fire and Detonation: the other entity in the event* IDs.
        post(ctx, n, "collisionType", std::any(SFInt32{b.type}));
        post(ctx, n, "eventSiteID", std::any(SFInt32{b.colliding.site}));
        post(ctx, n, "eventApplicationID", std::any(SFInt32{b.colliding.application}));
        post(ctx, n, "eventEntityID", std::any(SFInt32{b.colliding.entity}));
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
    }, r.pdu.body);
  }

  static void applyEntityState(x3d::nodes::EspduTransform &e, const Frame &f, const dis::EntityStatePdu &b,
                               X3DExecutionContext &ctx, X3DNode *n) {
    placeEntity(e, f, {b.location, b.orientation}, ctx, n);
    post(ctx, n, "linearVelocity", std::any(f.localDirection(b.linearVelocity)));
    post(ctx, n, "linearAcceleration", std::any(f.localDirection(b.linearAcceleration)));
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
      values.push_back(a.value());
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

  static void applyFire(const dis::FirePdu &b, const Frame &f, X3DExecutionContext &ctx, X3DNode *n, double now) {
    applyMunition(b.target, b.munition, b.event, b.burst, ctx, n);
    post(ctx, n, "fireMissionIndex", std::any(SFInt32{b.fireMissionIndex}));
    post(ctx, n, "firingRange", std::any(SFFloat{b.range}));
    post(ctx, n, "munitionStartPoint", std::any(f.localPoint(b.location)));
    // The end point lies along the munition's velocity, at the firing range.
    const dis::Vec3d v = dis::toD(b.velocity);
    const double speed = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    const dis::Vec3d end = speed > 0 ? dis::add(b.location, dis::scale(v, b.range / speed)) : b.location;
    post(ctx, n, "munitionEndPoint", std::any(f.localPoint(end)));
    post(ctx, n, "fired1", std::any(SFBool{true}));
    post(ctx, n, "firedTime", std::any(SFTime{now}));
  }

  static void applyDetonation(const dis::DetonationPdu &b, const Frame &f, X3DExecutionContext &ctx, X3DNode *n,
                              double now) {
    applyMunition(b.target, b.munition, b.event, b.burst, ctx, n);
    post(ctx, n, "detonationLocation", std::any(f.localPoint(b.location)));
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
    // frequency is SFInt32 in X3D: hertz above 2^31 - 1 saturate.
    post(ctx, n, "frequency", std::any(SFInt32{static_cast<int>(std::clamp(b.frequency, 0.0, 2147483647.0))}));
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

  /** @brief set_articulationParameterValueN (§28.3.3): store the value, bump its change indicator and
   *         send articulationParameterValueN_changed. */
  static void setArticulation(X3DExecutionContext &ctx, x3d::nodes::EspduTransform &e, std::size_t i,
                              SFFloat value) {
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
    const std::string changed = "articulationParameterValue" + std::to_string(i) + "_changed";
    post(ctx, &e, changed.c_str(), std::any(value));
  }

  dis::Pdu header(double now, dis::PduBody body) const {
    dis::Pdu p;
    p.exercise = options_.exercise;
    p.timestamp = disTimestamp(now);
    p.body = std::move(body);
    return p;
  }

  /// A writer stops: a last Entity State marked deactivated, then RemoveEntity.
  void retire(x3d::nodes::EspduTransform &e, NodeState &s, X3DExecutionContext &ctx) {
    auto it = endpoints_.find(endpointOf(&e));
    if (it == endpoints_.end() || !it->second.channel) return;
    dis::EntityStatePdu last = entityState(e, s, lastNow_, ctx);
    last.appearance |= dis::kAppearanceDeactivated;
    it->second.channel->send(header(lastNow_, last));
    dis::RemoveEntityPdu r;
    r.originating = idOf(&e);
    r.receiving = r.originating;
    it->second.channel->send(header(lastNow_, r));
  }

  void write(X3DNode *n, NodeState &s, double now, X3DExecutionContext &ctx) {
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
    case Kind::Espdu: ep->channel->send(header(now, entityState(*s.espdu(n), s, now, ctx))); break;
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

  dis::EntityStatePdu entityState(x3d::nodes::EspduTransform &e, NodeState &s, double now,
                                  X3DExecutionContext &ctx) {
    const Frame f = frameOf(e, ctx);
    dis::EntityStatePdu b;
    b.entity = idOf(&e);
    b.forceId = e.getForceID();
    b.type = {e.getEntityKind(), e.getEntityDomain(), e.getEntityCountry(), e.getEntityCategory(),
              e.getEntitySubcategory(), e.getEntitySpecific(), e.getEntityExtra()};
    b.location = f.point(e.getTranslation());
    b.orientation = f.orientation(e.getRotation());
    b.linearVelocity = f.direction(e.getLinearVelocity());
    b.linearAcceleration = f.direction(e.getLinearAcceleration());
    b.deadReckoning = e.getDeadReckoning();
    const dis::Mat3 now3 = dis::fromEuler(b.orientation);
    if (!s.lastRotation || now > s.lastRotationTime) {
      if (s.lastRotation) s.angularVelocity = dis::angularVelocity(*s.lastRotation, now3, now - s.lastRotationTime);
      s.lastRotation = now3;
      s.lastRotationTime = now;
    }
    b.angularVelocity = s.angularVelocity;
    b.marking = e.getMarking().substr(0, 11);
    // The Entity State PDU's articulation count is an 8-bit field: an
    // authored count past 255 cannot be sent and would size the vector.
    const auto count = static_cast<std::size_t>(std::clamp(e.getArticulationParameterCount(), 0, 255));
    const auto &values = e.getArticulationParameterArray();
    const auto at = [](const MFInt32 &v, std::size_t i) { return i < v.size() ? v[i] : 0; };
    for (std::size_t i = 0; i < count; ++i)
      b.articulation.push_back(dis::ArticulationParameter::articulated(
          at(e.getArticulationParameterDesignatorArray(), i), at(e.getArticulationParameterChangeIndicatorArray(), i),
          at(e.getArticulationParameterIdPartAttachedToArray(), i), at(e.getArticulationParameterTypeArray(), i),
          i < values.size() ? values[i] : 0.0f));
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
    const Frame frame = frameOf(e, ctx);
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
      f.location = frame.point(e.getMunitionStartPoint());
      f.burst = burst;
      f.range = e.getFiringRange();
      // X3D has no munition speed: the velocity points from start to end
      // with the magnitude of that distance (a one-second flight).
      const SFVec3f d{e.getMunitionEndPoint().x - e.getMunitionStartPoint().x,
                      e.getMunitionEndPoint().y - e.getMunitionStartPoint().y,
                      e.getMunitionEndPoint().z - e.getMunitionStartPoint().z};
      f.velocity = frame.direction(d);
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
      d.location = frame.point(e.getDetonationLocation());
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
      c.velocity = frame.direction(e.getLinearVelocity()); // X3D carries no mass or contact point
      ep.channel->send(header(now, c));
      post(ctx, n, "isCollided", std::any(SFBool{true}));
      post(ctx, n, "collideTime", std::any(SFTime{now}));
    }
  }

  // ── DISEntityManager ────────────────────────────────────────────────────

  /// §28.3.1: the most specific mapping; a 0 is a wildcard for it and the rest.
  static std::shared_ptr<nodes::DISEntityTypeMapping>
  mappingFor(const nodes::DISEntityManager &m, const dis::EntityType &t) {
    std::shared_ptr<nodes::DISEntityTypeMapping> best;
    int bestScore = -1;
    for (const auto &c : m.getChildren()) {
      const auto map = std::dynamic_pointer_cast<nodes::DISEntityTypeMapping>(c);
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
      std::map<dis::EntityId, const dis::Received *> born; // the log outlives this read
      consume(s, *ep, [&](const dis::Received &r) {
        if (const auto *es = std::get_if<dis::EntityStatePdu>(&r.pdu.body); es && accepts(es->entity)) {
          if (es->appearance & dis::kAppearanceDeactivated) {
            born.erase(es->entity);
            gone.push_back(es->entity); // retired by its simulation
            return;
          }
          if (s.entities.contains(es->entity)) {
            s.entityHeard[es->entity] = r.arrival;
          } else if (born.contains(es->entity) || s.entities.size() + born.size() < options_.maxEntities) {
            born[es->entity] = &r;
          } else {
            ++s.refused;
          }
        } else if (const auto *rm = std::get_if<dis::RemoveEntityPdu>(&r.pdu.body)) {
          born.erase(rm->receiving);
          gone.push_back(rm->receiving);
        }
      });
      for (const auto &[id, r] : born) {
        auto node = createEntity(m, std::get<dis::EntityStatePdu>(r->pdu.body), r->arrival, r->pduTime, ctx);
        s.entities[id] = node;
        s.entityHeard[id] = r->arrival;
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
                                        const dis::EntityStatePdu &state, double now, double pduTime,
                                        X3DExecutionContext &ctx) {
    auto node = x3d::nodes::X3DNodeFactory::create("EspduTransform");
    auto *e = dynamic_cast<x3d::nodes::EspduTransform *>(node.get());
    e->setNetworkMode(NetworkModeChoices::NETWORKREADER);
    e->setAddress(m.getAddress());
    e->setPort(m.getPort());
    e->setSiteID(state.entity.site);
    e->setApplicationID(state.entity.application);
    e->setEntityID(state.entity.entity);
    const dis::Vec3d &p = state.location;
    if (std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z) > kGeocentricRadius) {
      // A geocentric location: anchor the entity on the globe there.
      e->setGeoSystemUnchecked(MFString{"GC"}); // initializeOnly: set before the node is attached
      e->setGeoCoords({p.x, p.y, p.z});
    }
    const Frame f = frameOf(*e, ctx);
    e->setTranslation(f.localPoint(state.location));
    e->setRotation(f.localRotation(state.orientation));
    e->setLinearVelocity(f.localDirection(state.linearVelocity));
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
    if (const auto map = mappingFor(m, state.type)) {
      auto model = std::make_shared<nodes::Inline>();
      model->setUrl(map->getUrl());
      if (scene_) inline_detail::inheritInlineSource(*scene_, model, map);
      e->setChildren(MFNode{model});
    }
    // The entity is heard and dead-reckoned from its first PDU once attached.
    NodeState s;
    s.kind = Kind::Espdu;
    s.state = state;
    s.stateTime = now;
    s.lastHeard = now;
    s.primed = true;
    s.primedTime = pduTime;
    born_.emplace_back(node.get(), std::move(s));
    return node;
  }

  /// Locations farther than this from the origin (metres) are geocentric.
  static constexpr double kGeocentricRadius = 1.0e6;

  std::shared_ptr<dis::Network> network_;
  Options options_;
  Scene *scene_;
  std::map<dis::Endpoint, EndpointState> endpoints_;
  OrderedNodeMap<X3DNode, NodeState> nodes_;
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
