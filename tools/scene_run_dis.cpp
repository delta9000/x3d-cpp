#include "scene_run_dis.hpp"

#include "FromChars.hpp"
#include "scene_run_detail.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <variant>

namespace x3d::scene_run::detail {

using namespace x3d::runtime::dis;

namespace {

// ── The fields of each PDU, by the names a scenario and the record use ─────

template <class F> void fields(EntityStatePdu &b, F &&f) {
  f("entity", b.entity);
  f("forceId", b.forceId);
  f("type", b.type);
  f("alternativeType", b.alternativeType);
  f("linearVelocity", b.linearVelocity);
  f("location", b.location);
  f("orientation", b.orientation);
  f("deadReckoning", b.deadReckoning);
  f("linearAcceleration", b.linearAcceleration);
  f("angularVelocity", b.angularVelocity);
  f("appearance", b.appearance);
  f("marking", b.marking);
  f("articulation", b.articulation);
}
template <class F> void fields(BurstDescriptor &b, F &&f) {
  f("munitionType", b.munition);
  f("warhead", b.warhead);
  f("fuse", b.fuse);
  f("quantity", b.quantity);
  f("rate", b.rate);
}
template <class F> void fields(FirePdu &b, F &&f) {
  f("firing", b.firing);
  f("target", b.target);
  f("munition", b.munition);
  f("event", b.event);
  f("fireMissionIndex", b.fireMissionIndex);
  f("location", b.location);
  fields(b.burst, f);
  f("velocity", b.velocity);
  f("range", b.range);
}
template <class F> void fields(DetonationPdu &b, F &&f) {
  f("firing", b.firing);
  f("target", b.target);
  f("munition", b.munition);
  f("event", b.event);
  f("velocity", b.velocity);
  f("location", b.location);
  fields(b.burst, f);
  f("relativeLocation", b.relativeLocation);
  f("result", b.result);
  f("articulation", b.articulation);
}
template <class F> void fields(CollisionPdu &b, F &&f) {
  f("issuing", b.issuing);
  f("colliding", b.colliding);
  f("event", b.event);
  f("type", b.type);
  f("velocity", b.velocity);
  f("mass", b.mass);
  f("location", b.location);
}
template <class F> void fields(EntityManagementPdu &b, F &&f) {
  f("originating", b.originating);
  f("receiving", b.receiving);
  f("requestId", b.requestId);
}
template <class F> void fields(TransmitterPdu &b, F &&f) {
  f("entity", b.entity);
  f("radioId", b.radioId);
  f("radioType", b.radioType);
  f("transmitState", b.transmitState);
  f("inputSource", b.inputSource);
  f("antennaLocation", b.antennaLocation);
  f("relativeAntennaLocation", b.relativeAntennaLocation);
  f("antennaPatternType", b.antennaPatternType);
  f("antennaPatternLength", b.antennaPatternLength);
  f("frequency", b.frequency);
  f("transmitFrequencyBandwidth", b.transmitFrequencyBandwidth);
  f("power", b.power);
  f("modulationSpreadSpectrum", b.modulationSpreadSpectrum);
  f("modulationMajor", b.modulationMajor);
  f("modulationDetail", b.modulationDetail);
  f("modulationSystem", b.modulationSystem);
  f("cryptoSystem", b.cryptoSystem);
  f("cryptoKeyId", b.cryptoKeyId);
  f("lengthOfModulationParameters", b.lengthOfModulationParameters);
}
template <class F> void fields(ReceiverPdu &b, F &&f) {
  f("entity", b.entity);
  f("radioId", b.radioId);
  f("receiverState", b.receiverState);
  f("receivedPower", b.receivedPower);
  f("transmitter", b.transmitter);
  f("transmitterRadioId", b.transmitterRadioId);
}
template <class F> void fields(SignalPdu &b, F &&f) {
  f("entity", b.entity);
  f("radioId", b.radioId);
  f("encodingScheme", b.encodingScheme);
  f("tdlType", b.tdlType);
  f("sampleRate", b.sampleRate);
  f("samples", b.samples);
  f("dataLength", b.dataLength);
  f("data", b.data);
}

// ── The numbers of a compound value, in order ─────────────────────────────

template <class F> void parts(EntityId &v, F &&f) { f(v.site), f(v.application), f(v.entity); }
template <class F> void parts(EntityType &v, F &&f) {
  f(v.kind), f(v.domain), f(v.country), f(v.category), f(v.subcategory), f(v.specific), f(v.extra);
}
template <class F> void parts(Vec3 &v, F &&f) { f(v.x), f(v.y), f(v.z); }
template <class F> void parts(Vec3d &v, F &&f) { f(v.x), f(v.y), f(v.z); }
template <class F> void parts(Orientation &v, F &&f) { f(v.psi), f(v.theta), f(v.phi); }

std::vector<double> numbersOf(const std::string &text) {
  std::vector<double> out;
  std::istringstream in(text);
  for (std::string word; std::getline(in, word, ',');) {
    double value = 0;
    const char *end = word.data() + word.size();
    const auto [rest, error] = x3d::codec::fromChars(word.data(), end, value);
    if (error != std::errc{} || rest != end)
      throw std::invalid_argument("not a number: '" + word + "'");
    out.push_back(value);
  }
  return out;
}

template <class T> void readValue(const std::string &text, T &value) {
  if constexpr (std::is_same_v<T, std::string>) {
    value = text;
  } else {
    const auto numbers = numbersOf(text);
    std::size_t next = 0;
    const auto take = [&](auto &v) {
      if (next == numbers.size()) throw std::invalid_argument("too few numbers: " + text);
      v = static_cast<std::decay_t<decltype(v)>>(numbers[next++]);
    };
    if constexpr (std::is_arithmetic_v<T>) {
      take(value);
    } else if constexpr (std::is_same_v<T, std::vector<std::uint8_t>>) {
      while (next < numbers.size()) take(value.emplace_back());
    } else if constexpr (std::is_same_v<T, std::vector<ArticulationParameter>>) {
      while (next < numbers.size()) {
        auto &record = value.emplace_back();
        float number = 0;
        take(record.designator);
        take(record.changeIndicator);
        take(record.attachedTo);
        take(record.type);
        take(number);
        record.setValue(number);
      }
    } else {
      parts(value, take);
    }
    if (next != numbers.size()) throw std::invalid_argument("too many numbers: " + text);
  }
}

/** Every digit of a number: integers whole, floating values so they read back the same. */
template <class T> std::string exactNum(T v) {
  if constexpr (std::is_integral_v<T>) {
    return std::to_string(v);
  } else {
    if (!std::isfinite(v)) return num(v);
    char text[32];
    std::snprintf(text, sizeof text, "%.*g", std::is_same_v<T, float> ? 9 : 17, static_cast<double>(v));
    return text;
  }
}

template <class T> std::string valueJson(T &value) {
  if constexpr (std::is_same_v<T, std::string>) {
    return jstr(value);
  } else if constexpr (std::is_arithmetic_v<T>) {
    return exactNum(value);
  } else {
    std::string out;
    const auto add = [&](auto v) { out += (out.empty() ? "" : ", ") + exactNum(v); };
    if constexpr (std::is_same_v<T, std::vector<std::uint8_t>>) {
      for (const auto v : value) add(v);
    } else if constexpr (std::is_same_v<T, std::vector<ArticulationParameter>>) {
      for (const auto &r : value)
        add(r.designator), add(r.changeIndicator), add(r.attachedTo), add(r.type), add(r.value());
    } else {
      parts(value, add);
    }
    return "[" + out + "]";
  }
}

const char *const kTypes[] = {"EntityState",  "Fire",        "Detonation", "Collision", "CreateEntity",
                              "RemoveEntity", "Transmitter", "Receiver",   "Signal"};

template <std::size_t I = 0> PduBody bodyNamed(const std::string &type) {
  if constexpr (I == std::variant_size_v<PduBody>) {
    throw std::invalid_argument("unknown PDU type " + type);
  } else {
    return type == kTypes[I] ? PduBody(std::in_place_index<I>) : bodyNamed<I + 1>(type);
  }
}

class RecordingChannel : public Channel {
public:
  RecordingChannel(std::shared_ptr<Channel> channel, Endpoint endpoint, std::string &sent)
      : channel_(std::move(channel)), endpoint_(std::move(endpoint)), sent_(sent) {}
  void send(const Pdu &pdu) override {
    Pdu copy = pdu;
    sent_ += (sent_.empty() ? "" : ", ") + std::string("{\"address\": ") + jstr(endpoint_.address) +
             ", \"port\": " + std::to_string(endpoint_.port) +
             ", \"relayHost\": " + jstr(endpoint_.multicastRelayHost) +
             ", \"relayPort\": " + std::to_string(endpoint_.multicastRelayPort) +
             ", \"rtp\": " + (endpoint_.rtpHeaderExpected ? "true" : "false") +
             ", \"pdu\": " + jstr(kTypes[pdu.body.index()]) +
             ", \"exercise\": " + std::to_string(pdu.exercise) +
             ", \"timestamp\": " + std::to_string(pdu.timestamp);
    std::visit([&](auto &body) {
      fields(body, [&](const char *name, auto &value) {
        sent_ += ", " + jstr(name) + ": " + valueJson(value);
      });
    }, copy.body);
    sent_ += "}";
    channel_->send(pdu);
  }
  std::vector<Received> receive() override { return channel_->receive(); }

private:
  std::shared_ptr<Channel> channel_;
  Endpoint endpoint_;
  std::string &sent_;
};

} // namespace

std::shared_ptr<Channel> ScenarioDis::open(const Endpoint &endpoint) {
  return std::make_shared<RecordingChannel>(network_.open(endpoint), endpoint, sent_);
}

void ScenarioDis::inject(const std::vector<std::string> &words) {
  if (words.size() < 3) throw std::invalid_argument("pdu needs ADDRESS PORT TYPE [field=value ...]");
  Endpoint endpoint;
  endpoint.address = words[0];
  const char *end = words[1].data() + words[1].size();
  const auto [rest, error] = std::from_chars(words[1].data(), end, endpoint.port);
  if (error != std::errc{} || rest != end || endpoint.port < 0 || endpoint.port > 65535)
    throw std::invalid_argument("pdu port must be from 0 to 65535, not '" + words[1] + "'");
  Pdu pdu;
  pdu.body = bodyNamed(words[2]);
  bool rtp = false;
  for (std::size_t i = 3; i < words.size(); ++i) {
    const auto equals = words[i].find('=');
    const std::string name = words[i].substr(0, equals);
    const std::string text = equals == std::string::npos ? "" : words[i].substr(equals + 1);
    bool known = true;
    if (name == "rtp") readValue(text, rtp);
    else if (name == "exercise") readValue(text, pdu.exercise);
    else if (name == "timestamp") readValue(text, pdu.timestamp);
    else {
      known = false;
      std::visit([&](auto &body) {
        fields(body, [&](const char *field, auto &value) {
          if (name != field) return;
          known = true;
          readValue(text, value);
        });
      }, pdu.body);
    }
    if (!known) throw std::invalid_argument(words[2] + " PDU has no field " + name);
  }
  network_.inject(endpoint, pdu, rtp);
}

std::string ScenarioDis::takeSent() { return "[" + std::exchange(sent_, {}) + "]"; }

} // namespace x3d::scene_run::detail
