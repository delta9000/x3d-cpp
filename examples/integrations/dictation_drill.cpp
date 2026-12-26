// Score first attempts and corrected attempts separately in a French spelling
// drill.
#include "x3d/sdk.hpp"
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;

int main() {
  auto lesson = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <StringSensor DEF="Answer" description="French dictation" deletionAllowed="false"/>
    <WorldInfo DEF="Slate"/>
    <ROUTE fromNode="Answer" fromField="finalText" toNode="Slate" toField="set_title"/>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &ctx = lesson->context();
  auto &keys = ctx.keys();
  const auto entry = lesson->scene().defs.at("Answer");
  const auto slate = lesson->scene().defs.at("Slate");
  auto letter = [&](const char *s) {
    keys.pushCharacter(s, true);
    keys.pushCharacter(s, false);
  };
  auto grade = [&](int round) {
    keys.pushTerminator();
    lesson->tick(round);
    const auto word = sdk::readField<std::string>(*slate, "title").value();
    std::cout << "Attempt " << round << " submitted " << word << " ("
              << word.size() << " UTF-8 bytes)\n";
    return word;
  };
  // The first answer stands, even after a backspace.
  letter("t");
  letter("h");
  letter("e");
  keys.pushDeletion();
  letter("é");
  if (grade(1) != "theé")
    return 1;
  if (ctx.postEvent(entry.get(), "set_deletionAllowed", true) !=
      sdk::FieldWriteResult::Ok)
    return 2;
  // A decomposed accent takes a separate deletion from its base.
  letter("t");
  letter("h");
  letter("e");
  letter("\xCC\x80");
  keys.pushDeletion();
  lesson->tick(1.5);
  const auto preview =
      sdk::readField<std::string>(*entry, "enteredText").value();
  if (preview != "the")
    return 3;
  keys.pushDeletion();
  letter("é");
  const auto corrected = grade(2);
  return corrected != "thé" || corrected.size() != 4;
}
