// UDP + IEEE 1278.1 v6 implementation of the DIS network seam (ADR-0092).
#include "UdpDisNetwork.hpp"

#include <dis6/CollisionPdu.h>
#include <dis6/CreateEntityPdu.h>
#include <dis6/DetonationPdu.h>
#include <dis6/EntityStatePdu.h>
#include <dis6/FirePdu.h>
#include <dis6/ReceiverPdu.h>
#include <dis6/RemoveEntityPdu.h>
#include <dis6/SignalPdu.h>
#include <dis6/TransmitterPdu.h>
#include <dis6/utils/DataStream.h>

#include <asio.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <random>
#include <string>
#include <type_traits>

namespace x3d::runtime::io::dis {

namespace d = x3d::runtime::dis;

namespace {

// PDU type numbers (IEEE 1278.1 §5.2).
constexpr int kEntityState = 1, kFire = 2, kDetonation = 3, kCollision = 4, kCreateEntity = 11,
              kRemoveEntity = 12, kTransmitter = 25, kSignal = 26, kReceiver = 27;

// Field limits on the wire: the record counts are one or two bytes.
constexpr std::size_t kMaxArticulation = 255, kMaxModulation = 255, kMaxAntennaPattern = 1024;

DIS::EntityID entityId(const d::EntityId &e) {
  DIS::EntityID r;
  r.setSite(static_cast<unsigned short>(e.site));
  r.setApplication(static_cast<unsigned short>(e.application));
  r.setEntity(static_cast<unsigned short>(e.entity));
  return r;
}
d::EntityId entityId(const DIS::EntityID &e) { return {e.getSite(), e.getApplication(), e.getEntity()}; }

DIS::EventID eventId(const d::EntityId &e) {
  DIS::EventID r;
  r.setSite(static_cast<unsigned short>(e.site));
  r.setApplication(static_cast<unsigned short>(e.application));
  r.setEventNumber(static_cast<unsigned short>(e.entity));
  return r;
}
d::EntityId eventId(const DIS::EventID &e) { return {e.getSite(), e.getApplication(), e.getEventNumber()}; }

DIS::EntityType entityType(const d::EntityType &t) {
  DIS::EntityType r;
  r.setEntityKind(static_cast<unsigned char>(t.kind));
  r.setDomain(static_cast<unsigned char>(t.domain));
  r.setCountry(static_cast<unsigned short>(t.country));
  r.setCategory(static_cast<unsigned char>(t.category));
  r.setSubcategory(static_cast<unsigned char>(t.subcategory));
  r.setSpecific(static_cast<unsigned char>(t.specific));
  r.setExtra(static_cast<unsigned char>(t.extra));
  return r;
}
d::EntityType entityType(const DIS::EntityType &t) {
  return {t.getEntityKind(), t.getDomain(),   t.getCountry(), t.getCategory(),
          t.getSubcategory(), t.getSpecific(), t.getExtra()};
}

DIS::Vector3Double vec(const d::Vec3d &v) {
  DIS::Vector3Double r;
  r.setX(v.x);
  r.setY(v.y);
  r.setZ(v.z);
  return r;
}
DIS::Vector3Float vec(const d::Vec3 &v) {
  DIS::Vector3Float r;
  r.setX(v.x);
  r.setY(v.y);
  r.setZ(v.z);
  return r;
}
d::Vec3d vec(const DIS::Vector3Double &v) { return {v.getX(), v.getY(), v.getZ()}; }
d::Vec3 vec(const DIS::Vector3Float &v) { return {v.getX(), v.getY(), v.getZ()}; }

DIS::BurstDescriptor burst(const d::BurstDescriptor &b) {
  DIS::BurstDescriptor r;
  r.setMunition(entityType(b.munition));
  r.setWarhead(static_cast<unsigned short>(b.warhead));
  r.setFuse(static_cast<unsigned short>(b.fuse));
  r.setQuantity(static_cast<unsigned short>(b.quantity));
  r.setRate(static_cast<unsigned short>(b.rate));
  return r;
}
d::BurstDescriptor burst(const DIS::BurstDescriptor &b) {
  return {entityType(b.getMunition()), b.getWarhead(), b.getFuse(), b.getQuantity(), b.getRate()};
}

std::vector<DIS::ArticulationParameter> articulation(const std::vector<d::ArticulationParameter> &in) {
  std::vector<DIS::ArticulationParameter> out;
  for (std::size_t i = 0; i < std::min(in.size(), kMaxArticulation); ++i) {
    DIS::ArticulationParameter a;
    a.setParameterTypeDesignator(static_cast<unsigned char>(in[i].designator));
    a.setChangeIndicator(static_cast<unsigned char>(in[i].changeIndicator));
    a.setPartAttachedTo(static_cast<unsigned short>(in[i].attachedTo));
    a.setParameterType(in[i].type);
    a.setParameterValue(in[i].value);
    out.push_back(a);
  }
  return out;
}
std::vector<d::ArticulationParameter> articulation(const std::vector<DIS::ArticulationParameter> &in) {
  std::vector<d::ArticulationParameter> out;
  for (const auto &a : in)
    out.push_back({a.getParameterTypeDesignator(), a.getChangeIndicator(), a.getPartAttachedTo(),
                   a.getParameterType(), a.getParameterValue()});
  return out;
}

void header(DIS::Pdu &out, const d::Pdu &in) {
  out.setProtocolVersion(static_cast<unsigned char>(in.protocolVersion));
  out.setExerciseID(static_cast<unsigned char>(in.exercise));
  out.setTimestamp(in.timestamp);
}

std::vector<std::uint8_t> bytes(const DIS::Pdu &pdu) {
  DIS::DataStream ds(DIS::BIG);
  pdu.marshal(ds);
  std::vector<std::uint8_t> out(ds.size());
  for (std::size_t i = 0; i < out.size(); ++i) out[i] = static_cast<std::uint8_t>(ds[static_cast<unsigned>(i)]);
  return out;
}

struct Encoder {
  const d::Pdu &p;

  std::vector<std::uint8_t> operator()(const d::EntityStatePdu &b) const {
    DIS::EntityStatePdu o;
    header(o, p);
    o.setEntityID(entityId(b.entity));
    o.setForceId(static_cast<unsigned char>(b.forceId));
    o.setEntityType(entityType(b.type));
    o.setAlternativeEntityType(entityType(b.alternativeType));
    o.setEntityLinearVelocity(vec(b.linearVelocity));
    o.setEntityLocation(vec(b.location));
    DIS::Orientation orientation;
    orientation.setPsi(b.orientation.psi);
    orientation.setTheta(b.orientation.theta);
    orientation.setPhi(b.orientation.phi);
    o.setEntityOrientation(orientation);
    DIS::DeadReckoningParameter dr;
    dr.setDeadReckoningAlgorithm(static_cast<unsigned char>(b.deadReckoning));
    dr.setEntityLinearAcceleration(vec(b.linearAcceleration));
    dr.setEntityAngularVelocity(vec(b.angularVelocity));
    o.setDeadReckoningParameters(dr);
    DIS::Marking marking;
    marking.setCharacterSet(1); // ASCII
    char chars[11] = {};
    std::memcpy(chars, b.marking.data(), std::min<std::size_t>(b.marking.size(), 11));
    marking.setCharacters(chars);
    o.setMarking(marking);
    o.setArticulationParameters(articulation(b.articulation));
    return bytes(o);
  }
  std::vector<std::uint8_t> operator()(const d::FirePdu &b) const {
    DIS::FirePdu o;
    header(o, p);
    o.setFiringEntityID(entityId(b.firing));
    o.setTargetEntityID(entityId(b.target));
    o.setMunitionID(entityId(b.munition));
    o.setEventID(eventId(b.event));
    o.setFireMissionIndex(b.fireMissionIndex);
    o.setLocationInWorldCoordinates(vec(b.location));
    o.setBurstDescriptor(burst(b.burst));
    o.setVelocity(vec(b.velocity));
    o.setRange(b.range);
    return bytes(o);
  }
  std::vector<std::uint8_t> operator()(const d::DetonationPdu &b) const {
    DIS::DetonationPdu o;
    header(o, p);
    o.setFiringEntityID(entityId(b.firing));
    o.setTargetEntityID(entityId(b.target));
    o.setMunitionID(entityId(b.munition));
    o.setEventID(eventId(b.event));
    o.setVelocity(vec(b.velocity));
    o.setLocationInWorldCoordinates(vec(b.location));
    o.setBurstDescriptor(burst(b.burst));
    o.setLocationInEntityCoordinates(vec(b.relativeLocation));
    o.setDetonationResult(static_cast<unsigned char>(b.result));
    o.setArticulationParameters(articulation(b.articulation));
    return bytes(o);
  }
  std::vector<std::uint8_t> operator()(const d::CollisionPdu &b) const {
    DIS::CollisionPdu o;
    header(o, p);
    o.setIssuingEntityID(entityId(b.issuing));
    o.setCollidingEntityID(entityId(b.colliding));
    o.setEventID(eventId(b.event));
    o.setCollisionType(static_cast<unsigned char>(b.type));
    o.setVelocity(vec(b.velocity));
    o.setMass(b.mass);
    o.setLocation(vec(b.location));
    return bytes(o);
  }
  template <class Out> std::vector<std::uint8_t> management(Out &o, const d::EntityManagementPdu &b) const {
    header(o, p);
    o.setOriginatingEntityID(entityId(b.originating));
    o.setReceivingEntityID(entityId(b.receiving));
    o.setRequestID(static_cast<unsigned int>(b.requestId));
    return bytes(o);
  }
  std::vector<std::uint8_t> operator()(const d::CreateEntityPdu &b) const {
    DIS::CreateEntityPdu o;
    return management(o, b);
  }
  std::vector<std::uint8_t> operator()(const d::RemoveEntityPdu &b) const {
    DIS::RemoveEntityPdu o;
    return management(o, b);
  }
  std::vector<std::uint8_t> operator()(const d::TransmitterPdu &b) const {
    DIS::TransmitterPdu o;
    header(o, p);
    o.setEntityId(entityId(b.entity));
    o.setRadioId(static_cast<unsigned short>(b.radioId));
    DIS::RadioEntityType type;
    type.setEntityKind(static_cast<unsigned char>(b.radioType.kind));
    type.setDomain(static_cast<unsigned char>(b.radioType.domain));
    type.setCountry(static_cast<unsigned short>(b.radioType.country));
    type.setCategory(static_cast<unsigned char>(b.radioType.category));
    type.setNomenclatureVersion(static_cast<unsigned char>(b.radioType.subcategory));
    type.setNomenclature(static_cast<unsigned short>(b.radioType.specific));
    o.setRadioEntityType(type);
    o.setTransmitState(static_cast<unsigned char>(b.transmitState));
    o.setInputSource(static_cast<unsigned char>(b.inputSource));
    o.setAntennaLocation(vec(b.antennaLocation));
    o.setRelativeAntennaLocation(vec(b.relativeAntennaLocation));
    o.setAntennaPatternType(static_cast<unsigned short>(b.antennaPatternType));
    o.setFrequency(static_cast<unsigned long long>(std::max(0.0, std::round(b.frequency))));
    o.setTransmitFrequencyBandwidth(b.transmitFrequencyBandwidth);
    o.setPower(b.power);
    DIS::ModulationType modulation;
    modulation.setSpreadSpectrum(static_cast<unsigned short>(b.modulationSpreadSpectrum));
    modulation.setMajor(static_cast<unsigned short>(b.modulationMajor));
    modulation.setDetail(static_cast<unsigned short>(b.modulationDetail));
    modulation.setSystem(static_cast<unsigned short>(b.modulationSystem));
    o.setModulationType(modulation);
    o.setCryptoSystem(static_cast<unsigned short>(b.cryptoSystem));
    o.setCryptoKeyId(static_cast<unsigned short>(b.cryptoKeyId));
    // The X3D node carries the record counts but not the records: send that
    // many zero records so the counts survive the round trip.
    const auto count = [](int n, std::size_t max) { return std::min<std::size_t>(std::max(0, n), max); };
    o.setModulationParametersList(
        std::vector<DIS::Vector3Float>(count(b.lengthOfModulationParameters, kMaxModulation)));
    o.setAntennaPatternList(std::vector<DIS::Vector3Float>(count(b.antennaPatternLength, kMaxAntennaPattern)));
    return bytes(o);
  }
  std::vector<std::uint8_t> operator()(const d::ReceiverPdu &b) const {
    DIS::ReceiverPdu o;
    header(o, p);
    o.setEntityId(entityId(b.entity));
    o.setRadioId(static_cast<unsigned short>(b.radioId));
    o.setReceiverState(static_cast<unsigned short>(b.receiverState));
    o.setReceivedPower(b.receivedPower);
    o.setTransmitterEntityId(entityId(b.transmitter));
    o.setTransmitterRadioId(static_cast<unsigned short>(b.transmitterRadioId));
    return bytes(o);
  }
  std::vector<std::uint8_t> operator()(const d::SignalPdu &b) const {
    DIS::SignalPdu o;
    header(o, p);
    o.setEntityId(entityId(b.entity));
    o.setRadioId(static_cast<unsigned short>(b.radioId));
    o.setEncodingScheme(static_cast<unsigned short>(b.encodingScheme));
    o.setTdlType(static_cast<unsigned short>(b.tdlType));
    o.setSampleRate(static_cast<unsigned int>(b.sampleRate));
    o.setSamples(static_cast<short>(b.samples));
    // dataLength is in bits and must agree with the payload.
    std::vector<std::uint8_t> data = b.data;
    int bits = std::clamp(b.dataLength, 0, 32767);
    if (bits == 0) bits = static_cast<int>(std::min<std::size_t>(data.size() * 8, 32760));
    data.resize(static_cast<std::size_t>((bits + 7) / 8), 0);
    o.setDataLength(static_cast<short>(bits));
    o.setData(data);
    return bytes(o);
  }
};

std::uint16_t u16(const std::uint8_t *p) { return static_cast<std::uint16_t>((p[0] << 8) | p[1]); }

/** @brief The byte size a PDU's own counts declare, or 0 for a type not read. */
std::size_t declaredSize(const std::uint8_t *data, std::size_t size) {
  const auto at = [&](std::size_t offset) -> std::size_t { return offset < size ? data[offset] : 0; };
  switch (data[2]) {
  case kEntityState: return 144 + 16 * at(19);
  case kFire: return 96;
  case kDetonation: return 104 + 16 * at(101);
  case kCollision: return 60;
  case kCreateEntity:
  case kRemoveEntity: return 28;
  case kReceiver: return 36;
  case kSignal: {
    if (size < 30) return 32;
    const auto bits = static_cast<std::int16_t>(u16(data + 28));
    return 32 + static_cast<std::size_t>(std::max<int>(0, (bits + 7) / 8));
  }
  case kTransmitter: {
    if (size < 101) return 104;
    return 104 + 12 * (static_cast<std::size_t>(u16(data + 70)) + at(100));
  }
  default: return 0;
  }
}

template <class In> In unmarshal(const std::uint8_t *data, std::size_t size) {
  DIS::DataStream ds(reinterpret_cast<const char *>(data), size, DIS::BIG);
  In in;
  in.unmarshal(ds);
  return in;
}

d::EntityManagementPdu management(const DIS::SimulationManagementFamilyPdu &in, unsigned int request) {
  return {entityId(in.getOriginatingEntityID()), entityId(in.getReceivingEntityID()), static_cast<int>(request)};
}

} // namespace

std::vector<std::uint8_t> encodePdu(const d::Pdu &pdu) { return std::visit(Encoder{pdu}, pdu.body); }

std::optional<d::Pdu> decodePdu(const std::uint8_t *data, std::size_t size) {
  if (size < 12) return std::nullopt;
  const std::size_t need = declaredSize(data, size);
  if (need == 0 || size < need) return std::nullopt;
  d::Pdu out;
  out.protocolVersion = data[0];
  out.exercise = data[1];
  out.timestamp = (std::uint32_t{data[4]} << 24) | (std::uint32_t{data[5]} << 16) | (std::uint32_t{data[6]} << 8) |
                  std::uint32_t{data[7]};
  switch (data[2]) {
  case kEntityState: {
    const auto in = unmarshal<DIS::EntityStatePdu>(data, size);
    d::EntityStatePdu b;
    b.entity = entityId(in.getEntityID());
    b.forceId = in.getForceId();
    b.type = entityType(in.getEntityType());
    b.alternativeType = entityType(in.getAlternativeEntityType());
    b.linearVelocity = vec(in.getEntityLinearVelocity());
    b.location = vec(in.getEntityLocation());
    const auto &o = in.getEntityOrientation();
    b.orientation = {o.getPsi(), o.getTheta(), o.getPhi()};
    const auto &dr = in.getDeadReckoningParameters();
    b.deadReckoning = dr.getDeadReckoningAlgorithm();
    b.linearAcceleration = vec(dr.getEntityLinearAcceleration());
    b.angularVelocity = vec(dr.getEntityAngularVelocity());
    const char *chars = in.getMarking().getCharacters();
    b.marking.assign(chars, strnlen(chars, 11));
    b.articulation = articulation(in.getArticulationParameters());
    out.body = b;
    break;
  }
  case kFire: {
    const auto in = unmarshal<DIS::FirePdu>(data, size);
    d::FirePdu b;
    b.firing = entityId(in.getFiringEntityID());
    b.target = entityId(in.getTargetEntityID());
    b.munition = entityId(in.getMunitionID());
    b.event = eventId(in.getEventID());
    b.fireMissionIndex = in.getFireMissionIndex();
    b.location = vec(in.getLocationInWorldCoordinates());
    b.burst = burst(in.getBurstDescriptor());
    b.velocity = vec(in.getVelocity());
    b.range = in.getRange();
    out.body = b;
    break;
  }
  case kDetonation: {
    const auto in = unmarshal<DIS::DetonationPdu>(data, size);
    d::DetonationPdu b;
    b.firing = entityId(in.getFiringEntityID());
    b.target = entityId(in.getTargetEntityID());
    b.munition = entityId(in.getMunitionID());
    b.event = eventId(in.getEventID());
    b.velocity = vec(in.getVelocity());
    b.location = vec(in.getLocationInWorldCoordinates());
    b.burst = burst(in.getBurstDescriptor());
    b.relativeLocation = vec(in.getLocationInEntityCoordinates());
    b.result = in.getDetonationResult();
    b.articulation = articulation(in.getArticulationParameters());
    out.body = b;
    break;
  }
  case kCollision: {
    const auto in = unmarshal<DIS::CollisionPdu>(data, size);
    d::CollisionPdu b;
    b.issuing = entityId(in.getIssuingEntityID());
    b.colliding = entityId(in.getCollidingEntityID());
    b.event = eventId(in.getEventID());
    b.type = in.getCollisionType();
    b.velocity = vec(in.getVelocity());
    b.mass = in.getMass();
    b.location = vec(in.getLocation());
    out.body = b;
    break;
  }
  case kCreateEntity: {
    const auto in = unmarshal<DIS::CreateEntityPdu>(data, size);
    out.body = d::CreateEntityPdu{management(in, in.getRequestID())};
    break;
  }
  case kRemoveEntity: {
    const auto in = unmarshal<DIS::RemoveEntityPdu>(data, size);
    out.body = d::RemoveEntityPdu{management(in, in.getRequestID())};
    break;
  }
  case kTransmitter: {
    const auto in = unmarshal<DIS::TransmitterPdu>(data, size);
    d::TransmitterPdu b;
    b.entity = entityId(in.getEntityId());
    b.radioId = in.getRadioId();
    const auto &t = in.getRadioEntityType();
    b.radioType = {t.getEntityKind(), t.getDomain(), t.getCountry(), t.getCategory(), t.getNomenclatureVersion(),
                   t.getNomenclature(), 0};
    b.transmitState = in.getTransmitState();
    b.inputSource = in.getInputSource();
    b.antennaLocation = vec(in.getAntennaLocation());
    b.relativeAntennaLocation = vec(in.getRelativeAntennaLocation());
    b.antennaPatternType = in.getAntennaPatternType();
    b.antennaPatternLength = static_cast<int>(in.getAntennaPatternList().size());
    b.frequency = static_cast<double>(in.getFrequency());
    b.transmitFrequencyBandwidth = in.getTransmitFrequencyBandwidth();
    b.power = in.getPower();
    const auto &m = in.getModulationType();
    b.modulationSpreadSpectrum = m.getSpreadSpectrum();
    b.modulationMajor = m.getMajor();
    b.modulationDetail = m.getDetail();
    b.modulationSystem = m.getSystem();
    b.cryptoSystem = in.getCryptoSystem();
    b.cryptoKeyId = in.getCryptoKeyId();
    b.lengthOfModulationParameters = static_cast<int>(in.getModulationParametersList().size());
    out.body = b;
    break;
  }
  case kReceiver: {
    const auto in = unmarshal<DIS::ReceiverPdu>(data, size);
    d::ReceiverPdu b;
    b.entity = entityId(in.getEntityId());
    b.radioId = in.getRadioId();
    b.receiverState = in.getReceiverState();
    b.receivedPower = in.getReceivedPower();
    b.transmitter = entityId(in.getTransmitterEntityId());
    b.transmitterRadioId = in.getTransmitterRadioId();
    out.body = b;
    break;
  }
  case kSignal: {
    const auto in = unmarshal<DIS::SignalPdu>(data, size);
    d::SignalPdu b;
    b.entity = entityId(in.getEntityId());
    b.radioId = in.getRadioId();
    b.encodingScheme = in.getEncodingScheme();
    b.tdlType = in.getTdlType();
    b.sampleRate = static_cast<int>(in.getSampleRate());
    b.samples = in.getSamples();
    b.dataLength = in.getDataLength();
    b.data = in.getData();
    out.body = b;
    break;
  }
  default: return std::nullopt;
  }
  return out;
}

namespace {

using asio::ip::udp;

constexpr std::size_t kRtpHeader = 12;
constexpr std::size_t kMaxDatagram = 65536;

/** @brief A datagram starts with an RTP version-2 header (a DIS PDU starts with its version, 1-7). */
bool hasRtpHeader(const std::uint8_t *data, std::size_t size) {
  return size > kRtpHeader && (data[0] & 0xC0) == 0x80;
}

class UdpChannel : public d::Channel {
public:
  UdpChannel(asio::io_context &io, bool rtp) : socket_(io), rtp_(rtp) {
    std::random_device rd;
    ssrc_ = rd();
  }

  bool open(const d::Endpoint &e, asio::io_context &io) {
    asio::error_code ec;
    udp::resolver resolver(io);
    const auto found = resolver.resolve(udp::v4(), e.address, std::to_string(e.port), ec);
    if (ec || found.empty()) return false;
    const udp::endpoint target = found.begin()->endpoint();
    socket_.open(udp::v4(), ec);
    if (ec) return false;
    socket_.set_option(udp::socket::reuse_address(true), ec);
#if defined(SO_REUSEPORT)
    // Let several processes (or channels) on one host share the DIS port.
    const int one = 1;
    ::setsockopt(socket_.native_handle(), SOL_SOCKET, SO_REUSEPORT, &one, sizeof one);
#endif
    socket_.bind(udp::endpoint(asio::ip::address_v4::any(), static_cast<unsigned short>(e.port)), ec);
    if (ec) return false;
    dest_ = target;
    const auto addr = target.address().to_v4();
    if (addr.is_multicast()) {
      socket_.set_option(asio::ip::multicast::enable_loopback(true), ec);
      socket_.set_option(asio::ip::multicast::join_group(addr), ec);
      if (ec) {
        // §28.2.3: fall back to the unicast relay when the host cannot join.
        if (e.multicastRelayHost.empty()) return false;
        const auto relay = resolver.resolve(udp::v4(), e.multicastRelayHost, std::to_string(e.multicastRelayPort), ec);
        if (ec || relay.empty()) return false;
        dest_ = relay.begin()->endpoint();
      }
    } else if (addr == asio::ip::address_v4::broadcast() || (addr.to_uint() & 0xFF) == 0xFF) {
      socket_.set_option(asio::socket_base::broadcast(true), ec);
    }
    socket_.non_blocking(true, ec);
    return !ec;
  }

  void send(const d::Pdu &pdu) override {
    std::vector<std::uint8_t> payload = encodePdu(pdu);
    if (rtp_) {
      std::array<std::uint8_t, kRtpHeader> h{};
      h[0] = 0x80; // version 2
      h[1] = 96;   // dynamic payload type
      h[2] = static_cast<std::uint8_t>(sequence_ >> 8);
      h[3] = static_cast<std::uint8_t>(sequence_);
      ++sequence_;
      for (int i = 0; i < 4; ++i) {
        h[4 + i] = static_cast<std::uint8_t>(pdu.timestamp >> (24 - 8 * i));
        h[8 + i] = static_cast<std::uint8_t>(ssrc_ >> (24 - 8 * i));
      }
      payload.insert(payload.begin(), h.begin(), h.end());
    }
    asio::error_code ec;
    socket_.send_to(asio::buffer(payload), dest_, 0, ec);
  }

  std::vector<d::Received> receive() override {
    std::vector<d::Received> out;
    std::vector<std::uint8_t> buffer(kMaxDatagram);
    for (;;) {
      asio::error_code ec;
      udp::endpoint from;
      const std::size_t n = socket_.receive_from(asio::buffer(buffer), from, 0, ec);
      if (ec) break; // would_block: drained
      const std::uint8_t *data = buffer.data();
      std::size_t size = n;
      const bool rtp = hasRtpHeader(data, size);
      if (rtp) {
        data += kRtpHeader;
        size -= kRtpHeader;
      }
      if (auto pdu = decodePdu(data, size)) out.push_back({std::move(*pdu), rtp});
    }
    return out;
  }

private:
  udp::socket socket_;
  udp::endpoint dest_;
  bool rtp_;
  std::uint16_t sequence_ = 0;
  std::uint32_t ssrc_ = 0;
};

class UdpNetwork : public d::Network {
public:
  std::shared_ptr<d::Channel> open(const d::Endpoint &endpoint) override {
    auto channel = std::make_shared<UdpChannel>(*io_, endpoint.rtpHeaderExpected);
    if (!channel->open(endpoint, *io_)) return nullptr;
    // Channels hold sockets on io_; keep the context alive as long as any channel.
    return std::shared_ptr<d::Channel>(channel.get(), [channel, io = io_](d::Channel *) mutable { channel.reset(); });
  }

private:
  std::shared_ptr<asio::io_context> io_ = std::make_shared<asio::io_context>();
};

} // namespace

std::shared_ptr<d::Network> makeUdpDisNetwork() { return std::make_shared<UdpNetwork>(); }

} // namespace x3d::runtime::io::dis
