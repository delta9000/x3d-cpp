#pragma once

#include "doctest/doctest.h"
#include "x3d/sdk.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace validate_test_detail {

namespace sdk = x3d::sdk;
using Category = sdk::DiagnosticCategory;
using Severity = sdk::DiagnosticSeverity;

inline sdk::X3DDocument parse(const char *xml) { return sdk::parseDocument(xml, sdk::Encoding::XML); }

/// The line that ends a message, as in "(line N)" and "(DEF 'X', line N)", or 0.
inline std::uint32_t lineInText(const std::string &message) {
  const auto at = message.rfind("line ");
  if (at == std::string::npos || !message.ends_with(')')) return 0;
  return static_cast<std::uint32_t>(std::strtoul(message.c_str() + at + 5, nullptr, 10));
}

inline std::vector<sdk::Diagnostic> only(const sdk::X3DDocument &doc, Category category) {
  auto diags = sdk::validate(doc).diagnostics;
  for (const auto &d : diags) {
    CAPTURE(d.message);
    CHECK(d.line == lineInText(d.message));
  }
  std::erase_if(diags, [&](const auto &d) { return d.category != category; });
  return diags;
}

/// A message without the "(DEF 'X', line N)" or "(in DEF 'X', line N)" that ends it.
inline std::string bare(std::string message) {
  auto at = message.rfind(" (DEF '");
  for (const char *around : {" (in DEF '", " (in PROTO '"})
    if (at == std::string::npos) at = message.rfind(around);
  if (at == std::string::npos) at = message.rfind(" (line ");
  if (at != std::string::npos && message.back() == ')') message.erase(at);
  return message;
}

} // namespace validate_test_detail
