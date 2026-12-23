// File names as the runtime passes them: UTF-8 text on every platform. On
// Windows std::filesystem::path(std::string) and std::ifstream(std::string)
// read the bytes in the system code page, so names go through these instead.
#ifndef X3D_RUNTIME_FILE_PATH_HPP
#define X3D_RUNTIME_FILE_PATH_HPP

#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

namespace x3d::runtime {

/// The file that UTF-8 `name` names. Bytes that are not UTF-8 keep the
/// platform's own reading (the system code page on Windows).
inline std::filesystem::path utf8Path(std::string_view name) {
  try {
    return std::filesystem::path(std::u8string(name.begin(), name.end()));
  } catch (const std::system_error &) {
    return std::filesystem::path(name);
  }
}

/// `path` as UTF-8 with the platform's separators.
inline std::string pathText(const std::filesystem::path &path) {
  const std::u8string text = path.u8string();
  return {text.begin(), text.end()};
}

/// `path` as UTF-8 with '/' separators, as urls spell it.
inline std::string genericPathText(const std::filesystem::path &path) {
  const std::u8string text = path.generic_u8string();
  return {text.begin(), text.end()};
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_FILE_PATH_HPP
