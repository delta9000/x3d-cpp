#ifndef X3D_VRML97_WRITER_HPP
#define X3D_VRML97_WRITER_HPP

#include "WriterOptions.hpp"

#include <string>
#include <vector>

namespace x3d::runtime {
class X3DDocument;
}

namespace x3d::codec {

struct Vrml97WriteWarning {
  enum class Kind {
    UnsupportedNode,
    UnsupportedField,
    Metadata,
    UnsupportedStatement,
    UnsupportedRoute,
  };

  Kind kind;
  std::string nodeType;
  std::string defName;
  std::string fieldName;
  std::string message;
};

class Vrml97Writer {
public:
  Vrml97Writer() = default;
  explicit Vrml97Writer(WriterOptions options) : options_(options) {}

  std::string writeDocument(const runtime::X3DDocument &doc);

  /// Diagnostics from the latest writeDocument call.
  const std::vector<Vrml97WriteWarning> &warnings() const { return warnings_; }

private:
  WriterOptions options_;
  std::vector<Vrml97WriteWarning> warnings_;
};

} // namespace x3d::codec

#endif
