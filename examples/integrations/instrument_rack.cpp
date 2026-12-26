// A test lab revises one electronic module and exports only that order.
// The authored PROTO carries a size in rack units. One unit is 44.45 mm.
#include "x3d/authoring.hpp"
#include "x3d/nodes/ProtoInstance.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace {
constexpr auto orders = R"(<X3D profile="Full" version="4.0"><Scene>
  <ProtoDeclare name="RackUnit">
    <ProtoInterface>
      <field name="units" accessType="inputOutput" type="SFVec3f" value="1 1 1"/>
    </ProtoInterface>
    <ProtoBody>
      <Transform><IS><connect nodeField="scale" protoField="units"/></IS>
        <Shape><Box size=".4826 .04445 .4"/></Shape>
      </Transform>
    </ProtoBody>
  </ProtoDeclare>
  <ProtoInstance DEF="Meter" name="RackUnit"/>
  <ProtoInstance DEF="Scope" name="RackUnit">
    <fieldValue name="units" value="1 2 1"/>
  </ProtoInstance>
</Scene></X3D>)";

double measure(sdk::RuntimeSession &s, int count) {
  auto frame = s.fullSnapshot();
  if (frame.truncated || static_cast<int>(frame.added.size()) != count)
    throw std::runtime_error("missing rack position");
  auto &feed = s.extractor();
  double height = 0;
  for (auto id : frame.added)
    height +=
        feed.localBounds(id).transformed(feed.item(id).worldTransform).size().y;
  return height * 1000;
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(orders, sdk::Encoding::XML));
  session->tick(0);
  // The inventory label can be missing. Test the supplier's suggested
  // fallback separately from an ordinary name, then use a known DEF.
  x3d::authoring::NameAllocator names;
  const auto ordinary = names.make("Scope A", "Part");
  const auto missing = names.make("", "Scope A");
  if (!x3d::authoring::isValidDefName(ordinary))
    throw std::runtime_error("could not allocate a valid product name");
  std::cout << "Normal label [" << ordinary << "], fallback [" << missing
            << "], fallback valid " << x3d::authoring::isValidDefName(missing)
            << '\n';
  x3d::nodes::ProtoInstance ticket;
  ticket.setName(std::string("RackUnit"));
  ticket.setDEF(names.make("", "Scope"));
  const auto part = session->scene().defs.at(ticket.getDEF());
  // instanceAtPlacement tracks placeholders. Expansion replaces the root.
  const auto &source = session->scene().expandedSources.at(part.get());
  if (session->scene().instanceAtPlacement(part.get()) ||
      source.name != ticket.getName() || part->nodeTypeName() != "Transform" ||
      dynamic_cast<x3d::nodes::ProtoInstance *>(part.get()))
    throw std::runtime_error("cannot match order to placement");

  const double before = measure(*session, 2);
  if (session->context().writeField(part.get(), "units",
                                    x3d::core::SFVec3f{1, 3, 1}) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not change module size");
  session->tick(1);
  const double after = measure(*session, 2);
  std::vector<std::string> omitted;
  const auto selected = session->writeScene(sdk::Encoding::XML, part, &omitted);
  auto purchase = sdk::RuntimeSession::create(
      sdk::parseDocument(selected, sdk::Encoding::XML));
  purchase->tick(0);
  const double shipped = measure(*purchase, 1);
  if (!omitted.empty() || purchase->scene().resolve("Meter") ||
      !purchase->scene().resolve("Scope") ||
      purchase->scene().protoDeclarations.size() != 1 ||
      !(std::abs(before - 133.35) < .001 && std::abs(after - 177.8) < .001 &&
        std::abs(shipped - 133.35) < .001))
    throw std::runtime_error("shipment differs from revised order");
  std::cout << ticket.nodeTypeName() << " ticket for " << ticket.getName()
            << " resolved to " << part->nodeTypeName() << "\nRack " << before
            << " to " << after << " mm, scope alone " << shipped << " mm\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
