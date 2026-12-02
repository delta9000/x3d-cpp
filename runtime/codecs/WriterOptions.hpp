#ifndef X3D_WRITER_OPTIONS_HPP
#define X3D_WRITER_OPTIONS_HPP

#include <optional>

namespace x3d::codec {

struct WriterOptions {
  // 1..17 significant digits. Unset uses shortest round-trip formatting.
  std::optional<int> significantDigits = std::nullopt;
};

} // namespace x3d::codec

#endif // X3D_WRITER_OPTIONS_HPP
