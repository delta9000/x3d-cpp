#include "Vrml97Reader.hpp"

#include "Vrml97Dialect.hpp"

#include <stdexcept>

namespace x3d::codec {

Encoding Vrml97Reader::encoding() const { return Encoding::VRML97; }

runtime::X3DDocument Vrml97Reader::readDocument(const std::string &text) {
  warnings_.clear();
  runtime::X3DDocument doc = ClassicVrmlReader::readDocument(text);
  if (strict_ && !warnings_.empty())
    throw std::runtime_error("Vrml97Reader (strict): " + warnings_.front());
  return doc;
}

void Vrml97Reader::setStrict(bool strict) { strict_ = strict; }

bool Vrml97Reader::strict() const { return strict_; }

const std::vector<std::string> &Vrml97Reader::warnings() const {
  return warnings_;
}

std::string Vrml97Reader::mapFieldName(const std::string &nodeType,
                                       const std::string &token) const {
  return usesVrml97Dialect() ? vrml97::mapFieldName(nodeType, token) : token;
}

void Vrml97Reader::warn(const std::string &message) {
  warnings_.push_back(message);
}

void Vrml97Reader::onHeaderLine(const std::vector<std::string> &parts,
                                runtime::X3DDocument &doc) {
  warnings_.clear(); // a text with a USE before its DEF is read twice
  if (parts.empty() || parts[0].empty() || parts[0][0] != '#') {
    note(runtime::ReaderWarning::Kind::Syntax, "missing VRML header line; assuming VRML97 (#VRML V2.0 utf8)",
         true);
    doc.profile = runtime::Profile::Immersive;
    doc.version = "3.0";
    return;
  }

  const std::string &magic = parts[0]; // e.g. "#VRML" or "#X3D"
  const std::string version = parts.size() >= 2 ? parts[1] : std::string();
  const std::string charset = parts.size() >= 3 ? parts[2] : std::string();

  if (magic == "#X3D") {
    // parseHeaderLine already set the X3D version.
    return;
  }

  if (magic != "#VRML") {
    note(runtime::ReaderWarning::Kind::Syntax, "unrecognized header '" + magic + "'; assuming VRML97",
         true);
    doc.profile = runtime::Profile::Immersive;
    doc.version = "3.0";
    return;
  }

  // #VRML — inspect the version.
  if (version == "V1.0" || version == "v1.0")
    throw std::runtime_error(
        "VRML 1.0 not supported (this reader handles VRML97 / V2.0)");

  if (version != "V2.0" && version != "v2.0")
    note(runtime::ReaderWarning::Kind::Syntax, "unexpected VRML version '" + version + "'; parsing as VRML97",
         true);

  if (!charset.empty() && charset != "utf8" && charset != "UTF8" &&
      charset != "utf-8" && charset != "UTF-8")
    note(runtime::ReaderWarning::Kind::Syntax, "non-utf8 charset '" + charset + "'; parsing as UTF-8",
         true);

  // VRML97 has no profile/component concept; it maps to the X3D Immersive
  // baseline.
  doc.profile = runtime::Profile::Immersive;
  doc.version = "3.0";
}

} // namespace x3d::codec
