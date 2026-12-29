#include "doctest/doctest.h"
// Source lines and wording of reader, PROTO, Inline, ROUTE and validation messages.

#include "Validate.hpp"
#include "X3DDocument.hpp"
#include "X3DParse.hpp"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace message_lines_test {

using x3d::codec::Encoding;
using x3d::codec::parseDocument;
using x3d::runtime::ReaderWarning;
using x3d::runtime::X3DDocument;

const std::string kXml = "<X3D profile='Immersive' version='4.0'><Scene>\n";
const std::string kXmlEnd = "\n</Scene></X3D>";
const std::string kClassic = "#X3D V4.0 utf8\nPROFILE Immersive\n";

static X3DDocument readXml(const std::string &body) { return parseDocument(kXml + body + kXmlEnd, Encoding::XML); }

static std::string joined(const std::vector<std::string> &lines) {
  std::string out;
  for (const auto &line : lines) out += line + "\n";
  return out;
}

static std::string readerMessages(const X3DDocument &doc) {
  std::vector<std::string> out;
  for (const ReaderWarning &w : doc.readerWarnings) out.push_back(w.detail);
  return joined(out);
}

static std::string validation(const X3DDocument &doc) {
  std::vector<std::string> out;
  for (const auto &d : x3d::runtime::validate(doc).diagnostics) out.push_back(d.message);
  return joined(out);
}


TEST_CASE("message lines: every encoding locates a discarded field and a bad value") {
  const std::string classic = kClassic + "Transform {\n  bogus 1\n  translation 1 2 x\n}\n";
  const std::string json = "{\"X3D\":{\"@profile\":\"Immersive\",\"@version\":\"4.0\",\"Scene\":{\"-children\":[\n"
                           "{\"Transform\":{\n\"@bogus\":1,\n\"@translation\":[1,2]}}]}}}";
  struct Case {
    X3DDocument doc;
    std::uint32_t fieldLine;
  };
  Case cases[] = {
      {readXml("<Transform\n  bogus='1' translation='1 2'/>"), 2},
      {parseDocument(classic, Encoding::ClassicVRML), 4},
      {parseDocument(json, Encoding::JSON), 2},
  };
  for (const Case &c : cases) {
    const auto &warnings = c.doc.readerWarnings;
    const auto field = std::find_if(warnings.begin(), warnings.end(), [](const ReaderWarning &w) {
      return w.kind == ReaderWarning::Kind::UnknownField;
    });
    REQUIRE(field != warnings.end());
    CHECK(field->line == c.fieldLine);
    CHECK(field->detail.ends_with("(line " + std::to_string(c.fieldLine) + ")"));
    CHECK(field->detail.find("bogus") != std::string::npos);
    REQUIRE(c.doc.scene.rootNodes.size() == 1);
    CHECK(c.doc.scene.rootNodes[0]->sourceLine() != 0);
  }
}

TEST_CASE("message lines: an unknown USE is reported in every encoding") {
  const X3DDocument docs[] = {
      readXml("<Group>\n<Shape USE='Nope'/></Group>"),
      parseDocument(kClassic + "Group { children\n USE Nope }\n", Encoding::ClassicVRML),
      parseDocument("{\"X3D\":{\"@version\":\"4.0\",\"@profile\":\"Immersive\",\"Scene\":{\"-children\":[\n"
                    "{\"Group\":{\"-children\":[\n{\"Shape\":{\"@USE\":\"Nope\"}}]}}]}}}",
                    Encoding::JSON),
  };
  for (const auto &doc : docs) {
    const std::string messages = readerMessages(doc);
    CAPTURE(messages);
    CHECK(messages.find("USE 'Nope' names no earlier node") != std::string::npos);
    CHECK(messages.find("(line ") != std::string::npos);
  }
}

TEST_CASE("message lines: tokens and defaults the readers replace are reported") {
  const auto doc = readXml("<Fog fogType='FOO'/>\n"
                       "<ProtoDeclare name='P'><ProtoInterface>\n"
                       "<field name='r' type='SFFloat' accessType='inputOutput' value='x'/>\n"
                       "<field name='q' type='SFFlot' accessType='inputOutput'/>\n"
                       "</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>\n"
                       "<ProtoInstance name='P'>\n<fieldValue name='zz' value='1'/></ProtoInstance>");
  const std::string messages = readerMessages(doc);
  CAPTURE(messages);
  CHECK(messages.find("not one of LINEAR, EXPONENTIAL; the default is kept (line 2)") != std::string::npos);
  CHECK(messages.find("'x' is not a number; the default of its type is used (line 4)") != std::string::npos);
  CHECK(messages.find("unknown type 'SFFlot', read as SFString (line 5)") != std::string::npos);
  REQUIRE(doc.protoWarnings.size() == 1);
  CHECK(doc.protoWarnings[0].detail.find("no field 'zz'") != std::string::npos);
  CHECK(doc.protoWarnings[0].line != 0);
}

TEST_CASE("message lines: a correct PROTO scene has no messages") {
  const auto doc = readXml("<ProtoDeclare name='P'><ProtoInterface>\n"
                       "<field name='r' type='SFFloat' accessType='inputOutput' value='1.5'/>\n"
                       "<field name='kids' type='MFNode' accessType='inputOutput'/>\n"
                       "</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>\n"
                       "<ProtoInstance name='P'><fieldValue name='r' value='2'/>\n"
                       "<MetadataString containerField='metadata' name='m'/></ProtoInstance>");
  CHECK(readerMessages(doc) == "");
  CHECK(doc.protoWarnings.empty());
}

TEST_CASE("message lines: validation names the DEF, the line and the counts") {
  const std::string messages =
      validation(readXml("<Shape><Sphere DEF='Ball' radius='0'/></Shape>\n"
                     "<PositionInterpolator DEF='Move' key='0 1' keyValue='0 0 0'/>\n"
                     "<TimeSensor DEF='T'/><Group DEF='G'/>\n"
                     "<ROUTE fromNode='T' fromField='fraction_changed' toNode='Q' toField='x'/>\n"
                     "<ROUTE fromNode='T' fromField='fraction_changed'/>"));
  CAPTURE(messages);
  CHECK(messages.find("Sphere.radius: radius is 0, must be greater than 0 (DEF 'Ball', line 2)") !=
        std::string::npos);
  CHECK(messages.find("got 2 keys and 1 value (DEF 'Move', line 3)") != std::string::npos);
  CHECK(messages.find("no node is DEF'd as 'Q' (line 5)") != std::string::npos);
  CHECK(messages.find("toNode is missing (line 6)") != std::string::npos);

  const auto doc = readXml("<Sphere DEF='1b' radius='0'/>\n<Spher/>\n<ProtoInstance name='None'/>\n"
                           "<ProtoDeclare name='Idle'><ProtoBody><Group/></ProtoBody></ProtoDeclare>\n"
                           "<ROUTE fromNode='A' fromField='x' toNode='1b' toField='x'/>\n"
                           "<WorldInfo title='a (line 90)' info='(DEF &apos;b&apos;)'/>");
  std::vector<std::uint32_t> lines;
  for (const auto &d : x3d::runtime::validate(doc).diagnostics) {
    CAPTURE(d.message);
    CHECK(d.message.find("line " + std::to_string(d.line)) != std::string::npos);
    lines.push_back(d.line);
  }
  for (const std::uint32_t line : {2u, 3u, 4u, 5u, 6u}) CHECK(std::ranges::count(lines, line) > 0);
}

TEST_CASE("message lines: a file keeps its lines and an included file lends none") {
  const auto dir = std::filesystem::temp_directory_path() / "x3d_message_lines_test";
  std::filesystem::create_directories(dir);
  std::ofstream(dir / "part.x3d") << kXml << "\n\n\n<Group DEF='Far'/>" << kXmlEnd;
  std::ofstream(dir / "main.x3d") << kXml << "<Group/>\n<Inline url='\"part.x3d\"'/>" << kXmlEnd;
  const auto doc = x3d::codec::parseFile((dir / "main.x3d").string());
  std::filesystem::remove_all(dir);
  REQUIRE(doc.scene.rootNodes.size() == 2);
  CHECK(doc.scene.rootNodes[0]->sourceLine() == 2);
  CHECK(doc.scene.rootNodes[1]->sourceLine() == 3);
  REQUIRE(doc.scene.expandedInlineScenes.size() == 1);
  for (const auto &node : doc.scene.expandedInlineScenes.begin()->second->rootNodes) CHECK(node->sourceLine() == 0);
}

TEST_CASE("message lines: an included document lends no line to the including one") {
  const x3d::runtime::InlineResolver inlined = [](const auto &...) {
    return std::make_shared<x3d::runtime::Scene>(parseDocument("<X3D version='4.0' profile='Immersive'><Scene>\n\n\n\n\n"
                         "<Shape><Sphere DEF='Far' radius='-1'/></Shape></Scene></X3D>",
                         Encoding::XML)
        .scene);
  };
  const auto doc = parseDocument(kXml + "<Inline DEF='I' url='\"a.x3d\"'/>" + kXmlEnd, Encoding::XML, "",
                                 x3d::codec::noopProtoResolver, inlined);
  CHECK(validation(doc).find("line 6") == std::string::npos);
  for (const auto &d : x3d::runtime::validate(doc).diagnostics) CHECK(d.line != 6);
}

TEST_CASE("message lines: syntax errors that stop a read give line and column") {
  CHECK_THROWS_WITH_AS(parseDocument(kClassic + "Text {\n string \"abc\n}\n", Encoding::ClassicVRML),
                       doctest::Contains("unterminated string opened at line 4, column 9"), std::runtime_error);
  CHECK_THROWS_WITH_AS(parseDocument("{\"X3D\":{\n\"Scene\":{,}}}", Encoding::JSON),
                       doctest::Contains("at line 2, column "), std::runtime_error);
}

TEST_CASE("message lines: a read that stops has its line as a number") {
  const auto stopped = [](const std::string &text, Encoding encoding) -> std::uint32_t {
    try {
      parseDocument(text, encoding);
    } catch (const x3d::ParseError &e) {
      CHECK(std::string(e.what()).find("line " + std::to_string(e.line())) != std::string::npos);
      return e.line();
    }
    return 0;
  };
  CHECK(stopped(kXml + "<Group>\n</Shape>" + kXmlEnd, Encoding::XML) == 3);
  CHECK(stopped(kClassic + "Text {\n string \"abc\n}\n", Encoding::ClassicVRML) == 4);
  CHECK(stopped(kClassic + "Group {\n children [\n", Encoding::ClassicVRML) == 5);
  CHECK(stopped("{\"X3D\":{\n\"Scene\":{,}}}", Encoding::JSON) == 2);
  const auto loaded = x3d::codec::loadDocument(kXml + "<Group>", Encoding::XML);
  CHECK(loaded.status == x3d::codec::LoadResult::Status::ParseError);
  CHECK(loaded.line == 2);
}

TEST_CASE("message lines: a recovered XML quote is a reader warning") {
  const auto doc = parseDocument("<X3D version='4.0' profile='Immersive'><head>\n"
                                 "<meta name='title' content='it's here'/></head><Scene/></X3D>",
                                 Encoding::XML);
  REQUIRE(doc.readerWarnings.size() == 1);
  CHECK(doc.readerWarnings[0].kind == ReaderWarning::Kind::Syntax);
  CHECK(doc.readerWarnings[0].line == 2);
}

} // namespace message_lines_test
