// Finds files that ship beside an installed tool: an install holds the tools
// in bin/ and their data in share/x3d_cpp/ (docs/wiki/how-to/build-and-install.md).
// The paths follow the running executable, so a moved prefix keeps working.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <system_error>

#if defined(__APPLE__)
#include <mach-o/dyld.h>

#include <cstdint>
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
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
#elif defined(_WIN32)
  std::wstring buf(MAX_PATH, L'\0');
  DWORD size = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
  // A full buffer holds a cut-off name; no name is longer than this.
  while (size == buf.size() && size < 32768) {
    buf.resize(size * 2);
    size = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
  }
  if (size == 0 || size == buf.size())
    return std::nullopt;
  buf.resize(size);
  const auto p = std::filesystem::canonical(buf, ec);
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
