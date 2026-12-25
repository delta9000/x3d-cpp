// What the structured fuzz harnesses share: an input read as a stream of small
// choices, and the suite scenes to start from.
#ifndef X3D_TEST_SUPPORT_FUZZ_CHOICES_HPP
#define X3D_TEST_SUPPORT_FUZZ_CHOICES_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace x3d::test {

/// The input as choices; zeros once it has run out.
class Choices {
public:
  Choices(const std::uint8_t *data, std::size_t size) : at_(data), end_(data + size) {}

  /// A number below `n` (at most 65,536), from one byte, or two where `n` needs them.
  unsigned below(unsigned n) {
    unsigned value = byte();
    if (n > 256) value = value << 8 | byte();
    return value % n;
  }
  template <class T, std::size_t N> const T &from(const T (&options)[N]) { return options[below(N)]; }
  template <class T> const T &from(const std::vector<T> &options) {
    return options[below(static_cast<unsigned>(std::min<std::size_t>(options.size(), 65536)))];
  }
  bool done() const { return at_ == end_; }

private:
  unsigned byte() { return at_ == end_ ? 0 : *at_++; }

  const std::uint8_t *at_, *end_;
};

/// Every .x3d file under `directory`, sorted, so that a number names a scene
/// as long as no scene is added.
inline std::vector<std::string> sceneFiles(const std::string &directory) {
  std::vector<std::string> files;
  for (const auto &entry : std::filesystem::recursive_directory_iterator(directory))
    if (entry.path().extension() == ".x3d") files.push_back(entry.path().generic_string());
  std::sort(files.begin(), files.end());
  return files;
}

} // namespace x3d::test

#endif
