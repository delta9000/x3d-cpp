// Compares the exact text every writer produces for the scenes in
// data/writer_text/ with the files next to them. `statements.x3d` holds every
// statement kind, `values.x3d` a value of every field type; both are laid out
// the way XmlWriter writes them.

#include "doctest/doctest.h"

#include "CanonicalXmlWriter.hpp"
#include "JsonWriter.hpp"
#include "UrlLists.hpp"
#include "Vrml97Writer.hpp"
#include "VrmlWriter.hpp"
#include "X3DCodecs.hpp"
#include "X3DDocument.hpp"
#include "X3DParse.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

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

TEST_CASE("Writers ask mapUrl for every entry of every url list") {
  const auto doc = codec::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <ExternProtoDeclare name="Tree" url='"trees.x3d#Tree"'/>
    <ProtoDeclare name="Sign"><ProtoInterface>
      <field name="pictures" type="MFString" accessType="initializeOnly" value='"default.png"'/>
      <field name="words" type="MFString" accessType="initializeOnly" value='"one"'/>
    </ProtoInterface><ProtoBody><Shape><Appearance>
      <ImageTexture><IS><connect nodeField="url" protoField="pictures"/></IS></ImageTexture>
    </Appearance>
    <Text><IS><connect nodeField="string" protoField="words"/></IS></Text>
    </Shape></ProtoBody></ProtoDeclare>
    <ProtoDeclare name="Post"><ProtoInterface>
      <field name="faces" type="MFString" accessType="initializeOnly" value='"none.png"'/>
    </ProtoInterface><ProtoBody><ProtoInstance name="Sign">
      <IS><connect nodeField="pictures" protoField="faces"/></IS>
    </ProtoInstance></ProtoBody></ProtoDeclare>
    <ProtoInstance name="Sign"><fieldValue name="pictures" value='"sign.png"'/>
      <fieldValue name="words" value='"two"'/></ProtoInstance>
    <ProtoInstance name="Post"><fieldValue name="faces" value='"face.png"'/></ProtoInstance>
    <Background frontUrl='"a.png" "b.png"'/>
    <Anchor description="url" url='"#Top"'/>
    <Script url='"run.js"'><field name="dataUrl" type="MFString" accessType="initializeOnly"
      value='"data.txt"'/><field name="other" type="MFString" accessType="initializeOnly"
      value='"three"'/></Script>
  </Scene></X3D>)", codec::Encoding::XML);
  REQUIRE(keptEverything(doc));

  std::vector<std::string> asked;
  codec::WriterOptions options;
  options.mapUrl = [&asked](const std::string &url) -> std::optional<std::string> {
    asked.push_back(url);
    if (url.starts_with('#')) return std::nullopt;
    return "moved/" + url;
  };
  const auto moved = codec::XmlWriter(options).writeDocument(doc);
  const std::vector<std::string> urls = {"#Top",     "a.png",    "b.png",  "data.txt", "default.png",
                                         "face.png", "none.png", "run.js", "sign.png", "trees.x3d#Tree"};
  for (const auto &url : urls)
    CHECK_MESSAGE((moved.find("moved/" + url) != std::string::npos) == !url.starts_with('#'), url);
  const auto askedOnce = [&] {
    std::sort(asked.begin(), asked.end());
    CHECK(asked == urls);
    asked.clear();
  };
  askedOnce();

  const auto same = [&](const std::string &text, codec::Encoding encoding) {
    askedOnce();
    CHECK(codec::XmlWriter().writeDocument(codec::parseDocument(text, encoding)) == moved);
  };
  same(codec::VrmlWriter(options).writeDocument(doc), codec::Encoding::ClassicVRML);
  same(codec::JsonWriter(options).writeDocument(doc), codec::Encoding::JSON);
}

TEST_CASE("The url lists that a document loads from leave out an Anchor's") {
  const auto doc = codec::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <ExternProtoDeclare name="Tree" url='"trees.x3d#Tree"'/>
    <ProtoDeclare name="Door"><ProtoInterface>
      <field name="url" type="MFString" accessType="initializeOnly" value='"none.x3d"'/>
      <field name="sign" type="MFString" accessType="initializeOnly" value='"plain.png"'/>
      <field name="both" type="MFString" accessType="initializeOnly" value='"both.x3d"'/>
    </ProtoInterface><ProtoBody><Group>
      <Anchor><IS><connect nodeField="url" protoField="url"/></IS></Anchor>
      <Anchor><IS><connect nodeField="url" protoField="both"/></IS></Anchor>
      <Inline load="false"><IS><connect nodeField="url" protoField="both"/></IS></Inline>
      <Shape><Appearance><ImageTexture><IS><connect nodeField="url" protoField="sign"/></IS></ImageTexture>
      </Appearance></Shape></Group></ProtoBody></ProtoDeclare>
    <ProtoInstance name="Door"><fieldValue name="url" value='"next.x3d"'/>
      <fieldValue name="sign" value='"exit.png" "http://a.b/exit.png"'/></ProtoInstance>
    <Anchor url='"far.x3d"'><Inline load="false" url='"mill.x3d" "http://a.b/mill.x3d"'/></Anchor>
    <Inline/>
  </Scene></X3D>)", codec::Encoding::XML);
  REQUIRE(keptEverything(doc));
  auto lists = codec::resourceUrls(doc);
  std::sort(lists.begin(), lists.end());
  CHECK(lists == std::vector<std::vector<std::string>>{{"both.x3d"},
                                                       {"exit.png", "http://a.b/exit.png"},
                                                       {"mill.x3d", "http://a.b/mill.x3d"},
                                                       {"plain.png"},
                                                       {"trees.x3d#Tree"}});
}
