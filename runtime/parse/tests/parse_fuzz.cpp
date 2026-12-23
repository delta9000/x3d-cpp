// Feed arbitrary bytes to encoding detection and each reader, then save what was
// read in every encoding and read that back. Malformed-input exceptions are
// expected from the first read, and a writer may refuse a scene; a saved scene
// its own reader refuses is a failure, as are crashes and sanitizer reports.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include "x3d/sdk.hpp"

namespace {

using x3d::sdk::Encoding;
using Document = x3d::runtime::X3DDocument;

// Small limits keep one input fast; no Inline or EXTERNPROTO file is opened.
Document parse(const std::string &text, Encoding encoding) {
  x3d::codec::ParseLimits limits;
  limits.maxNodes = 20'000;
  limits.maxProtoInstances = 5'000;
  limits.maxFieldElements = 1u << 20;
  limits.maxClonedFieldBytes = 16u << 20;
  return x3d::sdk::parseDocument(
      text, encoding, "",
      [](const std::vector<std::string> &, const std::string &) {
        return std::shared_ptr<x3d::runtime::ProtoDeclaration>();
      },
      [](const std::vector<std::string> &, const std::string &) {
        return std::shared_ptr<x3d::runtime::Scene>();
      },
      "", limits);
}

template <class Writer> std::string write(const Document &doc) {
  return Writer{}.writeDocument(doc);
}

struct Format {
  const char *name;
  Encoding encoding;
  std::string (*write)(const Document &);
};
constexpr std::array<Format, 4> kFormats{{
    {"XML", Encoding::XML, write<x3d::sdk::XmlWriter>},
    {"JSON", Encoding::JSON, write<x3d::sdk::JsonWriter>},
    {"ClassicVRML", Encoding::ClassicVRML, write<x3d::sdk::VrmlWriter>},
    {"VRML97", Encoding::VRML97, write<x3d::sdk::Vrml97Writer>},
}};
constexpr std::size_t kMaxSavedBytes = 1u << 20;

void saveAndReadBack(const Document &doc) {
  for (const Format &format : kFormats) {
    std::string saved;
    try {
      saved = format.write(doc);
    } catch (const std::bad_alloc &) {
      throw;
    } catch (const std::exception &) {
      continue; // the encoding cannot express this scene
    }
    if (saved.size() > kMaxSavedBytes)
      continue;
    try {
      (void)parse(saved, format.encoding);
    } catch (const std::exception &e) {
      std::fprintf(stderr, "saved %s does not read back: %s\n%s\n", format.name, e.what(),
                   saved.c_str());
      std::abort();
    }
  }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  const std::string text(reinterpret_cast<const char *>(data), size);
  // Unknown takes the content-sniffing path.
  for (const Encoding encoding : {Encoding::XML, Encoding::JSON, Encoding::ClassicVRML,
                                  Encoding::VRML97, Encoding::Unknown}) {
    try {
      const Document doc = parse(text, encoding);
      if (encoding != Encoding::Unknown) saveAndReadBack(doc);
    } catch (const std::bad_alloc &) {
      throw; // allocation failure is a finding, not a parse error
    } catch (const std::exception &) {
      // Malformed input is reported as an exception by contract.
    }
  }
  return 0;
}
