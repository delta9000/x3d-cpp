// §28 DIS: the PDUs the X3D DIS nodes read and write, decoded into plain
// structs, and the network seam that carries them. The SDK takes no DIS or
// socket dependency: a host supplies a DisNetwork (the optional
// runtime/io/dis backend encodes IEEE 1278.1 PDUs with open-dis-cpp and moves
// them over UDP). Locations, velocities and accelerations are in the DIS
// coordinate system of the X3D DIS nodes: (x, -z, y) of the X3D axes (§28.3.3).
#ifndef X3D_RUNTIME_DIS_PDU_HPP
#define X3D_RUNTIME_DIS_PDU_HPP

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>

namespace x3d::runtime::dis {

struct Vec3d {
  double x = 0, y = 0, z = 0;
  bool operator==(const Vec3d &) const = default;
};
struct Vec3 {
  float x = 0, y = 0, z = 0;
  bool operator==(const Vec3 &) const = default;
};

/** @brief Site, application and entity numbers (an EntityID; a radio adds radioID). */
struct EntityId {
  int site = 0, application = 0, entity = 0;
  bool operator==(const EntityId &) const = default;
  auto operator<=>(const EntityId &) const = default;
};

/** @brief The seven-part DIS entity type. */
struct EntityType {
  int kind = 0, domain = 0, country = 0, category = 0, subcategory = 0, specific = 0, extra = 0;
  bool operator==(const EntityType &) const = default;
};

/**
 * @brief One articulation parameter record (IEEE 1278.1 articulation
 *        parameter; a variable parameter record in DIS 7).
 *
 * The parameter value is a 64-bit field whose layout depends on the
 * designator. For an articulated part (designator 0) it is a 32-bit float
 * followed by 32 zero bits; value() and setValue() read and write that float.
 * For an attached part (designator 1) it is the attached entity's type.
 */
struct ArticulationParameter {
  int designator = 0;      ///< parameterTypeDesignator
  int changeIndicator = 0;
  int attachedTo = 0;      ///< partAttachedTo
  int type = 0;            ///< parameterType
  std::uint64_t bits = 0;  ///< parameterValue, the 64-bit field as it is on the wire (big-endian order)

  /** @brief The articulated-part value: the float in the first 32 bits (0 when not finite). */
  float value() const {
    const float v = std::bit_cast<float>(static_cast<std::uint32_t>(bits >> 32));
    return std::isfinite(v) ? v : 0.0f;
  }
  /** @brief Set the articulated-part value: the float, then 32 zero bits. */
  void setValue(float v) { bits = std::uint64_t{std::bit_cast<std::uint32_t>(v)} << 32; }

  /** @brief A record whose value field holds the float `v` (an articulated part's layout). */
  static ArticulationParameter articulated(int designator, int changeIndicator, int attachedTo, int type, float v) {
    ArticulationParameter a{designator, changeIndicator, attachedTo, type};
    a.setValue(v);
    return a;
  }
  bool operator==(const ArticulationParameter &) const = default;
};

/** @brief A munition burst (FirePDU and DetonationPDU). */
struct BurstDescriptor {
  EntityType munition;
  int warhead = 0, fuse = 0, quantity = 0, rate = 0;
  bool operator==(const BurstDescriptor &) const = default;
};

/** @brief Euler angles psi, theta, phi in radians (DIS orientation). */
struct Orientation {
  float psi = 0, theta = 0, phi = 0;
  bool operator==(const Orientation &) const = default;
};

struct EntityStatePdu {
  EntityId entity;
  int forceId = 0;
  EntityType type, alternativeType;
  Vec3 linearVelocity;
  Vec3d location;
  Orientation orientation;
  int deadReckoning = 0;          ///< deadReckoningAlgorithm
  Vec3 linearAcceleration;        ///< dead reckoning linear acceleration
  Vec3 angularVelocity;           ///< dead reckoning angular velocity (body axes, rad/s)
  std::uint32_t appearance = 0;   ///< entity appearance word (bit 23: deactivated)
  std::string marking;            ///< at most 11 characters
  std::vector<ArticulationParameter> articulation;
  bool operator==(const EntityStatePdu &) const = default;
};

struct FirePdu {
  EntityId firing, target, munition, event; ///< event: site, application, event number
  int fireMissionIndex = 0;
  Vec3d location;
  BurstDescriptor burst;
  Vec3 velocity;
  float range = 0;
  bool operator==(const FirePdu &) const = default;
};

struct DetonationPdu {
  EntityId firing, target, munition, event;
  Vec3 velocity;
  Vec3d location;                 ///< world (DIS) coordinates
  BurstDescriptor burst;
  Vec3 relativeLocation;          ///< in the target entity's coordinates
  int result = 0;
  std::vector<ArticulationParameter> articulation;
  bool operator==(const DetonationPdu &) const = default;
};

struct CollisionPdu {
  EntityId issuing, colliding, event;
  int type = 0;
  Vec3 velocity;
  float mass = 0;
  Vec3 location;                  ///< relative to the issuing entity
  bool operator==(const CollisionPdu &) const = default;
};

/** @brief CreateEntityPDU and RemoveEntityPDU share this body. */
struct EntityManagementPdu {
  EntityId originating, receiving;
  int requestId = 0;
  bool operator==(const EntityManagementPdu &) const = default;
};
struct CreateEntityPdu : EntityManagementPdu {};
struct RemoveEntityPdu : EntityManagementPdu {};

struct TransmitterPdu {
  EntityId entity;
  int radioId = 0;
  EntityType radioType;           ///< kind, domain, country, category; subcategory = nomenclature version, specific = nomenclature
  int transmitState = 0, inputSource = 0;
  Vec3d antennaLocation;
  Vec3 relativeAntennaLocation;
  int antennaPatternType = 0, antennaPatternLength = 0;
  double frequency = 0;
  float transmitFrequencyBandwidth = 0, power = 0;
  int modulationSpreadSpectrum = 0, modulationMajor = 0, modulationDetail = 0, modulationSystem = 0;
  int cryptoSystem = 0, cryptoKeyId = 0, lengthOfModulationParameters = 0;
  /// The variable parts, in octets. A writer with only the lengths sends that many zero octets.
  std::vector<std::uint8_t> modulationParameters, antennaPattern;
  bool operator==(const TransmitterPdu &) const = default;
};

struct ReceiverPdu {
  EntityId entity;
  int radioId = 0;
  int receiverState = 0;
  float receivedPower = 0;
  EntityId transmitter;
  int transmitterRadioId = 0;
  bool operator==(const ReceiverPdu &) const = default;
};

struct SignalPdu {
  EntityId entity;
  int radioId = 0;
  int encodingScheme = 0, tdlType = 0, sampleRate = 0, samples = 0;
  int dataLength = 0;             ///< bits
  std::vector<std::uint8_t> data;
  bool operator==(const SignalPdu &) const = default;
};

using PduBody = std::variant<EntityStatePdu, FirePdu, DetonationPdu, CollisionPdu, CreateEntityPdu,
                             RemoveEntityPdu, TransmitterPdu, ReceiverPdu, SignalPdu>;

/** @brief One PDU with its header fields. */
struct Pdu {
  int protocolVersion = 6;
  int exercise = 1;
  std::uint32_t timestamp = 0;    ///< the DIS header timestamp
  PduBody body;
  bool operator==(const Pdu &) const = default;
};

/** @brief Where a DIS node talks: its common network fields (§28.2.3). */
struct Endpoint {
  std::string address = "localhost";
  int port = 0;
  std::string multicastRelayHost;
  int multicastRelayPort = 0;
  bool rtpHeaderExpected = false;
  bool operator==(const Endpoint &) const = default;
  auto operator<=>(const Endpoint &) const = default;
};

struct Received {
  Pdu pdu;
  bool rtpHeader = false;         ///< an RTP header preceded the PDU
  double arrival = 0;             ///< scene time it was taken from the channel (set by DisSystem)
  double pduTime = 0;             ///< the PDU's header timestamp as a scene time (pduSceneTime; set by DisSystem)
};

/// DIS timestamps count 2^31 - 1 units per hour in their upper 31 bits.
inline constexpr double kTimestampUnitsPerHour = 2147483647.0;

/**
 * @brief Seconds past the hour of a DIS header timestamp. The low bit (1:
 *        absolute, 0: relative) does not change the count.
 */
inline double secondsPastHour(std::uint32_t timestamp) {
  return static_cast<double>(timestamp >> 1) * 3600.0 / kTimestampUnitsPerHour;
}

/**
 * @brief The DIS header timestamp of a received PDU as a scene time: its
 *        seconds past the hour, placed in the hour that puts it nearest
 *        `arrival` (so a PDU stamped just before the hour that arrives just
 *        after it reads as the previous hour).
 */
inline double pduSceneTime(std::uint32_t timestamp, double arrival) {
  const double past = secondsPastHour(timestamp);
  double t = std::floor(arrival / 3600.0) * 3600.0 + past;
  if (t - arrival > 1800.0) t -= 3600.0;
  else if (arrival - t > 1800.0) t += 3600.0;
  return t;
}

/// Appearance bit 23: the entity is deactivated (IEEE 1278.1 appearance "state").
inline constexpr std::uint32_t kAppearanceDeactivated = 1u << 23;

/// The largest location or distance taken from the network, in metres (over six astronomical units).
inline constexpr double kMaxNetworkDistance = 1e12;
/// The largest velocity, acceleration or angular velocity taken from the network, in SI units.
inline constexpr double kMaxNetworkRate = 1e9;

/**
 * @brief Make a PDU's numbers safe for transforms and dead reckoning:
 *        non-finite ones become 0, and distances and rates are clamped to
 *        kMaxNetworkDistance and kMaxNetworkRate, so that no float field
 *        computed from them overflows to infinity.
 */
inline void sanitize(Pdu &pdu) {
  const auto f = [](auto &v) {
    if (!std::isfinite(v)) v = 0;
  };
  const auto within = [&](auto &v, double limit) {
    f(v);
    v = static_cast<std::decay_t<decltype(v)>>(std::clamp<double>(v, -limit, limit));
  };
  const auto v3 = [&](auto &v, double limit) {
    within(v.x, limit);
    within(v.y, limit);
    within(v.z, limit);
  };
  // An articulated part's float; an attached part's value is an entity type, not a number.
  const auto articulation = [](std::vector<ArticulationParameter> &records) {
    for (auto &a : records)
      if (a.designator == 0 && !std::isfinite(std::bit_cast<float>(static_cast<std::uint32_t>(a.bits >> 32))))
        a.setValue(0.0f);
  };
  std::visit(
      [&](auto &b) {
        using T = std::decay_t<decltype(b)>;
        if constexpr (std::is_same_v<T, EntityStatePdu>) {
          v3(b.linearVelocity, kMaxNetworkRate);
          v3(b.location, kMaxNetworkDistance);
          f(b.orientation.psi);
          f(b.orientation.theta);
          f(b.orientation.phi);
          v3(b.linearAcceleration, kMaxNetworkRate);
          v3(b.angularVelocity, kMaxNetworkRate);
          articulation(b.articulation);
        } else if constexpr (std::is_same_v<T, FirePdu>) {
          v3(b.location, kMaxNetworkDistance);
          v3(b.velocity, kMaxNetworkRate);
          within(b.range, kMaxNetworkDistance);
        } else if constexpr (std::is_same_v<T, DetonationPdu>) {
          v3(b.velocity, kMaxNetworkRate);
          v3(b.location, kMaxNetworkDistance);
          v3(b.relativeLocation, kMaxNetworkDistance);
          articulation(b.articulation);
        } else if constexpr (std::is_same_v<T, CollisionPdu>) {
          v3(b.velocity, kMaxNetworkRate);
          f(b.mass);
          v3(b.location, kMaxNetworkDistance);
        } else if constexpr (std::is_same_v<T, TransmitterPdu>) {
          v3(b.antennaLocation, kMaxNetworkDistance);
          v3(b.relativeAntennaLocation, kMaxNetworkDistance);
          f(b.frequency);
          f(b.transmitFrequencyBandwidth);
          f(b.power);
        } else if constexpr (std::is_same_v<T, ReceiverPdu>) {
          f(b.receivedPower);
        }
      },
      pdu.body);
}

/** @brief An open endpoint. Calls come from the thread that ticks the scene. */
class Channel {
public:
  virtual ~Channel() = default;
  virtual void send(const Pdu &pdu) = 0;
  /** @brief Every PDU received since the last call, oldest first. */
  virtual std::vector<Received> receive() = 0;
};

/** @brief The host's DIS transport. open() returns null when it cannot open. */
class Network {
public:
  virtual ~Network() = default;
  virtual std::shared_ptr<Channel> open(const Endpoint &endpoint) = 0;
};

/**
 * @brief An in-process network: every channel on the same address and port
 *        receives what any channel there sends, its own sends included (as a
 *        multicast socket with loopback does). For tests and for scenes that
 *        share one process and run on one thread at a time.
 */
class LoopbackNetwork : public Network {
public:
  std::shared_ptr<Channel> open(const Endpoint &endpoint) override {
    auto channel = std::make_shared<LoopChannel>(this, key(endpoint), endpoint.rtpHeaderExpected);
    groups_[channel->group].push_back(channel);
    return channel;
  }

  /** @brief Deliver `pdu` to every channel on `endpoint` as if a remote host sent it. */
  void inject(const Endpoint &endpoint, const Pdu &pdu, bool rtpHeader = false) {
    deliver(key(endpoint), pdu, rtpHeader);
  }

  /** @brief Every PDU sent on `endpoint` so far. */
  const std::vector<Pdu> &sent(const Endpoint &endpoint) { return log_[key(endpoint)]; }

private:
  using Key = std::tuple<std::string, int>;
  static Key key(const Endpoint &e) { return {e.address, e.port}; }

  struct LoopChannel : Channel {
    LoopChannel(LoopbackNetwork *n, Key g, bool rtp) : net(n), group(std::move(g)), rtp(rtp) {}
    void send(const Pdu &pdu) override {
      net->log_[group].push_back(pdu);
      net->deliver(group, pdu, rtp);
    }
    std::vector<Received> receive() override {
      std::vector<Received> out(inbox.begin(), inbox.end());
      inbox.clear();
      return out;
    }
    LoopbackNetwork *net;
    Key group;
    bool rtp;
    std::deque<Received> inbox;
  };

  void deliver(const Key &group, const Pdu &pdu, bool rtpHeader) {
    auto &members = groups_[group];
    std::erase_if(members, [](const std::weak_ptr<LoopChannel> &w) { return w.expired(); });
    for (const auto &w : members)
      if (auto c = w.lock()) c->inbox.push_back(Received{pdu, rtpHeader});
  }

  std::map<Key, std::vector<std::weak_ptr<LoopChannel>>> groups_;
  std::map<Key, std::vector<Pdu>> log_;
};

} // namespace x3d::runtime::dis

#endif // X3D_RUNTIME_DIS_PDU_HPP
