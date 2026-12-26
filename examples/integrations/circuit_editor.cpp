// Move a connector and redraw its L-shaped trace. Replay only accepted
// inspector edits against a fresh copy of the circuit diagram.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;

namespace {
constexpr auto circuit = R"(<X3D profile="Interchange" version="4.0"><Scene>
  <Shape DEF="Pad"><Sphere radius="0.001"/></Shape>
  <Transform DEF="J2" translation="0.02 0.01 0"><Shape USE="Pad"/></Transform>
  <Shape><LineSet vertexCount="3">
    <Coordinate DEF="Trace" point="0 0 0, 0.02 0 0, 0.02 0.01 0"/>
  </LineSet></Shape>
</Scene></X3D>)";

struct Edit {
  std::string part, field, text;
};

Edit apply(sdk::RuntimeSession &board, Edit edit) {
  auto *node = board.scene().defs.at(edit.part).get();
  const auto *field = sdk::findField(*node, edit.field);
  if (!field)
    throw std::runtime_error("unknown field " + edit.part + "." + edit.field);
  const auto parsed = sdk::parseFieldValue(field->type, edit.text);
  if (!parsed)
    throw std::invalid_argument(parsed.error);
  // A complete list of triples can still be too short for the LineSet.
  if (edit.part == "Trace" && parsed.value->floats().size() != 9)
    throw std::invalid_argument("trace needs two endpoints and one bend");
  if (board.context().writeField(node, edit.field, *parsed.value) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("write refused for " + edit.part + "." +
                             edit.field);
  const auto saved = sdk::readFieldValue(*node, *field);
  if (saved != parsed.value)
    throw std::runtime_error("edit did not stick");
  edit.text = sdk::formatFieldValue(*saved);
  return edit;
}

void measure(sdk::RuntimeSession &board, const char *stage, double expected) {
  const auto &parts = board.scene().defs;
  const auto pad =
      sdk::readField<x3d::core::SFVec3f>(*parts.at("J2"), "translation")
          .value();
  const auto p =
      sdk::readField<x3d::core::MFVec3f>(*parts.at("Trace"), "point").value();
  if (p.size() != 3 || p.front() != x3d::core::SFVec3f{} || p.back() != pad ||
      p[1] != x3d::core::SFVec3f{pad.x, 0, 0})
    throw std::runtime_error("disconnected trace or misplaced bend");
  const auto mm =
      1000 * (std::abs(p[1].x - p[0].x) + std::abs(p[2].y - p[1].y));
  std::cout << stage << " trace " << mm << " mm\n";
  if (!(std::abs(mm - expected) < 0.001))
    throw std::runtime_error("unexpected trace length");
}
} // namespace

int main() try {
  // Probe validation separately so future diagnostics can improve without
  // breaking the editor. A LineSet needs enough points for its vertexCount.
  std::string shortLine = circuit;
  const std::string original = "0 0 0, 0.02 0 0, 0.02 0.01 0";
  shortLine.replace(shortLine.find(original), original.size(),
                    "0 0 0, 0.03 0 0");
  auto incomplete = sdk::parseDocument(shortLine, sdk::Encoding::XML);
  std::cout << "Two points for three vertices, validation diagnostics: "
            << sdk::validate(incomplete).diagnostics.size() << '\n';

  const auto open = [] {
    return sdk::RuntimeSession::create(
        sdk::parseDocument(circuit, sdk::Encoding::XML));
  };
  auto board = open();
  std::vector<Edit> log;
  for (const auto *bad : {"0 0 0, 0.03 0", "0 0 0, 0.03 0 0"}) {
    try {
      log.push_back(apply(*board, {"Trace", "point", bad}));
      throw std::runtime_error("accepted an incomplete trace");
    } catch (const std::invalid_argument &error) {
      std::cout << "Refused " << bad << " (" << error.what() << ")\n";
    }
    measure(*board, "Unchanged", 30);
  }
  log.push_back(apply(*board, {"J2", "translation", "0.030 0.040 0"}));
  log.push_back(
      apply(*board, {"Trace", "point", "0 0 0, 0.03 0 0, 0.03 0.04 0"}));
  measure(*board, "Revised", 70);

  auto copy = open();
  for (const auto &edit : log) {
    std::cout << edit.part << '.' << edit.field << " = " << edit.text << '\n';
    apply(*copy, edit);
  }
  measure(*copy, "Replayed", 70);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Circuit editor: " << error.what() << '\n';
  return 1;
}
