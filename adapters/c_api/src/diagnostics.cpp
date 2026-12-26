// Reports from a session: Inline loads and Anchor #Viewpoint misses
// (x3d_resource_diagnostics), and ROUTE binding (x3d_diagnostics).
#include "c_api_internal.hpp"

#include "RouteDiagnostics.hpp"

using namespace x3d::c_api;
using Reason = runtime::extract::ResourceDiagnostic::Reason;

struct x3d_resource_diagnostics {
  struct Entry {
    runtime::extract::ResourceDiagnostic resource;
    std::string detail;
    uint32_t line = 0;
  };
  std::vector<Entry> entries;
};

namespace {

x3d_resource_reason reasonOf(Reason reason) {
  switch (reason) {
  case Reason::None: return {};
  case Reason::Unresolved: return X3D_RESOURCE_REASON_UNRESOLVED;
  case Reason::Pending: return X3D_RESOURCE_REASON_PENDING;
  case Reason::Malformed: return X3D_RESOURCE_REASON_MALFORMED;
  case Reason::Unsupported: return X3D_RESOURCE_REASON_UNSUPPORTED;
  case Reason::Cycle: return X3D_RESOURCE_REASON_CYCLE;
  case Reason::Source: return X3D_RESOURCE_REASON_SOURCE;
  case Reason::CapabilityMismatch: return X3D_RESOURCE_REASON_CAPABILITY_MISMATCH;
  case Reason::InterfaceMismatch: return X3D_RESOURCE_REASON_INTERFACE_MISMATCH;
  }
  return {};
}

} // namespace

extern "C" {

x3d_status x3d_session_inline_diagnostics(const x3d_session *pointer, size_t *cursor,
                                          x3d_resource_diagnostics **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    auto &at = required(cursor);
    std::size_t next = at;
    auto list = std::make_unique<x3d_resource_diagnostics>();
    for (const auto &warning : session.runtime->newInlineWarnings(next))
      list->entries.push_back({warning.resource, warning.detail, warning.line});
    at = next;
    result = list.release();
  });
}

x3d_status x3d_session_anchor_diagnostics(const x3d_session *pointer, x3d_resource_diagnostics **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    auto list = std::make_unique<x3d_resource_diagnostics>();
    for (const auto &diagnostic : session.runtime->anchorDiagnostics())
      list->entries.push_back({diagnostic, {}});
    result = list.release();
  });
}

x3d_status x3d_session_route_report(const x3d_session *pointer, size_t *bound,
                                    x3d_diagnostics **rejected) {
  return boundary([&] {
    if (bound) *bound = 0;
    if (rejected) *rejected = nullptr;
    require(bound || rejected, X3D_ERR_ARGUMENT, "a route report needs an output");
    const auto &session = *checkedSession(pointer).runtime;
    const auto &routes = session.routes();
    if (rejected) {
      auto list = std::make_unique<x3d_diagnostics>();
      for (const auto &error : routes.rejected)
        list->entries.push_back({X3D_DIAGNOSTIC_CATEGORY_ROUTE, X3D_DIAGNOSTIC_SEVERITY_ERROR,
                                 runtime::routeErrorMessage(session.scene(), error),
                                 runtime::routeErrorLine(session.scene(), error)});
      *rejected = list.release();
    }
    if (bound) *bound = routes.routesAdded;
  });
}

x3d_status x3d_resource_diagnostics_count(const x3d_resource_diagnostics *diagnostics, size_t *out) {
  return boundary([&] {
    auto &count = output(out);
    count = required(diagnostics).entries.size();
  });
}

x3d_status x3d_resource_diagnostics_at(const x3d_resource_diagnostics *diagnostics, size_t index,
                                        x3d_resource_diagnostic *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &entries = required(diagnostics).entries;
    require(index < entries.size(), X3D_ERR_NOT_FOUND, "diagnostic index is out of range");
    const auto &entry = entries[index];
    const auto &r = entry.resource;
    result = {reasonOf(r.reason), viewOf(r.sourceUrl), viewOf(r.url), viewOf(r.nodeType),
              viewOf(r.nodeDEF), viewOf(r.field), viewOf(entry.detail), entry.line};
  });
}

void x3d_resource_diagnostics_free(x3d_resource_diagnostics *diagnostics) { delete diagnostics; }

} // extern "C"
