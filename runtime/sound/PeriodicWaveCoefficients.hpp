#ifndef X3D_RUNTIME_PERIODIC_WAVE_COEFFICIENTS_HPP
#define X3D_RUNTIME_PERIODIC_WAVE_COEFFICIENTS_HPP

#include <cstddef>

namespace x3d::runtime {

// X3D §16.4.16 references the Web Audio PeriodicWave coefficient arrays.
// An empty MF field is treated as omitted. A supplied array includes DC
// and at least the fundamental.
inline bool validPeriodicWaveLengths(std::size_t real, std::size_t imag) {
  return real != 1 && imag != 1 && (real == 0 || imag == 0 || real == imag);
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PERIODIC_WAVE_COEFFICIENTS_HPP
