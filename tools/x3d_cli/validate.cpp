#include "detail.hpp"

#include "io/file/FileResolver.hpp"
#include "x3d/sdk.hpp"
#ifdef X3D_SIM_HAVE_SCRIPT
#include "EcmaScriptBackend.hpp"
#include "x3d/nodes/Script.hpp"
#endif

#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string_view>

namespace x3d::cli {

namespace fs = std::filesystem;

using detail::flushStdout;
using detail::parseInput;
using detail::printable;

namespace {

namespace json_out {

using detail::escapeString;

std::string buildReport(const std::string &file, bool valid,
                        const std::string &profileFit,
                        const std::string &versionFit,
                        const std::vector<sdk::Diagnostic> &diags) {
    std::string s;
    s += "{\n";
    s += "  \"file\": "       + escapeString(file) + ",\n";
    s += std::string("  \"valid\": ") + (valid ? "true" : "false") + ",\n";
    s += "  \"profileFit\": " + escapeString(profileFit) + ",\n";
    s += "  \"versionFit\": " + escapeString(versionFit) + ",\n";
    s += "  \"diagnostics\": [\n";
    for (size_t i = 0; i < diags.size(); ++i) {
        const auto &d = diags[i];
        s += "    {";
        s += "\"category\": " + escapeString(std::string(sdk::categoryName(d.category))) + ", ";
        s += "\"severity\": " + escapeString(std::string(sdk::severityName(d.severity))) + ", ";
        s += "\"message\": "  + escapeString(d.message)  + "}";
        if (i + 1 < diags.size()) s += ",";
        s += "\n";
    }
    s += "  ],\n";
    s += "  \"counts\": {";
    s += "\"total\": " + std::to_string(diags.size());
    s += "}\n";
    s += "}\n";
    return s;
}

} // namespace json_out

// Script programs carried in the file (sourceCode and inline url entries)
// compile in the linked engine without running; each failure is a syntax error.
void addScriptDiagnostics([[maybe_unused]] sdk::X3DDocument &doc,
                          [[maybe_unused]] std::vector<sdk::Diagnostic> &diags) {
#ifdef X3D_SIM_HAVE_SCRIPT
    x3d::runtime::EcmaScriptBackend engine;
    x3d::runtime::detail::forEachNode(doc.scene, [&](x3d::nodes::X3DNode *n) {
        auto *script = dynamic_cast<x3d::nodes::Script *>(n);
        if (!script) return;
        const std::string name =
            script->getDEF().empty() ? std::string("Script") : "Script '" + script->getDEF() + "'";
        auto check = [&](const std::string &program, const std::string &where) {
            if (!engine.acceptsSource(program)) return;
            const std::string error = engine.syntaxError(program);
            if (!error.empty())
                diags.push_back({sdk::DiagnosticCategory::Syntax, sdk::DiagnosticSeverity::Error,
                                 name + where + ": " + error, std::nullopt});
        };
        if (!script->getSourceCode().empty()) {
            check(script->getSourceCode(), "");
            return;
        }
        const auto &url = script->getUrl();
        for (std::size_t i = 0; i < url.size(); ++i)
            if (x3d::runtime::isInlineScriptUrl(url[i]))
                check(url[i].substr(url[i].find(':') + 1), " url[" + std::to_string(i) + "]");
    });
#endif
}

} // namespace

// The `x3d validate --json` report of one file, for `x3d view`; a file that
// does not parse gives {"file": ..., "error": ...}.
std::string detail::validateJson(const std::string &path) {
    sdk::X3DDocument doc;
    try {
        doc = parseInput(path);
    } catch (const std::exception &e) {
        return "{\"file\": " + json_out::escapeString(path) + ", \"error\": " +
               json_out::escapeString(e.what()) + "}\n";
    }
    sdk::ValidateOptions options;
    options.fileHeader = true;
    const sdk::ValidationReport report = sdk::validate(doc, options);
    std::vector<sdk::Diagnostic> diags = report.diagnostics;
    addScriptDiagnostics(doc, diags);
    return json_out::buildReport(
        path, diags.empty(),
        report.profileFit ? x3d::runtime::toString(*report.profileFit) : "unknown (exceeds Full)",
        report.versionFit.str(), diags);
}

int cmdValidate(const std::vector<std::string> &args) {
    // x3d validate <in> [--json] [--assets]
    static const char *kUsage =
        "usage: x3d validate <input> [--json] [--assets]\n"
        "\n"
        "  Validate an X3D file, including its header, and report diagnostics.\n"
        "  --assets checks local AudioClip files for the Immersive and Full profiles.\n"
        "\n"
        "  Diagnostic categories:\n"
        "    value     a malformed value the reader coerced (bad number, wrong\n"
        "              tuple arity, trailing partial MF tuple)\n"
        "    route     a ROUTE to a missing DEF, or one the runtime rejects for an\n"
        "              unknown field, access type or field-type mismatch (error)\n"
        "    range     an out-of-range field value (SFColor [0,1], etc.)\n"
        "    proto     an unresolved EXTERNPROTO, a missing declaration, or a\n"
        "              PROTO/EXTERNPROTO that reuses a built-in node name\n"
        "    inline    an unresolved Inline url\n"
        "    node      an unknown or misspelled node element (kept as opaque\n"
        "              content by the XML reader, discarded by the others)\n"
        "    field     an unknown or misspelled field name (discarded)\n"
        "    syntax    an authored statement error, reader syntax recovery, or a\n"
        "              Script program that does not compile in the linked engine\n"
        "    use       a USE inside the node it names, dropped by the reader\n"
        "    version   a node, field or ROUTE/IS endpoint newer than the declared\n"
        "              X3D version (error)\n"
        "    profile   an unknown profile= token coerced to Interchange, or a\n"
        "              component that exceeds the declared profile (error)\n"
        "    dup-meta  the same <meta> (name, content) pair more than once\n"
        "    unused-proto     a ProtoDeclare with no ProtoInstance\n"
        "    ifs-coord-index  an IndexedFaceSet with coordinates but no coordIndex\n"
        "    ils-coord-index  an IndexedLineSet with coordinates but no coordIndex\n"
        "    hanim     an HAnimHumanoid with a nonstandard name (warning) or a\n"
        "              broken skeleton: duplicate joint, invalid LOA, missing\n"
        "              required joint, unexpected parent (error)\n"
        "    def       an invalid DEF name or a collision among DEF and alias names\n"
        "\n"
        "  The report also gives the profile fit (the smallest profile that covers\n"
        "  the scene) and the version fit (the lowest X3D version that does).\n"
        "\n"
        "  Output: human-readable report by default; --json for machine-readable JSON.\n"
        "\n"
        "  Exit codes:\n"
        "    0  no diagnostics found (clean)\n"
        "    1  usage error\n"
        "    2  parse / IO failure\n"
        "    3  validation issues found (diagnostics or profile exceedance)\n";

    if (args.empty()) {
        std::cerr << kUsage;
        return 1;
    }

    std::string inPath;
    bool jsonMode = false;
    bool checkAssets = false;

    for (int i = 0; i < static_cast<int>(args.size()); ++i) {
        const std::string &a = args[static_cast<size_t>(i)];
        if (a == "--help" || a == "-h") {
            std::cout << kUsage;
            return 0;
        } else if (a == "--json") {
            jsonMode = true;
        } else if (a == "--assets") {
            checkAssets = true;
        } else if (!a.empty() && a[0] == '-') {
            std::cerr << "error: unknown option: " << a << "\n" << kUsage;
            return 1;
        } else if (inPath.empty()) {
            inPath = a;
        } else {
            std::cerr << "error: unexpected argument: " << a << "\n" << kUsage;
            return 1;
        }
    }

    if (inPath.empty()) {
        std::cerr << "error: missing input file\n" << kUsage;
        return 1;
    }

    // Parse
    sdk::X3DDocument doc;
    try {
        doc = parseInput(inPath);
    } catch (const std::exception &e) {
        std::cerr << "error: failed to parse '" << inPath << "': " << e.what() << "\n";
        return 2;
    }

    sdk::ValidateOptions options;
    options.fileHeader = true;
    if (checkAssets)
        options.resourceResolver = x3d::runtime::io::file::makeFileResourceResolver(
            fs::absolute(inPath).parent_path().string());
    const sdk::ValidationReport report = sdk::validate(doc, options);
    std::vector<sdk::Diagnostic> diags = report.diagnostics;
    addScriptDiagnostics(doc, diags);
    const std::string profileFitName =
        report.profileFit ? x3d::runtime::toString(*report.profileFit) : "unknown (exceeds Full)";
    const std::string versionFitName = report.versionFit.str();

    const bool valid = diags.empty();
    const int exitCode = valid ? 0 : 3;

    // Output
    if (jsonMode) {
        std::cout << json_out::buildReport(inPath, valid, profileFitName,
                                           versionFitName, diags);
    } else {
        // Human-readable. Scene-derived text goes through printable().
        std::cout << "file:          " << printable(inPath) << "\n";
        if (doc.versionDeclared && !doc.profileRaw.empty())
            std::cout << "declared:      " << printable(doc.profileRaw) << " " << printable(doc.version) << "\n";
        else
            std::cout << "parsed as:     " << doc.profileName() << " " << printable(doc.version) << "\n";
        std::cout << "profile fit:   " << profileFitName << "\n";
        std::cout << "version fit:   " << versionFitName << "\n";
        std::cout << "valid:         " << (valid ? "yes" : "no") << "\n";
        std::cout << "\n";

        if (diags.empty()) {
            std::cout << "No diagnostics found.\n";
        } else {
            // Group by category.
            std::string_view curCat;
            for (const auto &d : diags) {
                if (sdk::categoryName(d.category) != curCat) {
                    curCat = sdk::categoryName(d.category);
                    std::cout << "[" << curCat << "]\n";
                }
                std::cout << "  " << sdk::severityName(d.severity) << ": " << printable(d.message)
                          << "\n";
            }
            std::cout << "\n";
            std::cout << "Total: " << diags.size() << " diagnostic(s)\n";
        }
    }

    if (!flushStdout()) return 2;
    return exitCode;
}

} // namespace x3d::cli
