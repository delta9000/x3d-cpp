// Close a five-cent return window, then apply a new per-bottle credit.
#include "QuickJsBackend.hpp"
#include "x3d/sdk.hpp"

#include <iostream>
#include <memory>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;

int main() {
  // A CDATA program would take precedence over later URL changes.
  auto doc = sdk::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <Script DEF='Refund' url='"ecmascript:
        var cents = 0;
        function bottles(n) { cents += 5*n; }
        function shutdown() { Browser.description = cents + &apos; cents settled&apos;; }
    "'>
      <field name='bottles' type='SFInt32' accessType='inputOnly'/>
    </Script>
  </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::SessionOptions options;
  auto engine = std::make_shared<x3d::runtime::QuickJsBackend>();
  options.scripts.engines.push_back(engine);
  auto returns = sdk::RuntimeSession::create(std::move(doc), options);
  auto &ctx = returns->context();
  auto refund = returns->scene().resolve("Refund");
  returns->tick(0);
  if (ctx.postEvent(refund.get(), "bottles", 7) != sdk::FieldWriteResult::Ok)
    return 1;
  returns->tick(1);
  // The preferred program is incomplete. Both candidates are local strings.
  const std::string draft = "function bottles(n) {";
  const std::string approved = R"(
    var receipt, credit = 0;
    function initialize() { receipt = Browser.description; }
    function bottles(n) {
      credit += 10*n;
      Browser.description = receipt + ", " + credit + " cents due";
    }
  )";
  if (engine->syntaxError(draft).empty() ||
      !engine->syntaxError(approved).empty())
    return 1;
  x3d::core::MFString rates{"ecmascript:" + draft, "ecmascript:" + approved};
  if (ctx.postEvent(refund.get(), "set_url", rates) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  returns->tick(2);
  std::cout << ctx.browser().description() << '\n';
  if (ctx.browser().description() != "35 cents settled")
    return 1;
  if (ctx.postEvent(refund.get(), "bottles", 4) != sdk::FieldWriteResult::Ok)
    return 1;
  returns->tick(3);
  std::cout << ctx.browser().description() << '\n';
  if (ctx.browser().description() != "35 cents settled, 40 cents due")
    return 1;
}
