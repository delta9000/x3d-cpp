// Compares the exact text every writer produces for the scenes in
// data/writer_text/ with the files next to them. `statements.x3d` holds every
// statement kind, `values.x3d` a value of every field type; both are laid out
// the way XmlWriter writes them.

#include "doctest/doctest.h"

#include "CanonicalXmlWriter.hpp"
#include "JsonWriter.hpp"
#include "Vrml97Writer.hpp"
#include "VrmlWriter.hpp"
#include "X3DCodecs.hpp"
#include "X3DDocument.hpp"
#include "X3DParse.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>

using namespace x3d;

namespace {

std::string readFile(const std::string &name) {
  std::ifstream in(std::string(X3D_WRITER_TEXT_DIR) + "/" + name, std::ios::binary);
  REQUIRE_MESSAGE(in, "cannot open " << name);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void checkText(const std::string &name, const std::string &actual) {
  const std::string expected = readFile(name);
  const auto diff = std::mismatch(actual.begin(), actual.end(), expected.begin(), expected.end());
  const auto line = 1 + std::count(actual.begin(), diff.first, '\n');
  const bool same = actual == expected;
  CHECK_MESSAGE(same, name << " first differs at line " << line << "; the writer gives\n"
                           << actual);
}

bool keptEverything(const runtime::X3DDocument &doc) {
  return std::all_of(doc.readerWarnings.begin(), doc.readerWarnings.end(),
                     [](const auto &warning) { return warning.preserved; });
}

void checkScene(const std::string &name) {
  CAPTURE(name);
  const std::string xml = readFile(name + ".x3d");
  const auto doc = codec::parseDocument(xml, codec::Encoding::XML);
  CHECK(keptEverything(doc));

  checkText(name + ".x3d", codec::XmlWriter().writeDocument(doc));
  checkText(name + ".x3dv", codec::VrmlWriter().writeDocument(doc));
  checkText(name + ".json", codec::JsonWriter().writeDocument(doc));
  checkText(name + ".canonical.xml", codec::CanonicalXmlWriter().writeDocument(doc));

  codec::Vrml97Writer vrml97;
  checkText(name + ".wrl", vrml97.writeDocument(doc));
  std::string omitted;
  for (const auto &warning : vrml97.warnings()) omitted += warning.message + '\n';
  checkText(name + ".wrl-omitted.txt", omitted);

  // JSON keeps everything the XML encoding does.
  const auto fromJson = codec::parseDocument(readFile(name + ".json"), codec::Encoding::JSON);
  CHECK(keptEverything(fromJson));
  CHECK(codec::XmlWriter().writeDocument(fromJson) == xml);
}

} // namespace

TEST_CASE("writer text: every statement") { checkScene("statements"); }

TEST_CASE("writer text: every field type") { checkScene("values"); }
