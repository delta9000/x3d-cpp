#pragma once

#include "SceneTextFactory.hpp"
#include "X3DSceneBridge.hpp"

#include <cstdint>
#include <string>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {

inline std::string routeLabel(const Route &r) {
    return "ROUTE " + r.fromNode + "." + r.fromField + " TO " + r.toNode + "." + r.toField;
}

// "ROUTE a.b TO c.d: reason (line N)", the line when it is known.
inline std::string routeMessage(const Route &r, const std::string &reason) {
    return routeLabel(r) + ": " + reason +
           (r.sourceLine ? " (line " + std::to_string(r.sourceLine) + ")" : "");
}

// The line of a rejected ROUTE statement in the file, 0 when unknown.
inline std::uint32_t routeErrorLine(const Scene &scene, const RouteError &e) {
    return e.scope == RouteError::Scope::Scene && e.index < scene.routes.size()
               ? scene.routes[e.index].sourceLine : 0;
}

// A buildRoutes rejection. A PROTO body or Inline ROUTE has no authored
// statement in `scene`; it is named by its nodes' types and DEFs.
inline std::string routeErrorMessage(const Scene &scene, const RouteError &e) {
    if (e.scope == RouteError::Scope::Scene && e.index < scene.routes.size())
        return routeMessage(scene.routes[e.index], e.reason);
    const bool body = e.scope == RouteError::Scope::ProtoBody;
    const auto &routes = body ? scene.resolvedProtoRoutes : scene.resolvedInlineRoutes;
    std::string where = body ? "PROTO body ROUTE" : "Inline ROUTE";
    if (e.index < routes.size() && routes[e.index].from && routes[e.index].to) {
        const auto name = [](const nodes::X3DNode &node) {
            const auto def = node.getDEF();
            return def.empty() ? node.nodeTypeName() : node.nodeTypeName() + " '" + def + "'";
        };
        const auto &r = routes[e.index];
        where += " " + name(*r.from) + "." + r.fromField + " TO " + name(*r.to) + "." + r.toField;
    }
    return where + ": " + e.reason;
}

// buildRoutes refreshes DEF endpoints and skips unresolved names. An IMPORT
// can bind later, but an ordinary missing DEF is a document error.
inline std::vector<SceneTextProblem> routeDiagnostics(Scene &scene) {
    std::unordered_set<std::string> imported;
    for (const auto &im : scene.imports)
        imported.insert(im.as.empty() ? im.importedDEF : im.as);
    X3DExecutionContext ctx(scene.authorFields);
    const auto result = buildRoutes(scene, ctx);
    std::vector<SceneTextProblem> errors;
    const auto unknownNode = [](const char *endpoint, const std::string &def) {
        return def.empty() ? std::string(endpoint) + " is missing"
                           : "no node is DEF'd as '" + def + "'";
    };
    for (const auto &r : scene.routes) {
        if (r.binding != Route::Binding::DefNames) continue;
        if (r.from.expired() && !imported.count(r.fromNode))
            errors.push_back({r.sourceLine, routeMessage(r, unknownNode("fromNode", r.fromNode)), true});
        if (r.to.expired() && !imported.count(r.toNode))
            errors.push_back({r.sourceLine, routeMessage(r, unknownNode("toNode", r.toNode)), true});
    }
    for (const auto &e : result.rejected)
        errors.push_back({routeErrorLine(scene, e), routeErrorMessage(scene, e), true});
    return errors;
}

} // namespace x3d::runtime
