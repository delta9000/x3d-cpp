// A link to a real Script host whose runtime seems to speak another version of
// the Script host wire: the version in the hello reply is replaced.
#ifndef X3DRC_TESTS_VERSION_LINK_HPP
#define X3DRC_TESTS_VERSION_LINK_HPP

#include "x3drc/script_host.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace x3d::x3drc::test {

struct AnswersVersion final : ScriptHostLink {
  std::unique_ptr<ScriptHostLink> host;
  std::string version;

  AnswersVersion(std::unique_ptr<ScriptHostLink> link, std::string answer)
      : host(std::move(link)), version(std::move(answer)) {}

  bool open(std::string &error) override { return host->open(error); }
  Io write(std::string_view bytes, Clock::time_point deadline) override {
    std::string out(bytes);
    const std::string spoken = R"("protocol":"0.1")";
    if (const auto at = out.find(spoken); at != std::string::npos)
      out.replace(at, spoken.size(), R"("protocol":")" + version + '"');
    return host->write(out, deadline);
  }
  Io read(std::string &into, Clock::time_point deadline) override { return host->read(into, deadline); }
  std::string close(bool kill) override { return host->close(kill); }
};

} // namespace x3d::x3drc::test

#endif // X3DRC_TESTS_VERSION_LINK_HPP
