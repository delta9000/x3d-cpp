#pragma once

#include "x3d/sdk.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace validate_test_detail {

namespace sdk = x3d::sdk;
using Category = sdk::DiagnosticCategory;
using Severity = sdk::DiagnosticSeverity;

inline sdk::X3DDocument parse(const char *xml) { return sdk::parseDocument(xml, sdk::Encoding::XML); }

inline std::vector<sdk::Diagnostic> only(const sdk::X3DDocument &doc, Category category) {
  auto diags = sdk::validate(doc).diagnostics;
  std::erase_if(diags, [&](const auto &d) { return d.category != category; });
  return diags;
}

/// A message without the "(DEF 'X', line N)" that ends it.
inline std::string bare(std::string message) {
  auto at = message.rfind(" (DEF '");
  if (at == std::string::npos) at = message.rfind(" (line ");
  if (at != std::string::npos && message.back() == ')') message.erase(at);
  return message;
}

} // namespace validate_test_detail
