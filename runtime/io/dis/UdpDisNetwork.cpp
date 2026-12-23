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
#include <exception>
#include <initializer_list>
#include <limits>
#include <random>
#include <string>
#include <type_traits>

namespace x3d::runtime::io::dis {

namespace d = x3d::runtime::dis;

namespace {

// PDU type numbers (IEEE 1278.1 §5.2).
constexpr int kEntityState = 1, kFire = 2, kDetonation = 3, kCollision = 4, kCreateEntity = 11,
              kRemoveEntity = 12, kTransmitter = 25, kSignal = 26, kReceiver = 27;

// Field limits on the wire: the articulation count and the modulation
// parameter length are one byte; the antenna pattern length (octets) is capped
// so a Transmitter PDU fits one datagram.
constexpr std::size_t kMaxArticulation = 255, kMaxModulation = 255, kMaxAntennaPattern = 8192;
// Signal PDU: fixed part, and where its data length (bits) and sample count sit.
constexpr std::size_t kSignalFixed = 32, kSignalLengthAt = 28, kSignalSamplesAt = 30;
// Transmitter PDU: fixed part, and where its two variable-part lengths sit.
constexpr std::size_t kTransmitterFixed = 104, kAntennaLengthAt = 70, kModulationLengthAt = 100;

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

// open-dis 6 models the 64-bit articulation parameter value as a double, but
// IEEE 1278.1 defines its layout per designator (an articulated part is a
// 32-bit float then 32 zero bits). Written records go through open-dis with a
// zero value and the 64 bits are written here, at their offsets: each record
// is 16 octets, its value the last 8. Received records are read here entirely:
// open-dis reads an Entity State's count as a signed char and drops every
// record of a PDU with 128 or more.
constexpr std::size_t kArticulationRecord = 16, kArticulationValueAt = 8;
constexpr std::size_t kEntityStateArticulationAt = 144, kDetonationArticulationAt = 104;
// Where the record counts sit.
constexpr std::size_t kEntityStateCountAt = 19, kDetonationCountAt = 101;

std::vector<DIS::ArticulationParameter> articulation(const std::vector<d::ArticulationParameter> &in) {
  std::vector<DIS::ArticulationParameter> out;
  for (std::size_t i = 0; i < std::min(in.size(), kMaxArticulation); ++i) {
    DIS::ArticulationParameter a;
    a.setParameterTypeDesignator(static_cast<unsigned char>(in[i].designator));
    a.setChangeIndicator(static_cast<unsigned char>(in[i].changeIndicator));
    a.setPartAttachedTo(static_cast<unsigned short>(in[i].attachedTo));
    a.setParameterType(in[i].type);
    a.setParameterValue(0.0);
    out.push_back(a);
  }
  return out;
}
/** @brief Write each record's 64-bit value, big-endian, into the marshalled PDU. */
void writeArticulationValues(std::vector<std::uint8_t> &pdu, std::size_t first,
                             const std::vector<d::ArticulationParameter> &in) {
  for (std::size_t i = 0; i < std::min(in.size(), kMaxArticulation); ++i) {
    const std::size_t at = first + i * kArticulationRecord + kArticulationValueAt;
    if (at + 8 > pdu.size()) return;
    for (int k = 0; k < 8; ++k) pdu[at + k] = static_cast<std::uint8_t>(in[i].bits >> (56 - 8 * k));
  }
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
    o.setEntityAppearance(static_cast<int>(b.appearance));
    DIS::Marking marking;
    marking.setCharacterSet(1); // ASCII
    char chars[11] = {};
    std::memcpy(chars, b.marking.data(), std::min<std::size_t>(b.marking.size(), 11));
    marking.setCharacters(chars);
    o.setMarking(marking);
    o.setArticulationParameters(articulation(b.articulation));
    auto out = bytes(o);
    writeArticulationValues(out, kEntityStateArticulationAt, b.articulation);
    return out;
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
    auto out = bytes(o);
    writeArticulationValues(out, kDetonationArticulationAt, b.articulation);
    return out;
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
    // Saturate: a cast of NaN, infinity or 2^64 Hz and above is undefined.
    const double hz = std::isfinite(b.frequency) ? std::clamp(std::round(b.frequency), 0.0, 1.8e19) : 0.0;
    o.setFrequency(static_cast<unsigned long long>(hz));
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
    // IEEE 1278.1 gives both variable parts in octets; open-dis models them
    // as 12-byte records, so marshal the fixed part and append raw octets.
    // An X3D node carries the lengths but not the octets: pad with zeros.
    const auto sized = [](const std::vector<std::uint8_t> &raw, int length, std::size_t max) {
      std::vector<std::uint8_t> out = raw;
      if (out.empty()) out.resize(static_cast<std::size_t>(std::max(0, length)), 0);
      if (out.size() > max) out.resize(max);
      return out;
    };
    const auto parameters = sized(b.modulationParameters, b.lengthOfModulationParameters, kMaxModulation);
    const auto pattern = sized(b.antennaPattern, b.antennaPatternLength, kMaxAntennaPattern);
    std::vector<std::uint8_t> out = bytes(o);
    out.resize(kTransmitterFixed);
    out[kAntennaLengthAt] = static_cast<std::uint8_t>(pattern.size() >> 8);
    out[kAntennaLengthAt + 1] = static_cast<std::uint8_t>(pattern.size());
    out[kModulationLengthAt] = static_cast<std::uint8_t>(parameters.size());
    out.insert(out.end(), parameters.begin(), parameters.end());
    out.insert(out.end(), pattern.begin(), pattern.end());
    out[8] = static_cast<std::uint8_t>(out.size() >> 8);
    out[9] = static_cast<std::uint8_t>(out.size());
    return out;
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
    int bits = std::clamp(b.dataLength, 0, 65535);
    if (bits == 0) bits = static_cast<int>(std::min<std::size_t>(data.size() * 8, 65528));
    // IEEE 1278.1 pads the data field to a 32-bit boundary; the padding is
    // not counted in dataLength.
    data.resize(static_cast<std::size_t>((bits + 31) / 32 * 4), 0);
    o.setDataLength(static_cast<short>(bits));
    o.setData(data);
    return bytes(o);
  }
};

std::uint16_t u16(const std::uint8_t *p) { return static_cast<std::uint16_t>((p[0] << 8) | p[1]); }
std::uint32_t u32(const std::uint8_t *p) { return (std::uint32_t{u16(p)} << 16) | u16(p + 2); }

/** @brief Read `count` articulation records. declaredSize() has checked that the PDU holds them. */
std::vector<d::ArticulationParameter> articulation(const std::uint8_t *p, std::size_t count) {
  std::vector<d::ArticulationParameter> out;
  out.reserve(count);
  for (; count > 0; --count, p += kArticulationRecord)
    out.push_back({p[0], p[1], u16(p + 2), static_cast<std::int32_t>(u32(p + 4)),
                   (std::uint64_t{u32(p + 8)} << 32) | u32(p + 12)});
  return out;
}

/** @brief The byte size a PDU's own counts declare, or 0 for a type not read. */
std::size_t declaredSize(const std::uint8_t *data, std::size_t size) {
  const auto at = [&](std::size_t offset) -> std::size_t { return offset < size ? data[offset] : 0; };
  switch (data[2]) {
  case kEntityState: return kEntityStateArticulationAt + kArticulationRecord * at(kEntityStateCountAt);
  case kFire: return 96;
  case kDetonation: return kDetonationArticulationAt + kArticulationRecord * at(kDetonationCountAt);
  case kCollision: return 60;
  case kCreateEntity:
  case kRemoveEntity: return 28;
  case kReceiver: return 36;
  case kSignal: {
    if (size < kSignalFixed) return kSignalFixed;
    return kSignalFixed + (std::size_t{u16(data + kSignalLengthAt)} + 7) / 8;
  }
  case kTransmitter: {
    if (size < kTransmitterFixed) return kTransmitterFixed;
    return kTransmitterFixed + u16(data + kAntennaLengthAt) + data[kModulationLengthAt];
  }
  default: return 0;
  }
}

/**
 * @brief Read a PDU's first Fixed octets with open-dis. The counts of its
 *        variable parts, at `counts`, read as zero: their octets are read here.
 */
template <class In, std::size_t Fixed>
In unmarshalFixed(const std::uint8_t *data, std::initializer_list<std::size_t> counts) {
  std::array<char, Fixed> fixed;
  std::memcpy(fixed.data(), data, Fixed);
  for (const std::size_t at : counts) fixed[at] = 0;
  DIS::DataStream ds(fixed.data(), Fixed, DIS::BIG);
  In in;
  in.unmarshal(ds);
  return in;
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

namespace {
std::optional<d::Pdu> decodeChecked(const std::uint8_t *data, std::size_t size);
}

std::optional<d::Pdu> decodePdu(const std::uint8_t *data, std::size_t size) {
  if (size < 12) return std::nullopt;
  const std::size_t need = declaredSize(data, size);
  if (need == 0 || size < need) return std::nullopt;
  try {
    auto out = decodeChecked(data, need); // octets after the PDU are not read
    if (out) d::sanitize(*out);
    return out;
  } catch (const std::exception &) {
    return std::nullopt; // open-dis DataStream throws on an overrun
  }
}

namespace {

std::optional<d::Pdu> decodeChecked(const std::uint8_t *data, std::size_t size) {
  d::Pdu out;
  out.protocolVersion = data[0];
  out.exercise = data[1];
  out.timestamp = (std::uint32_t{data[4]} << 24) | (std::uint32_t{data[5]} << 16) | (std::uint32_t{data[6]} << 8) |
                  std::uint32_t{data[7]};
  switch (data[2]) {
  case kEntityState: {
    const auto in = unmarshalFixed<DIS::EntityStatePdu, kEntityStateArticulationAt>(data, {kEntityStateCountAt});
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
    b.appearance = static_cast<std::uint32_t>(in.getEntityAppearance());
    const char *chars = in.getMarking().getCharacters();
    b.marking.assign(chars, strnlen(chars, 11));
    b.articulation = articulation(data + kEntityStateArticulationAt, data[kEntityStateCountAt]);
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
    const auto in = unmarshalFixed<DIS::DetonationPdu, kDetonationArticulationAt>(data, {kDetonationCountAt});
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
    b.articulation = articulation(data + kDetonationArticulationAt, data[kDetonationCountAt]);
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
    const auto in = unmarshalFixed<DIS::TransmitterPdu, kTransmitterFixed>(
        data, {kAntennaLengthAt, kAntennaLengthAt + 1, kModulationLengthAt});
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
    const std::size_t patternLength = u16(data + kAntennaLengthAt), modulationLength = data[kModulationLengthAt];
    const std::uint8_t *variable = data + kTransmitterFixed;
    b.modulationParameters.assign(variable, variable + modulationLength);
    b.antennaPattern.assign(variable + modulationLength, variable + modulationLength + patternLength);
    b.antennaPatternLength = static_cast<int>(patternLength);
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
    b.lengthOfModulationParameters = static_cast<int>(modulationLength);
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
    const auto in = unmarshalFixed<DIS::SignalPdu, kSignalFixed>(data, {kSignalLengthAt, kSignalLengthAt + 1});
    d::SignalPdu b;
    b.entity = entityId(in.getEntityId());
    b.radioId = in.getRadioId();
    b.encodingScheme = in.getEncodingScheme();
    b.tdlType = in.getTdlType();
    b.sampleRate = static_cast<int>(std::min<unsigned>(in.getSampleRate(), std::numeric_limits<int>::max()));
    // Unsigned 16-bit fields that open-dis reads as signed.
    b.samples = u16(data + kSignalSamplesAt);
    b.dataLength = u16(data + kSignalLengthAt);
    b.data.assign(data + kSignalFixed, data + size);
    out.body = b;
    break;
  }
  default: return std::nullopt;
  }
  return out;
}

} // namespace

namespace {

using asio::ip::udp;

constexpr std::size_t kRtpHeader = 12;
constexpr std::size_t kMaxDatagram = 65536;
constexpr std::size_t kMaxPerReceive = 1024; // datagrams taken per receive() call

/** @brief A numeric address directly; a host name through one DNS lookup. */
bool resolve(asio::io_context &io, const std::string &host, int port, udp::endpoint &out) {
  asio::error_code ec;
  const auto address = asio::ip::make_address_v4(host == "localhost" ? "127.0.0.1" : host, ec);
  if (!ec) {
    out = udp::endpoint(address, static_cast<unsigned short>(port));
    return true;
  }
  udp::resolver resolver(io);
  const auto found = resolver.resolve(udp::v4(), host, std::to_string(port), ec);
  if (ec || found.empty()) return false;
  out = found.begin()->endpoint();
  return true;
}

class UdpChannel : public d::Channel {
public:
  UdpChannel(asio::io_context &io, bool rtp) : socket_(io), rtp_(rtp) {
    std::random_device rd;
    ssrc_ = rd();
  }

  bool open(const d::Endpoint &e, asio::io_context &io) {
    asio::error_code ec;
    udp::endpoint target;
    if (!resolve(io, e.address, e.port, target)) return false;
    socket_.open(udp::v4(), ec);
    if (ec) return false;
    socket_.set_option(udp::socket::reuse_address(true), ec);
#if defined(SO_REUSEPORT) && !defined(__linux__)
    // BSD and macOS need SO_REUSEPORT to share a multicast or broadcast port.
    // Linux shares those with SO_REUSEADDR alone, and SO_REUSEPORT there
    // would split unicast datagrams between the sockets.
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
        if (!resolve(io, e.multicastRelayHost, e.multicastRelayPort, dest_)) return false;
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
    // DIS over UDP is best effort (IEEE 1278.2): a failed send (full buffer,
    // unreachable host) is treated as a lost datagram, which peers already
    // tolerate through heartbeats and dead reckoning.
    asio::error_code ec;
    socket_.send_to(asio::buffer(payload), dest_, 0, ec);
  }

  std::vector<d::Received> receive() override {
    std::vector<d::Received> out;
    for (std::size_t taken = 0; taken < kMaxPerReceive; ++taken) {
      asio::error_code ec;
      udp::endpoint from;
      const std::size_t n = socket_.receive_from(asio::buffer(buffer_), from, 0, ec);
      if (ec) break; // would_block: drained
      const std::size_t rtp = rtpHeaderLength(buffer_.data(), n);
      if (auto pdu = decodePdu(buffer_.data() + rtp, n - rtp)) out.push_back({std::move(*pdu), rtp > 0});
    }
    return out;
  }

private:
  udp::socket socket_;
  udp::endpoint dest_;
  std::vector<std::uint8_t> buffer_ = std::vector<std::uint8_t>(kMaxDatagram);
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

std::size_t rtpHeaderLength(const std::uint8_t *data, std::size_t size) {
  if (size < kRtpHeader || (data[0] & 0xC0) != 0x80) return 0;
  std::size_t length = kRtpHeader + 4 * static_cast<std::size_t>(data[0] & 0x0F);
  if (data[0] & 0x10) {
    if (size < length + 4) return 0;
    length += 4 + 4 * static_cast<std::size_t>(u16(data + length + 2));
  }
  return length < size ? length : 0;
}

} // namespace x3d::runtime::io::dis
