#ifndef X3D_CODEC_HEADER_DIAGNOSTICS_HPP
#define X3D_CODEC_HEADER_DIAGNOSTICS_HPP

#include "X3DProto.hpp"

#include <string>
#include <utility>

namespace x3d::codec {

// Reuse authored-statement diagnostics so validate() treats the header error
// as invalid syntax both on the root document and in resolved child content.
inline runtime::ReaderWarning headerDiagnostic(std::string detail, bool preserved) {
  using Diagnostic = runtime::extract::ResourceDiagnostic;
  Diagnostic resource;
  resource.reason = Diagnostic::Reason::Malformed;
  resource.nodeType = "X3D";
  resource.field = "header";
  return {runtime::ReaderWarning::Kind::Syntax, std::move(detail), preserved, std::move(resource)};
}

} // namespace x3d::codec

#endif // X3D_CODEC_HEADER_DIAGNOSTICS_HPP
