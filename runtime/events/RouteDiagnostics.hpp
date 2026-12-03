#pragma once

#include "X3DSceneBridge.hpp"

#include <string>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {

// buildRoutes refreshes DEF endpoints and skips unresolved names. An IMPORT
// can bind later, but an ordinary missing DEF is a document error.
inline std::vector<std::string> routeDiagnostics(Scene &scene) {
    std::unordered_set<std::string> imported;
    for (const auto &im : scene.imports)
        imported.insert(im.as.empty() ? im.importedDEF : im.as);
    auto label = [](const Route &r) {
        return "ROUTE " + r.fromNode + "." + r.fromField + " TO " + r.toNode +
               "." + r.toField;
    };
    X3DExecutionContext ctx(scene.authorFields);
    const auto result = buildRoutes(scene, ctx);
    std::vector<std::string> errors;
    for (const auto &r : scene.routes) {
        if (r.binding != Route::Binding::DefNames) continue;
        if (r.from.expired() && !imported.count(r.fromNode))
            errors.push_back(label(r) + ": no node is DEF'd as '" + r.fromNode + "'");
        if (r.to.expired() && !imported.count(r.toNode))
            errors.push_back(label(r) + ": no node is DEF'd as '" + r.toNode + "'");
    }
    for (const auto &e : result.rejected) {
        std::string where;
        if (e.scope == RouteError::Scope::Scene && e.index < scene.routes.size())
            where = label(scene.routes[e.index]);
        else
            where = std::string(e.scope == RouteError::Scope::ProtoBody
                                    ? "PROTO body ROUTE #"
                                    : "Inline ROUTE #") +
                    std::to_string(e.index);
        errors.push_back(where + ": " + e.reason);
    }
    return errors;
}

} // namespace x3d::runtime
