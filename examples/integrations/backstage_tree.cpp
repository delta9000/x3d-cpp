// Make a hanging list from the attachments that the rigger can edit.
// Each line set also has a permanent bar supplied by the theatre.
#include "x3d/session.hpp"

#include <exception>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

namespace {
constexpr auto plot = R"(<X3D profile="Full" version="4.0"><Scene>
  <ProtoDeclare name="FlyLine">
    <ProtoInterface>
      <field name="hang" type="SFVec3f" accessType="initializeOnly" value="0 5 0"/>
      <field name="payload" type="MFNode" accessType="inputOutput"/>
    </ProtoInterface>
    <ProtoBody>
      <Transform>
        <IS><connect nodeField="translation" protoField="hang"/></IS>
        <Shape><Box size="8 0.1 0.1"/></Shape>
        <Group><IS><connect nodeField="children" protoField="payload"/></IS></Group>
      </Transform>
    </ProtoBody>
  </ProtoDeclare>
  <ProtoInstance name="FlyLine" DEF="Apron">
    <fieldValue name="payload">
      <Shape DEF="Drape"><Box size="7 1 0.02"/></Shape>
      <Shape DEF="Crest"><Sphere radius="0.4"/></Shape>
    </fieldValue>
  </ProtoInstance>
  <ProtoInstance name="FlyLine" DEF="Rear">
    <fieldValue name="hang" value="0 5 -6"/>
    <fieldValue name="payload"><Shape USE="Drape"/></fieldValue>
  </ProtoInstance>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(plot, sdk::Encoding::XML));
  session->tick(0);
  const auto &defs = session->scene().defs;
  // A two-row display runs out of space halfway through the first line set.
  const auto view = session->outline({defs.at("Apron").get()}, 2);
  if (!view.truncated || view.rows.size() != 2 ||
      view.rows.front().protoName != "FlyLine" ||
      view.rows.back().field != "children" ||
      view.rows.back().node->nodeTypeName() != "Shape")
    throw std::runtime_error("expected the first line set and its bar");

  const std::map<std::string, int> mass{{"Drape", 18}, {"Crest", 7}};
  std::map<std::string, int> loads;
  std::string cursor, line;
  int pages = 0;
  auto authored = session->authored();
  do {
    int room = 2;
    ++pages;
    cursor =
        authored.tree(nullptr, 1, cursor, [&](const sdk::SceneTreeRow &row) {
          // The cursor resumes at the rejected row. Leave it for the next page.
          if (!room)
            return false;
          --room;
          if (row.depth == 0) {
            line = row.node->getDEF();
          } else {
            if (row.field != "payload")
              throw std::runtime_error("unexpected attachment field");
            const auto &name = row.node->getDEF();
            loads[line] += mass.at(name);
            std::cout << line << " hook " << row.index + 1 << "  " << name
                      << "  " << mass.at(name) << " kg\n";
          }
          return true;
        });
  } while (!cursor.empty());

  if (pages != 3 || loads.size() != 2 || loads.at("Apron") != 25 ||
      loads.at("Rear") != 18 ||
      authored.placeOf(defs.at("Drape")).slots.size() != 2)
    throw std::runtime_error("hanging list disagrees with the rigging plan");
  std::cout << pages << " pages  Apron " << loads.at("Apron") << " kg  Rear "
            << loads.at("Rear") << " kg\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Hanging list failed: " << error.what() << '\n';
  return 1;
}
