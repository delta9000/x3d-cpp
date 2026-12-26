// A forest transect embeds a canopy model. Multiply the transmitted fractions
// of the crown and shrub layers to estimate illuminance at ground level.
#include "AssetDocumentResolvers.hpp"
#include "x3d/ext.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include "x3d/sdk.hpp"
#include <any>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>

namespace sdk = x3d::sdk;
namespace ext = x3d::ext;

class Foliage final : public x3d::nodes::X3DChildNode {
public:
  float transmission = 1;
  std::string nodeTypeName() const override { return "Foliage"; }
  const x3d::core::FieldTable &fields() const override {
    using namespace x3d::core;
    static const FieldTable table{
        {"transmission", X3DFieldType::SFFloat, AccessType::InitializeOnly, "",
         [](const sdk::X3DNode &n) -> std::any {
           return dynamic_cast<const Foliage &>(n).transmission;
         },
         [](sdk::X3DNode &n, const std::any &v) {
           dynamic_cast<Foliage &>(n).transmission = std::any_cast<float>(v);
         },
         nullptr, nullptr}};
    return table;
  }
};

int main() {
  const std::string plot = R"(<X3D profile="Full" version="4.0"><Scene>
    <ExternProtoDeclare name="Leaf" url='"urn:forest:layer:1"'>
      <field name="transmission" type="SFFloat" accessType="initializeOnly"/>
    </ExternProtoDeclare>
    <ProtoInstance name="Leaf" DEF="Crown"><fieldValue name="transmission" value=".25"/></ProtoInstance>
    <ProtoInstance name="Leaf" DEF="Shrubs"><fieldValue name="transmission" value=".4"/></ProtoInstance>
  </Scene></X3D>)";
  ext::ExtensionRegistry layers;
  layers.add({.urn = "urn:forest:layer:1", .name = "Foliage", .factory = [] {
                return std::make_shared<Foliage>();
              }});
  int escaped = 0;
  sdk::AssetResolver load = [&](const std::string &url, sdk::AssetKind kind) {
    if (url == "plot.x3d" && kind == sdk::AssetKind::Inline)
      return sdk::AssetResult::makeReady({plot.begin(), plot.end()});
    ++escaped;
    return sdk::AssetResult::makeFailed();
  };
  auto sample = [&](x3d::codec::ProtoResolverDecorator decorate) {
    auto policy =
        x3d::codec::assetResolversFrom(load, sdk::Encoding::XML, decorate);
    auto site = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
        <Inline DEF="Plot" url='"plot.x3d"'/>
      </Scene></X3D>)",
                                   sdk::Encoding::XML, "",
                                   ext::install(layers, policy.proto),
                                   policy.inlineScene);
    const auto &plots = site.scene.expandedInlineScenes;
    if (plots.size() != 1)
      return -1.f;
    float lux = 16000;
    for (auto name : {"Crown", "Shrubs"}) {
      const auto leaf = std::dynamic_pointer_cast<Foliage>(
          plots.begin()->second->resolve(name));
      if (!leaf)
        return -1.f;
      lux *= leaf->transmission;
    }
    return lux;
  };
  if (sample({}) >= 0 || escaped == 0)
    return 1;
  const int misses = escaped;
  const float lux = sample(ext::decorateProtoResolver(layers));
  std::cout << "Undecorated URN lookups " << misses << ", ground illuminance "
            << lux << " lx\n";
  return !(std::abs(lux - 1600) < .01f && escaped == misses);
}
