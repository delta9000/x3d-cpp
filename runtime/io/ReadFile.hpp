#ifndef X3D_RUNTIME_IO_READ_FILE_HPP
#define X3D_RUNTIME_IO_READ_FILE_HPP

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <span>
#include <vector>

namespace x3d::runtime::io::detail {

inline bool readFile(const std::filesystem::path& path, std::vector<std::uint8_t>& out,
                     std::size_t maxBytes = std::numeric_limits<std::size_t>::max(),
                     std::span<const std::uint8_t> limitedFormat = {}) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) return false;
  const std::streamoff size = f.tellg();
  if (size < 0 || static_cast<std::uintmax_t>(size) > out.max_size()) return false;
  if (static_cast<std::uintmax_t>(size) > maxBytes) {
    // With a signature, the cap applies only to that container. An empty
    // signature matches every file. Check on the same open stream before resize.
    f.seekg(0);
    if (std::all_of(limitedFormat.begin(), limitedFormat.end(),
                    [&](std::uint8_t byte) { return f.get() == byte; })) return false;
  }
  out.resize(static_cast<std::size_t>(size));
  f.seekg(0);
  return size == 0 || static_cast<bool>(f.read(reinterpret_cast<char*>(out.data()), size));
}

} // namespace x3d::runtime::io::detail
#endif
