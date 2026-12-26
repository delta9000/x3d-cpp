// A fossil kiosk sends visitors to the first locally available exhibit.
// The host routes an offline request. No URL is fetched.
#include "QuickJsBackend.hpp"
#include "x3d/session.hpp"

#include <cstdint>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;

namespace {
constexpr auto tour = R"(<X3D profile='Full' version='4.0'><Scene>
  <Switch DEF='Message' whichChoice='-1'>
    <Group DEF='QueueAccepted'/><Group DEF='Unavailable'/>
  </Switch>
  <Script DEF='Docent'>
    <field name='status' type='SFInt32' accessType='outputOnly'/>
    <![CDATA[ecmascript:
      function initialize() {
        try {
          Browser.loadURL(['ammonite-3d.x3d', 'ammonite.x3d'], 'target=_self');
          status = 0;
        } catch (error) { status = 1; }
      }
    ]]>
  </Script>
  <ROUTE fromNode='Docent' fromField='status' toNode='Message' toField='set_whichChoice'/>
</Scene></X3D>)";

void visit(bool staffed) {
  std::vector<std::string> queue;
  sdk::SessionOptions options;
  options.scripts.engines.push_back(
      std::make_shared<x3d::runtime::QuickJsBackend>());
  if (staffed) {
    options.scripts.browserHandler = [&](sdk::BrowserRequest r) {
      if (r.kind != sdk::BrowserRequest::Kind::LoadUrl ||
          r.parameter != std::vector<std::string>{"target=_self"})
        throw std::runtime_error("unexpected route");
      queue.insert(queue.end(), r.url.begin(), r.url.end());
    };
  }
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(tour, sdk::Encoding::XML), options);
  if (!queue.empty())
    throw std::runtime_error("premature navigation");
  session->tick(0);
  session->tick(1);
  const auto message = session->scene().defs.at("Message");
  const auto state =
      sdk::readField<std::int32_t>(*message, "whichChoice").value();
  if (!staffed) {
    if (state != 1 || !queue.empty())
      throw std::runtime_error("expected a local warning");
    std::cout << "No host callback, navigation unavailable\n";
    return;
  }
  if (state != 0 ||
      queue != std::vector<std::string>{"ammonite-3d.x3d", "ammonite.x3d"})
    throw std::runtime_error("lost or repeated request");
  for (const auto &name : queue) {
    if (name != "ammonite.x3d")
      continue;
    constexpr auto exhibit = R"(<X3D profile='Full' version='4.0'><Scene>
      <WorldInfo DEF='Card' title='Ammonite, Jurassic'/>
    </Scene></X3D>)";
    auto next = sdk::RuntimeSession::create(
        sdk::parseDocument(exhibit, sdk::Encoding::XML));
    const auto title =
        sdk::readField<std::string>(*next->scene().defs.at("Card"), "title")
            .value();
    if (title != "Ammonite, Jurassic" || session->scene().resolve("Card"))
      throw std::runtime_error("exhibit isolation failed");
    std::cout << "Opened fallback " << name << " with card " << title << '\n';
    return;
  }
  throw std::runtime_error("no local exhibit");
}
} // namespace

int main() try {
  visit(false);
  visit(true);
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
