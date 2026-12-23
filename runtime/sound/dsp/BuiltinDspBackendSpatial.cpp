#include "BuiltinDspBackendDetail.hpp"
#include "Attenuation.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace x3d::runtime {

using namespace dsp_detail;

namespace {

double dopplerRatio(const NodeParams &p, double x, double y, double z, double distance) {
  if (!p.dopplerEnabled || !(distance > 1e-12)) return 1.0;
  constexpr double speedOfSound = 343.0;
  constexpr double radialLimit = 0.95 * speedOfSound;
  const auto radial = [&](const float (&velocity)[3]) {
    const double speed = (x * velocity[0] + y * velocity[1] + z * velocity[2]) / distance;
    return std::isfinite(speed) ? std::clamp(speed, -radialLimit, radialLimit) : 0.0;
  };
  return (speedOfSound + radial(p.listenerVelocity)) /
         (speedOfSound + radial(p.sourceVelocity));
}

// Brown and Duda's structural HRTF ("A structural model for binaural sound
// synthesis", IEEE TSAP 6(5), 1998): per ear, the Woodworth interaural time
// delay of a spherical head, a one-pole/one-zero head-shadow filter set by
// the angle of incidence, and five pinna echoes whose delays follow azimuth
// and elevation. The ears sit on the listener's right axis; the head radius
// is half the interauralDistance (0.0875 m by default). A source at the
// listener's position is heard straight ahead.
void renderHrtf(Voice &voice, const AudioBlock &in, const NodeParams &np,
                double sx, double sy, double sz, double distGain,
                double sampleRate) {
  constexpr double c = 343.0;
  constexpr double alphaMin = 0.1, thetaMin = 150.0;
  constexpr double rho[5] = {0.5, -1.0, 0.5, -0.25, 0.25};
  constexpr double pinnaA[5] = {1.0, 5.0, 5.0, 5.0, 5.0};
  constexpr double pinnaB[5] = {2.0, 4.0, 7.0, 11.0, 13.0};
  constexpr double pinnaD[5] = {1.0, 0.5, 0.5, 0.5, 0.5};
  constexpr double kRad = kPi / 180.0;
  const double ear = std::isfinite(np.interauralDistance) && np.interauralDistance > 0.0f
      ? 0.5 * double(np.interauralDistance) : 0.0875;
  const double a = std::clamp(ear, 0.005, 1.0);
  auto &st = voice.hrtf;
  // Longest delay: the far-ear ITD plus the longest pinna echo.
  const double longest = a / c * (1.0 + kPi / 2.0) + 18.0 / 44100.0;
  const auto capacity = static_cast<std::size_t>(std::ceil(longest * sampleRate)) + 4;
  if (st.ring.size() != capacity) {
    st.ring.assign(capacity, 0.0f);
    st.write = 0;
    st.primed = false;
  }
  const double elevation = std::asin(std::clamp(sy, -1.0, 1.0)) / kRad; // degrees
  double target[2][6];
  for (int e = 0; e < 2; ++e) {
    const double side = e == 0 ? -1.0 : 1.0;
    // Incidence: the angle between the source and this ear's axis.
    const double gamma = std::acos(std::clamp(side * sx, -1.0, 1.0));
    target[e][0] = gamma < kPi / 2.0 ? a / c * (1.0 - std::cos(gamma))
                                     : a / c * (1.0 + gamma - kPi / 2.0);
    // Azimuth toward this ear, degrees, 0 straight ahead.
    const double azimuth = std::atan2(side * sx, sz) / kRad;
    for (int k = 0; k < 5; ++k) {
      const double samples44k = pinnaA[k] * std::cos(0.5 * azimuth * kRad) *
                                    std::sin(pinnaD[k] * (90.0 - elevation) * kRad) +
                                pinnaB[k];
      target[e][k + 1] = target[e][0] + std::max(0.0, samples44k) / 44100.0;
    }
    // Head shadow H(s) = (beta + alpha s) / (beta + s), beta = 2c/a, by the
    // bilinear transform.
    const double alpha = (1.0 + alphaMin / 2.0) +
                         (1.0 - alphaMin / 2.0) * std::cos(gamma / kRad / thetaMin * kPi);
    const double beta = 2.0 * c / a;
    const double k2 = 2.0 * sampleRate;
    auto &h = st.ear[e];
    h.b0 = (beta + alpha * k2) / (beta + k2);
    h.b1 = (beta - alpha * k2) / (beta + k2);
    h.a1 = (beta - k2) / (beta + k2);
    if (!st.primed) std::copy(target[e], target[e] + 6, h.delay);
  }
  st.primed = true;
  const std::size_t size = st.ring.size();
  const auto read = [&](double delaySamples) {
    delaySamples = std::clamp(delaySamples, 0.0, double(size - 2));
    const auto whole = static_cast<std::size_t>(delaySamples);
    const double frac = delaySamples - double(whole);
    const std::size_t i0 = (st.write + size - whole) % size;
    const std::size_t i1 = i0 == 0 ? size - 1 : i0 - 1;
    return double(st.ring[i0]) + (double(st.ring[i1]) - st.ring[i0]) * frac;
  };
  const std::size_t frames = in.samples.size();
  for (std::size_t i = 0; i < frames; ++i) {
    st.ring[st.write] = std::isfinite(in.samples[i]) ? in.samples[i] : 0.0f;
    const double t = frames > 1 ? double(i + 1) / double(frames) : 1.0;
    for (int e = 0; e < 2; ++e) {
      auto &h = st.ear[e];
      double v = 0.0;
      for (int k = 0; k < 6; ++k) {
        const double delay = (h.delay[k] + (target[e][k] - h.delay[k]) * t) * sampleRate;
        v += (k == 0 ? 1.0 : rho[k - 1]) * read(delay);
      }
      const double y = h.b0 * v + h.b1 * h.x1 - h.a1 * h.y1;
      h.x1 = v;
      h.y1 = std::isfinite(y) ? y : 0.0;
      voice.block.samples[2 * i + e] = static_cast<float>(h.y1 * distGain);
    }
    st.write = (st.write + 1) % size;
  }
  for (int e = 0; e < 2; ++e) std::copy(target[e], target[e] + 6, st.ear[e].delay);
}

} // namespace

void BuiltinDspBackend::Impl::renderPanner(Node &n, Voice &voice, Pull pull) {
  const NodeParams &np = n.params;
  const double dx = double(np.sourcePosition[0]) - np.listenerPosition[0];
  const double dy = double(np.sourcePosition[1]) - np.listenerPosition[1];
  const double dz = double(np.sourcePosition[2]) - np.listenerPosition[2];
  const double d = std::sqrt(dx * dx + dy * dy + dz * dz);

  const bool classicSound = np.distanceModel == DistanceModel::Ellipsoid;
  // The placements of a classic Sound share one path, so one that starts late
  // plays in phase, until Doppler gives a placement its own pitch.
  if (!classicSound || np.independentPannerPath || np.dopplerEnabled || voice.pannerPath != 0) {
    // Keep the same pull path when Doppler toggles so phase is continuous.
    if (voice.pannerPath == 0) voice.pannerPath = ++lastPannerPath;
    pull.path = voice.pannerPath;
    pull.pitch *= dopplerRatio(np, dx, dy, dz, d);
  }
  const bool binaural = np.hrtf && np.spatialize;
  // Panning places two sides, so a wider bus is mixed down to them first.
  // Without it the source keeps its channels (§16.4.17).
  AudioBlock in = sumInputs(n, pull, binaural ? 1 : 0, np.spatialize ? 2 : kMaxAudioChannels);

  // 2. Distance (or ellipsoid), cone, intensity and gain (Attenuation.hpp).
  const double distGain = listenerLevel(np);

  // 3. Listener frame: right = forward x up, up re-orthogonalised.
  double fX = static_cast<double>(np.listenerForward[0]);
  double fY = static_cast<double>(np.listenerForward[1]);
  double fZ = static_cast<double>(np.listenerForward[2]);
  double uX = static_cast<double>(np.listenerUp[0]);
  double uY = static_cast<double>(np.listenerUp[1]);
  double uZ = static_cast<double>(np.listenerUp[2]);
  double rX = fY * uZ - fZ * uY;
  double rY = fZ * uX - fX * uZ;
  double rZ = fX * uY - fY * uX;
  const double rLen = std::sqrt(rX * rX + rY * rY + rZ * rZ);
  const double fLen = std::sqrt(fX * fX + fY * fY + fZ * fZ);

  // Source direction in listener coordinates: x right, y up, z forward.
  double sx = 0.0, sy = 0.0, sz = 1.0;
  const bool located = rLen > 1e-12 && fLen > 1e-12 && d > 1e-12;
  if (located) {
    rX /= rLen; rY /= rLen; rZ /= rLen;
    fX /= fLen; fY /= fLen; fZ /= fLen;
    // up' = right x forward
    uX = rY * fZ - rZ * fY;
    uY = rZ * fX - rX * fZ;
    uZ = rX * fY - rY * fX;
    const double srcX = dx / d, srcY = dy / d, srcZ = dz / d;
    sx = std::clamp(rX * srcX + rY * srcY + rZ * srcZ, -1.0, 1.0);
    sy = std::clamp(uX * srcX + uY * srcY + uZ * srcZ, -1.0, 1.0);
    sz = std::clamp(fX * srcX + fY * srcY + fZ * srcZ, -1.0, 1.0);
  }

  if (binaural) {
    voice.block.clear(pull.frames, 2);
    renderHrtf(voice, in, np, sx, sy, sz, distGain, pull.sampleRate);
    // Binaural delay and filter history can still contribute after EOF.
    voice.block.providedFrames = in.providedFrames;
    for (int frame = pull.frames; frame > in.providedFrames; --frame) {
      const auto sample = std::size_t(frame - 1) * 2;
      if (voice.block.samples[sample] != 0.0f || voice.block.samples[sample + 1] != 0.0f) {
        voice.block.providedFrames = frame;
        break;
      }
    }
    return;
  }
  voice.hrtf = {};

  // Fold the rear hemisphere onto the front for both stereo pan laws.
  const double azimuth = np.spatialize && std::hypot(sx, sz) > 1e-12
      ? std::atan2(sx, std::abs(sz)) : 0.0;
  const double pan = 0.5 + azimuth / kPi;
  const bool squaredPan = classicSound && np.spatialize;
  const double gL = squaredPan ? 1.0 - pan * pan : std::cos(pan * (kPi / 2.0));
  const double gR = squaredPan ? 1.0 - (1.0 - pan) * (1.0 - pan) : std::sin(pan * (kPi / 2.0));

  if (in.channels > 1) {
    if (squaredPan) {
      for (std::size_t i = 0; i < in.samples.size(); i += in.channels) {
        in.samples[i] *= static_cast<float>(gL);
        in.samples[i + 1] *= static_cast<float>(gR);
      }
    } else if (!classicSound && azimuth != 0.0) {
      // Web Audio equal-power stereo panning keeps the near channel and
      // distributes the far channel to both speakers.
      const int nearChannel = azimuth > 0 ? 1 : 0;
      const int farChannel = 1 - nearChannel;
      const float crossGain = static_cast<float>(std::sin(std::abs(azimuth)));
      const float farGain = static_cast<float>(std::cos(azimuth));
      for (std::size_t i = 0; i < in.samples.size(); i += 2) {
        in.samples[i + nearChannel] += in.samples[i + farChannel] * crossGain;
        in.samples[i + farChannel] *= farGain;
      }
    }
    applyGain(in, static_cast<float>(distGain));
    voice.block = std::move(in);
    return;
  }

  voice.block.clear(pull.frames, 2);
  voice.block.providedFrames = in.providedFrames;
  for (std::size_t i = 0; i < in.samples.size(); ++i) {
    const double sample = in.samples[i] * distGain;
    voice.block.samples[2 * i] = static_cast<float>(sample * gL);
    voice.block.samples[2 * i + 1] = static_cast<float>(sample * gR);
  }
}

} // namespace x3d::runtime
