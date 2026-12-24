// What the x3d tools print to stderr about a scene.
#ifndef X3D_TOOLS_CLI_REPORT_HPP
#define X3D_TOOLS_CLI_REPORT_HPP

#include "RouteDiagnostics.hpp"
#include "ScriptSystem.hpp"
#include "x3d/document.hpp"
#include "x3d/nodes/Script.hpp"

#include <cstddef>
#include <filesystem>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace x3d::cli {

/// Scene text for a terminal: control bytes (C0, DEL) become \xNN so a hostile
/// DEF name or url cannot drive the terminal with escape sequences.
inline std::string printable(std::string_view s) {
  static const char *const kHex = "0123456789abcdef";
  std::string out;
  out.reserve(s.size());
  for (const char c : s) {
    const auto u = static_cast<unsigned char>(c);
    if (u < 0x20 || u == 0x7f) {
      out += "\\x";
      out += kHex[u >> 4];
      out += kHex[u & 0xF];
    } else {
      out += c;
    }
  }
  return out;
}

/// Throws "cannot read ..." when `path` names nothing, or a directory.
inline void requireFile(const std::string &path) {
  std::error_code ec;
  const auto status = std::filesystem::status(path, ec);
  if (status.type() == std::filesystem::file_type::not_found)
    throw std::runtime_error("cannot read '" + path + "': no such file");
  if (std::filesystem::is_directory(status))
    throw std::runtime_error("cannot read '" + path + "': it is a directory");
}

/// Each reader, range, PROTO and Inline warning of a parsed document.
inline void printWarnings(const runtime::X3DDocument &doc, std::ostream &err) {
  for (const auto &w : doc.readerWarnings)
    err << "warning: reader: " << printable(w.detail) << "\n";
  for (const auto &w : doc.rangeWarnings)
    err << "warning: range: " << printable(w.message()) << "\n";
  for (const auto &w : doc.protoWarnings)
    err << "warning: proto: " << printable(w.detail) << "\n";
  for (const auto &w : doc.inlineWarnings)
    err << "warning: inline: " << printable(w.detail) << "\n";
}

/// Each ROUTE the runtime drops, for the commands that run a scene.
inline void printRouteWarnings(runtime::Scene &scene, std::ostream &err) {
  for (const auto &problem : runtime::routeDiagnostics(scene))
    err << "warning: route: " << printable(problem.message) << "\n";
}

/// Prints each Script's log (load errors and Browser.print output) as it
/// grows, one line per message.
class ScriptLogs {
public:
  /// Follows every Script of the graph `forEachNode` walks. `nameOf` names a
  /// node as the trace does, or answers "".
  template <class ForEachNode, class NameOf>
  ScriptLogs(runtime::ScriptSystem *scripts, ForEachNode &&forEachNode, NameOf &&nameOf)
      : scripts_(scripts) {
    if (!scripts_) return;
    forEachNode([&](nodes::X3DNode *n) {
      if (auto *s = dynamic_cast<nodes::Script *>(n)) {
        std::string name = nameOf(n);
        logs_.push_back({s, name.empty() ? "Script" : std::move(name), 0});
      }
    });
  }

  void print(const std::string &when, std::ostream &err) {
    for (auto &l : logs_) {
      const auto *sai = scripts_->saiFor(l.script);
      if (!sai || sai->log().size() <= l.printed) continue;
      std::string_view text(sai->log());
      text.remove_prefix(l.printed);
      l.printed = sai->log().size();
      while (!text.empty()) {
        const auto nl = text.find('\n');
        err << "script " << printable(l.name) << " (" << when
            << "): " << printable(text.substr(0, nl)) << "\n";
        if (nl == std::string_view::npos) break;
        text.remove_prefix(nl + 1);
      }
    }
  }

private:
  struct Log {
    nodes::Script *script;
    std::string name;
    std::size_t printed;
  };
  runtime::ScriptSystem *scripts_;
  std::vector<Log> logs_;
};

} // namespace x3d::cli

#endif
