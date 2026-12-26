// Catch a nested PROTO expansion limit before quoting an allotment's
// irrigation run. Water for 45 minutes at two litres per emitter per hour.
#include "x3d/sdk.hpp"
#include <iostream>
#include <set>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
int main() {
  const std::string plot = R"(<X3D profile="Full" version="4.0"><Scene>
    <ProtoDeclare name="Drip"><ProtoBody>
      <Shape><Cylinder radius=".01" height=".02"/></Shape>
    </ProtoBody></ProtoDeclare>
    <ProtoDeclare name="Lateral"><ProtoBody><Group>
      <ProtoInstance name="Drip"/>
      <Transform translation=".5 0 0"><ProtoInstance name="Drip"/></Transform>
      <Transform translation="1 0 0"><ProtoInstance name="Drip"/></Transform>
      <Transform translation="1.5 0 0"><ProtoInstance name="Drip"/></Transform>
    </Group></ProtoBody></ProtoDeclare>
    <ProtoInstance name="Lateral"/>
    <Transform translation="0 0 1"><ProtoInstance name="Lateral"/></Transform>
    <Transform translation="0 0 2"><ProtoInstance name="Lateral"/></Transform>
  </Scene></X3D>)";
  sdk::ParseLimits budget;
  const auto quote = [&](std::size_t allowance) {
    budget.maxProtoInstances = allowance;
    return sdk::loadDocument(plot, sdk::Encoding::XML, "", {}, {}, budget);
  };
  if (quote(14).status != sdk::LoadResult::Status::LimitExceeded)
    return 1;
  auto full = quote(15);
  if (!full || !full.document.protoWarnings.empty())
    return 1;
  const auto expansions = full.document.parseStats.protoInstances;
  auto s = sdk::RuntimeSession::create(std::move(full.document));
  std::set<std::pair<float, float>> outlets;
  for (auto id : s->fullSnapshot().added) {
    const auto p =
        s->extractor().item(id).worldTransform.transformPoint({0, 0, 0});
    if (!outlets.emplace(p.x, p.z).second)
      return 1; // Two drippers must not service the same plant.
  }
  const double litres = static_cast<double>(outlets.size()) * 2 * 45 / 60;
  std::cout << expansions << " expansions, " << outlets.size() << " outlets, "
            << litres << " L per run\n";
  return expansions == 15 && litres == 18 && outlets.contains({1.5f, 2.f}) ? 0
                                                                           : 1;
}
