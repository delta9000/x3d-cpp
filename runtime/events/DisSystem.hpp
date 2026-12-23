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

#include "CoreTypes.hpp"
#include "DisMath.hpp"
#include "DisPdu.hpp"
#include "OrderedNodeMap.hpp"
#include "X3DSystem.hpp"

#include <any>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace x3d::nodes {
class DISEntityManager;
class DISEntityTypeMapping;
class EspduTransform;
class TransmitterPdu;
} // namespace x3d::nodes

namespace x3d::runtime {

class Scene;
struct FieldAddress;

/** @brief DisSystem settings. */
struct DisOptions {
  double entityTimeout = 12.0; ///< seconds without a PDU before an entity is inactive
  int exercise = 1;            ///< exerciseID of written PDUs
  bool filterExercise = false; ///< read only PDUs of `exercise`
  std::size_t maxEntities = 1024; ///< entities one DISEntityManager creates at most
  std::size_t maxNewEntities = 16; ///< entities one DISEntityManager creates per tick at most; the rest wait
  std::size_t maxLog = 4096;   ///< PDUs buffered per endpoint between reads
};

class DisSystem : public System {
public:
  using Options = DisOptions;

  explicit DisSystem(std::shared_ptr<dis::Network> network = nullptr, Options options = {},
                     Scene *scene = nullptr);
  ~DisSystem() override;

  /** @brief Replace the network; endpoints reopen on the next update. */
  void setNetwork(std::shared_ptr<dis::Network> network);
  const std::shared_ptr<dis::Network> &network() const;
  void setOptions(const Options &options);
  const Options &options() const;

  /** @brief PDUs held for readers that have not yet read them, over all endpoints. */
  std::size_t bufferedPdus() const;
  void attach(X3DNode *node, X3DExecutionContext &ctx) override;
  void detach(X3DNode *node, X3DExecutionContext &ctx) override;
  void update(double now, X3DExecutionContext &ctx) override;

  /** @brief DIS timestamp (relative, 2^31 - 1 units per hour) of a scene time. */
  static std::uint32_t disTimestamp(double seconds);

private:
  enum class Kind { None, Espdu, Receiver, Signal, Transmitter, Manager };
  enum class Mode { StandAlone, Reader, Writer };

  /// What a reader listens for: its kind of node, its entity and, for a radio node, its radio.
  struct ReaderKey {
    Kind kind = Kind::None;
    dis::EntityId id;
    int radio = 0;
    auto operator<=>(const ReaderKey &) const = default;
  };
  struct LogEntry {
    std::uint64_t seq;
    dis::Received received;
  };
  struct EndpointState {
    std::shared_ptr<dis::Channel> channel;
    std::vector<LogEntry> log;
    std::uint64_t nextSeq = 1;
    /// The log's positions by reader, sorted, so that a reader does not scan
    /// the PDUs of every other one. Empty after the log changed.
    std::vector<std::pair<ReaderKey, std::size_t>> index;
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
    std::uint64_t managedTick = 0; // tickGeneration() of its last pass
    std::map<dis::EntityId, std::shared_ptr<X3DNode>> entities;
    std::map<dis::EntityId, double> entityHeard;
    std::map<dis::EntityId, dis::Received> waiting; // heard, not created yet: the newest Entity State

    x3d::nodes::EspduTransform *espdu(X3DNode *n) const;
  };

  static Kind kindOf(const X3DNode *n);

  // ── Field access shared by the four PDU nodes ───────────────────────────

  template <class F>
  static void withPduNode(X3DNode *n, F &&f);
  static Mode modeOf(X3DNode *n);
  static bool enabled(X3DNode *n);
  static dis::Endpoint endpointOf(X3DNode *n);
  static dis::EntityId idOf(X3DNode *n);
  static void post(X3DExecutionContext &ctx, X3DNode *n, const char *field, std::any value);

  // ── Network plumbing ────────────────────────────────────────────────────

  EndpointState *channelFor(NodeState &s, X3DNode *n);
  void pump(double now);
  void trimLogs();
  static ReaderKey readerKey(const dis::Pdu &pdu);
  static ReaderKey readerKey(X3DNode *n, Kind kind);
  static bool managerReads(const x3d::nodes::DISEntityManager &m, const NodeState &s, const dis::Pdu &pdu);

  template <class F>
  static void consume(NodeState &s, EndpointState &ep, const ReaderKey &key, F &&f);
  void announceMode(X3DNode *n, NodeState &s, X3DExecutionContext &ctx);
  void setActive(X3DNode *n, NodeState &s, bool active, X3DExecutionContext &ctx);

  // ── Readers ─────────────────────────────────────────────────────────────

  void read(X3DNode *n, NodeState &s, double now, X3DExecutionContext &ctx);
  static SFVec3f x3dOf(const dis::Vec3d &v);
  static SFVec3f x3dOf(const dis::Vec3 &v);
  static dis::Vec3d disOf(const SFVec3f &v);
  static dis::Vec3 disOfF(const SFVec3f &v);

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

    dis::Vec3d point(const SFVec3f &v) const;
    dis::Vec3 direction(const SFVec3f &v) const;
    SFVec3f localPoint(const dis::Vec3d &p) const;
    SFVec3f localDirection(const dis::Vec3 &v) const;
    dis::Orientation orientation(const SFRotation &r) const;
    SFRotation localRotation(const dis::Orientation &o) const;
    static SFVec3f f3(const dis::Vec3d &v);
  };

  static Frame frameOf(const x3d::nodes::EspduTransform &e, X3DExecutionContext &ctx);
  static void placeEntity(x3d::nodes::EspduTransform &e, const Frame &f, const dis::DeadReckoned &at,
                          X3DExecutionContext &ctx, X3DNode *n);
  void apply(X3DNode *n, NodeState &s, const dis::Received &r, X3DExecutionContext &ctx);
  static void applyEntityState(x3d::nodes::EspduTransform &e, const Frame &f, const dis::EntityStatePdu &b,
                               X3DExecutionContext &ctx, X3DNode *n);
  static void postArticulationValues(const x3d::core::MFFloat &previous, const x3d::core::MFFloat &values,
                              X3DExecutionContext &ctx, X3DNode *n);
  static void applyMunition(const dis::EntityId &target, const dis::EntityId &munition,
                            const dis::EntityId &event, const dis::BurstDescriptor &burst,
                            X3DExecutionContext &ctx, X3DNode *n);
  static void applyFire(const dis::FirePdu &b, const Frame &f, X3DExecutionContext &ctx, X3DNode *n, double now);
  static void applyDetonation(const dis::DetonationPdu &b, const Frame &f, X3DExecutionContext &ctx, X3DNode *n,
                              double now);
  static void applyTransmitter(const dis::TransmitterPdu &b, X3DExecutionContext &ctx, X3DNode *n);

  // ── Writers ─────────────────────────────────────────────────────────────

  void onWrite(X3DNode *n, const FieldAddress &a);
  static void setArticulation(X3DExecutionContext &ctx, x3d::nodes::EspduTransform &e, std::size_t i,
                              SFFloat value);
  dis::Pdu header(double now, dis::PduBody body) const;
  void retire(x3d::nodes::EspduTransform &e, NodeState &s, X3DExecutionContext &ctx);
  void write(X3DNode *n, NodeState &s, double now, X3DExecutionContext &ctx);
  dis::EntityStatePdu entityState(x3d::nodes::EspduTransform &e, NodeState &s, double now,
                                  X3DExecutionContext &ctx);
  static dis::TransmitterPdu transmitter(x3d::nodes::TransmitterPdu &t);
  void writeEvents(x3d::nodes::EspduTransform &e, NodeState &s, EndpointState &ep, double now,
                   X3DExecutionContext &ctx, X3DNode *n);

  // ── DISEntityManager ────────────────────────────────────────────────────

  static std::shared_ptr<nodes::DISEntityTypeMapping>
  mappingFor(const nodes::DISEntityManager &m, const dis::EntityType &t);
  void manage(X3DNode *n, NodeState &s, double now, X3DExecutionContext &ctx);
  std::shared_ptr<X3DNode> createEntity(const x3d::nodes::DISEntityManager &m,
                                        const dis::EntityStatePdu &state, double now, double pduTime,
                                        X3DExecutionContext &ctx);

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
std::shared_ptr<DisSystem> installDis(X3DExecutionContext &ctx,
                                      std::shared_ptr<dis::Network> network = nullptr);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_DIS_SYSTEM_HPP
