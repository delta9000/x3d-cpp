// The level a §16 Panner gives a source at the listener, from the geometry in
// NodeParams. The built-in DSP backend renders with it. SoundSystem also uses
// the distance attenuation to rank classic Sound voices (§16.2.2).
#ifndef X3D_RUNTIME_SOUND_ATTENUATION_HPP
#define X3D_RUNTIME_SOUND_ATTENUATION_HPP

#include "AudioBackend.hpp"

#include <algorithm>
#include <cmath>

namespace x3d::runtime {

/**
 * @brief §16.4.17 Sound distance attenuation.
 * @details Two ellipsoids with one focus at the source, oriented along
 *          `direction`. Along the line from the source to the listener at
 *          angle theta from the direction, an ellipsoid of front/back extents
 *          F/B reaches 2FB / ((F+B) - (F-B)cos theta). Full level inside the
 *          inner ellipsoid, a linear-in-dB fall to -20 dB at the outer,
 *          silence beyond.
 */
inline double ellipsoidAttenuation(const NodeParams &np) {
  double d = np.ellipsoidLocalDistance;
  double cosT = std::clamp(double(np.ellipsoidLocalCosine), -1.0, 1.0);
  if (d < 0) {
    const double vx = double(np.listenerPosition[0]) - np.sourcePosition[0];
    const double vy = double(np.listenerPosition[1]) - np.sourcePosition[1];
    const double vz = double(np.listenerPosition[2]) - np.sourcePosition[2];
    d = std::hypot(vx, vy, vz);
    const double dl = std::hypot(double(np.direction[0]), double(np.direction[1]), double(np.direction[2]));
    cosT = d > 0 && dl > 0
        ? std::clamp((vx * np.direction[0] + vy * np.direction[1] + vz * np.direction[2]) / (d * dl), -1.0, 1.0)
        : 1.0;
  }
  auto reach = [cosT](double front, double back) {
    if (cosT == 1.0) return front;
    if (cosT == -1.0) return back;
    const double denom = front * (1.0 - cosT) + back * (1.0 + cosT);
    return denom > 0.0 ? 2.0 * front * back / denom : 0.0;
  };
  const double rMin = reach(np.minFront, np.minBack);
  const double rMax = reach(np.maxFront, np.maxBack);
  if (d <= rMin) return 1.0;
  if (d > rMax) return 0.0;
  return std::pow(10.0, -(d - rMin) / (rMax - rMin));
}

inline double ellipsoidGain(const NodeParams &np) {
  // Zero mutes. Positive intensities interpolate in dB from -20 to 0.
  const double intensityGain = np.intensity > 0.0f ? std::pow(10.0, double(np.intensity) - 1.0) : 0.0;
  return ellipsoidAttenuation(np) * intensityGain;
}

/**
 * @brief The Web Audio distance gain of DistanceModel Linear, Inverse or
 *        Exponential at distance `d` (1 for Ellipsoid).
 * @details A referenceDistance <= 0 is clamped to a small positive floor so
 *          the inverse and exponential formulae stay defined.
 */
inline double distanceGain(const NodeParams &np, double d) {
  double ref = static_cast<double>(np.referenceDistance);
  if (ref <= 0.0) ref = 1e-6;
  const double maxD = static_cast<double>(np.maxDistance);
  const double rolloff = static_cast<double>(np.rolloffFactor);
  switch (np.distanceModel) {
  case DistanceModel::Ellipsoid:
    return 1.0;
  case DistanceModel::Linear: {
    // gain = 1 - rolloff * (clamp(d, ref, max) - ref) / (max - ref), in [0, 1].
    const double dClamped = d < ref ? ref : (d > maxD ? maxD : d);
    const double denom = maxD - ref;
    const double g = denom > 1e-12 ? 1.0 - rolloff * (dClamped - ref) / denom : 1.0;
    return g < 0.0 ? 0.0 : g;
  }
  case DistanceModel::Inverse: {
    // gain = ref / (ref + rolloff * (max(d, ref) - ref))
    const double dEffective = d < ref ? ref : d;
    const double denom = ref + rolloff * (dEffective - ref);
    return denom > 1e-12 ? ref / denom : 1.0;
  }
  case DistanceModel::Exponential: {
    // gain = (max(d, ref) / ref) ^ (-rolloff)
    const double dEffective = d < ref ? ref : d;
    return std::pow(dEffective / ref, -rolloff);
  }
  }
  return 1.0;
}

/**
 * @brief The level a Panner gives its input at the listener: the ellipsoid
 *        model for DistanceModel::Ellipsoid, otherwise the distance gain
 *        times the cone gain (X3D cone angles are full angles in radians,
 *        centred on the source axis) times intensity and gain.
 */
inline double listenerLevel(const NodeParams &np) {
  if (np.distanceModel == DistanceModel::Ellipsoid) return ellipsoidGain(np); // §16.4.17
  const double dx = double(np.sourcePosition[0]) - np.listenerPosition[0];
  const double dy = double(np.sourcePosition[1]) - np.listenerPosition[1];
  const double dz = double(np.sourcePosition[2]) - np.listenerPosition[2];
  const double d = std::sqrt(dx * dx + dy * dy + dz * dz);
  double level = distanceGain(np, d);
  const auto &axis = np.direction;
  const double length = std::hypot(double(axis[0]), double(axis[1]), double(axis[2]));
  if (length > 0 && d > 0) {
    const double cosine = -(axis[0] * dx + axis[1] * dy + axis[2] * dz) / (length * d);
    const double angle = 2.0 * std::acos(std::clamp(cosine, -1.0, 1.0));
    const double inner = np.coneInnerAngle;
    const double outer = std::max(inner, double(np.coneOuterAngle));
    if (angle > inner)
      level *= angle >= outer ? np.coneOuterGain
                              : std::lerp(1.0, double(np.coneOuterGain), (angle - inner) / (outer - inner));
  }
  return level * double(np.intensity) * np.gain;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SOUND_ATTENUATION_HPP
