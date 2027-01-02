// The version check in session.hello on the Script host wire, against a host
// that is a list of canned lines.
#include "doctest/doctest.h"

#include "x3drc/script_host.hpp"

#include "JsonLite.hpp"
#include "SaiContext.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/Script.hpp"

#include <memory>
#include <string>
#include <vector>

using x3d::x3drc::ProxyScriptEngine;
using x3d::x3drc::ScriptHostLink;
using x3d::x3drc::ScriptHostOptions;

namespace {

/// Sends a hello with `protocol`, then accepts any program.
struct CannedHost final : ScriptHostLink {
  std::string protocol; ///< the JSON value, or empty for none
  std::vector<std::string> &received;
  std::string pending;

  CannedHost(std::string offer, std::vector<std::string> &log) : protocol(std::move(offer)), received(log) {}

  bool open(std::string &) override {
    pending = R"({"jsonrpc":"2.0","id":7,"method":"session.hello","params":{)" +
              (protocol.empty() ? std::string() : "\"protocol\":" + protocol + ",") + R"("want":["script.host"]}})" "\n";
    return true;
  }
  Io write(std::string_view bytes, Clock::time_point) override {
    received.emplace_back(bytes);
    const auto message = x3d::json::parseComplete(received.back());
    if (const auto *method = message->member("method"); method && method->str() == "script.load")
      pending += R"({"jsonrpc":"2.0","id":)" + std::string(message->member("id")->numberLexeme()) +
                 R"(,"result":{"hooks":[]}})" "\n";
    return Io::Ok;
  }
  Io read(std::string &into, Clock::time_point) override {
    if (pending.empty()) return Io::Timeout;
    into += std::exchange(pending, {});
    return Io::Ok;
  }
  std::string close(bool) override { return {}; }
};

/// What a host that offers `protocol` gets: the lines written to it, whether
/// its Script loaded, and the Script's own log.
struct HelloOutcome {
  std::vector<std::string> received;
  bool loaded = false;
  std::string log;
};

HelloOutcome helloWith(const std::string &protocol) {
  HelloOutcome out;
  ScriptHostOptions options;
  options.language = "ecmascript";
  options.link = [&] { return std::make_unique<CannedHost>(protocol, out.received); };
  ProxyScriptEngine engine(std::move(options));
  x3d::nodes::Script node;
  x3d::runtime::X3DExecutionContext context;
  x3d::runtime::SaiContext sai{context, node, "x3d-cpp", "test"};
  const auto handle = engine.load(node, "function go() {}", sai);
  out.loaded = handle != x3d::runtime::kInvalidScriptHandle;
  out.log = sai.log();
  return out;
}

} // namespace

TEST_CASE("script host wire: a host that speaks 0.1 starts, and the reply names 0.1") {
  for (const char *offer : {R"({"min":"0.1","max":"0.1"})", R"({"min":"0.0","max":"2.5"})", R"("0.1")"}) {
    CAPTURE(offer);
    const HelloOutcome out = helloWith(offer);
    CHECK(out.loaded);
    REQUIRE(!out.received.empty());
    const auto reply = x3d::json::parseComplete(out.received[0]);
    REQUIRE(reply->member("result"));
    CHECK(reply->member("id")->number == 7);
    CHECK(reply->member("result")->member("protocol")->str() == "0.1");
  }
}

TEST_CASE("script host wire: a host of another version is refused, and its Script's log says so") {
  struct Case { const char *offer, *speaks; };
  for (const Case &c : {Case{R"({"min":"0.2","max":"0.3"})", "0.2 to 0.3"}, Case{R"({"min":"1.0","max":"1.0"})", "1.0"},
                        Case{R"("0.0")", "0.0"}}) {
    CAPTURE(c.offer);
    const HelloOutcome out = helloWith(c.offer);
    CHECK_FALSE(out.loaded);
    REQUIRE(out.received.size() == 1); // no program reached it
    const auto reply = x3d::json::parseComplete(out.received[0]);
    const auto *error = reply->member("error");
    REQUIRE(error);
    CHECK(reply->member("id")->number == 7);
    CHECK(error->member("code")->number == -32011);
    CHECK(error->member("data")->member("kind")->str() == "version_mismatch");
    REQUIRE(error->member("data")->member("supported")->array().size() == 1);
    CHECK(error->member("data")->member("supported")->at(0).str() == "0.1");
    CHECK(out.log.find("the host speaks Script host wire " + std::string(c.speaks) + " and this runtime speaks 0.1") !=
          std::string::npos);
  }
}

TEST_CASE("script host wire: a hello without a readable version is refused") {
  for (const char *offer : {"", "0.1", "null", R"("1")", R"("0.1.2")", R"({"min":"0.1"})", R"({"min":0.1,"max":0.1})",
                            R"({"min":"0.x","max":"0.1"})"}) {
    CAPTURE(offer);
    const HelloOutcome out = helloWith(offer);
    CHECK_FALSE(out.loaded);
    REQUIRE(out.received.size() == 1);
    const auto reply = x3d::json::parseComplete(out.received[0]);
    REQUIRE(reply->member("error"));
    CHECK(reply->member("error")->member("code")->number == -32602);
    CHECK(out.log.find("names no version of the Script host wire") != std::string::npos);
  }
}
