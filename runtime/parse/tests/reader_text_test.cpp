// Reads the cases in data/reader_text/ and compares the scene, the warnings and
// the errors with the expected text there.
//
// A case file is a sequence of
//   === name          the input follows, up to the next marker line
//   --- header        X3DDocument::fileHeaderError, when there is one
//   --- warnings      one line per reader warning (left out when there are none)
//   --- prototypes    one line per prototype warning, likewise
//   --- scene         the document as XmlWriter writes it, without the XML declaration
//   --- error         in place of the others when the reader throws
// A failing case prints the block the reader's result would need.

#include "doctest/doctest.h"

#include "X3DCodecs.hpp"
#include "X3DDocument.hpp"
#include "X3DParse.hpp"

#include <exception>
#include <fstream>
#include <string>
#include <vector>

using namespace x3d;
using runtime::ReaderWarning;

namespace {

struct Case {
  std::string name;
  std::string input;
  std::string expected; // the sections after the input, markers included
};

std::vector<Case> readCases(const std::string &file) {
  std::ifstream in(std::string(X3D_READER_TEXT_DIR) + "/" + file, std::ios::binary);
  REQUIRE_MESSAGE(in, "cannot open " << file);
  std::vector<Case> cases;
  bool inInput = false;
  for (std::string line; std::getline(in, line);) {
    if (line.rfind("=== ", 0) == 0) {
      cases.push_back({line.substr(4), {}, {}});
      inInput = true;
      continue;
    }
    REQUIRE_FALSE(cases.empty());
    if (line.rfind("--- ", 0) == 0) inInput = false;
    if (inInput) {
      if (!cases.back().input.empty()) cases.back().input += '\n';
      cases.back().input += line;
    } else {
      cases.back().expected += line + '\n';
    }
  }
  return cases;
}

std::string kindName(ReaderWarning::Kind kind) {
  switch (kind) {
  case ReaderWarning::Kind::UnknownNode: return "UnknownNode";
  case ReaderWarning::Kind::ProfileCoerced: return "ProfileCoerced";
  case ReaderWarning::Kind::Value: return "Value";
  case ReaderWarning::Kind::CyclicUse: return "CyclicUse";
  case ReaderWarning::Kind::Version: return "Version";
  case ReaderWarning::Kind::UnknownField: return "UnknownField";
  case ReaderWarning::Kind::Syntax: return "Syntax";
  case ReaderWarning::Kind::NameConflict: return "NameConflict";
  }
  return "?";
}

std::string resultOf(const std::string &input, codec::Encoding encoding) {
  runtime::X3DDocument doc;
  try {
    doc = codec::parseDocument(input, encoding, "", codec::noopProtoResolver);
  } catch (const std::exception &e) {
    return std::string("--- error\n") + e.what() + '\n';
  }
  std::string out;
  if (!doc.fileHeaderError.empty()) out = "--- header\n" + doc.fileHeaderError + '\n';
  if (!doc.readerWarnings.empty()) out += "--- warnings\n";
  for (const ReaderWarning &w : doc.readerWarnings)
    out += kindName(w.kind) + (w.preserved ? " (kept): " : ": ") + w.detail + '\n';
  if (!doc.protoWarnings.empty()) out += "--- prototypes\n";
  for (const auto &w : doc.protoWarnings) out += w.instanceName + ": " + w.detail + '\n';
  const std::string xml = codec::XmlWriter().writeDocument(doc);
  return out + "--- scene\n" + xml.substr(xml.find('\n') + 1);
}

void checkCases(const std::string &file, codec::Encoding encoding) {
  for (const Case &c : readCases(file)) {
    const std::string actual = resultOf(c.input, encoding);
    const bool same = actual == c.expected;
    CHECK_MESSAGE(same, file << " case '" << c.name << "' now reads as\n" << actual);
  }
}

} // namespace

TEST_CASE("XML reader text cases") { checkCases("xml.txt", codec::Encoding::XML); }

TEST_CASE("ClassicVRML reader text cases") {
  checkCases("classic.txt", codec::Encoding::ClassicVRML);
}

TEST_CASE("VRML97 reader text cases") { checkCases("vrml97.txt", codec::Encoding::VRML97); }

TEST_CASE("JSON reader text cases") { checkCases("json.txt", codec::Encoding::JSON); }
