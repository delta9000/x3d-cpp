// Finds files that ship beside an installed tool: an install holds the tools
// in bin/ and their data in share/x3d_cpp/ (docs/wiki/how-to/build-and-install.md).
// The paths follow the running executable, so a moved prefix keeps working.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <system_error>

#ifdef __APPLE__
#include <mach-o/dyld.h>

#include <cstdint>
#endif

namespace x3d::tools {

/// The folder of the running executable, or nothing where it is unknown.
inline std::optional<std::filesystem::path> executableDir() {
  std::error_code ec;
#if defined(__APPLE__)
  std::uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size);
  std::string buf(size, '\0');
  if (_NSGetExecutablePath(buf.data(), &size) != 0)
    return std::nullopt;
  const auto p = std::filesystem::canonical(buf.c_str(), ec);
#else
  const auto p = std::filesystem::read_symlink("/proc/self/exe", ec);
#endif
  if (ec)
    return std::nullopt;
  return p.parent_path();
}

/// Where share/x3d_cpp/`name` is for a tool in bin/. It may not exist.
inline std::optional<std::filesystem::path>
installedData(const std::filesystem::path &name) {
  const auto dir = executableDir();
  if (!dir)
    return std::nullopt;
  return *dir / ".." / "share" / "x3d_cpp" / name;
}

/// The Java Script host jar: the installed one, else the build tree's.
inline std::string javaHostJar(const char *buildTreeJar) {
  std::error_code ec;
  if (const auto jar = installedData("x3drc-script-host.jar");
      jar && std::filesystem::is_regular_file(*jar, ec))
    return std::filesystem::canonical(*jar, ec).string();
  return buildTreeJar;
}

} // namespace x3d::tools
