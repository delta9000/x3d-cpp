#include "../cli_args.hpp"
#include "../cli_report.hpp"
#include "detail.hpp"

#include "io/file/FileResolver.hpp"
#include "x3d/document.hpp"
#include "x3d/session.hpp"
#ifdef X3D_SIM_HAVE_SCRIPT
#include "QuickJsBackend.hpp"
#include "ScriptSystem.hpp"
#endif

#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <string_view>
#include <utility>

namespace x3d::cli {

namespace fs = std::filesystem;

using detail::flushStdout;
using detail::loadInput;
using detail::parseInput;

namespace {

namespace json_out {

using detail::escapeString;

// The `format` of the report. What raises it:
// docs/wiki/reference/subsystems/cli-suite.md, section JSON formats.
constexpr int kFormat = 1;
const std::string kFormatMember = "\"format\": " + std::to_string(kFormat);

std::string listOf(const std::vector<sdk::Diagnostic> &diags) {
    std::string s;
    for (size_t i = 0; i < diags.size(); ++i) {
        const auto &d = diags[i];
        s += "    {";
        s += "\"category\": " + escapeString(std::string(sdk::categoryName(d.category))) + ", ";
        s += "\"severity\": " + escapeString(std::string(sdk::severityName(d.severity))) + ", ";
        s += "\"message\": "  + escapeString(d.message);
        if (d.line) s += ", \"line\": " + std::to_string(d.line);
        s += "}";
        if (i + 1 < diags.size()) s += ",";
        s += "\n";
    }
    return s;
}

std::string buildReport(const std::string &file, bool valid,
                        const std::string &profileFit,
                        const std::string &versionFit,
                        const std::vector<sdk::Diagnostic> &diags,
                        const std::vector<sdk::Diagnostic> &hints) {
    std::string s;
    s += "{\n";
    s += "  " + kFormatMember + ",\n";
    s += "  \"file\": "       + escapeString(file) + ",\n";
    s += std::string("  \"valid\": ") + (valid ? "true" : "false") + ",\n";
    s += "  \"profileFit\": " + escapeString(profileFit) + ",\n";
    s += "  \"versionFit\": " + escapeString(versionFit) + ",\n";
    s += "  \"diagnostics\": [\n" + listOf(diags) + "  ],\n";
    s += "  \"hints\": [\n" + listOf(hints) + "  ],\n";
    s += "  \"counts\": {";
    s += "\"total\": " + std::to_string(diags.size());
    s += ", \"hints\": " + std::to_string(hints.size());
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
    x3d::runtime::QuickJsBackend engine;
    for (auto &error : x3d::runtime::scriptSyntaxErrors(doc.scene, engine))
        diags.push_back({sdk::DiagnosticCategory::Syntax, sdk::DiagnosticSeverity::Error,
                         std::move(error.message), std::nullopt, error.line});
#endif
}

// sdk::sceneHints after the scene's first tick. Its Scripts do not run. `doc`
// shares its nodes with the caller's document, which the tick changes.
std::vector<sdk::Diagnostic> hintsFor(const sdk::X3DDocument &doc, const std::string &path) {
    try {
        sdk::SessionOptions options;
        options.baseUrl = fs::absolute(path).parent_path().string();
        const auto session = sdk::RuntimeSession::create(doc, std::move(options));
        session->tick(0.0);
        return sdk::sceneHints(*session);
    } catch (const std::bad_alloc &) {
        throw;
    } catch (const std::exception &e) {
        sdk::Diagnostic none;
        none.category = sdk::DiagnosticCategory::Hint;
        none.severity = sdk::DiagnosticSeverity::Hint;
        none.message = std::string("no hints, because the scene does not run: ") + e.what();
        return {none};
    }
}

} // namespace

// The `x3d validate --json` report of one file, for `x3d view`; a file that
// does not parse gives {"format": ..., "file": ..., "error": ...}, with the "line" where the
// reader stopped when it is known.
std::string detail::validateJson(const std::string &path) {
    sdk::X3DDocument doc;
    try {
        doc = parseInput(path);
    } catch (const ParseError &e) {
        return "{" + json_out::kFormatMember + ", \"file\": " + json_out::escapeString(path) + ", \"error\": " +
               json_out::escapeString(e.what()) + ", \"line\": " + std::to_string(e.line()) + "}\n";
    } catch (const std::exception &e) {
        return "{" + json_out::kFormatMember + ", \"file\": " + json_out::escapeString(path) + ", \"error\": " +
               json_out::escapeString(e.what()) + "}\n";
    }
    sdk::ValidateOptions options;
    options.fileHeader = true;
    sdk::ValidationReport report = sdk::validate(doc, options);
    const auto &diags = report.diagnostics;
    addScriptDiagnostics(doc, report.diagnostics);
    return json_out::buildReport(
        path, report.valid(),
        report.profileFit ? x3d::runtime::toString(*report.profileFit) : "unknown (exceeds Full)",
        report.versionFit.str(), diags, hintsFor(doc, path));
}

int cmdValidate(const std::vector<std::string> &args) {
    // x3d validate <in> [--json] [--assets] [--no-hints]
    static const char *kUsage =
        "usage: x3d validate <input> [--json] [--assets] [--no-hints]\n"
        "\n"
        "  Validate an X3D file, including its header, and report diagnostics.\n"
        "\n"
        "  Options:\n"
        "    --json      print the report as JSON. A file that does not parse has no report,\n"
        "                only the error on stderr\n"
        "    --assets    also check local files: texture, movie, sound and Script\n"
        "                urls that resolve to nothing, and AudioClip files for the Immersive and\n"
        "                Full profiles\n"
        "    --no-hints  leave out the hints\n"
        "\n"
        "  Diagnostic categories:\n"
        "    value     a value the reader could not take as written: a bad number\n"
        "              or too few of them (the field keeps its default), or a\n"
        "              list whose last tuple is incomplete\n"
        "    route     a ROUTE to a missing DEF, or one the runtime rejects for an\n"
        "              unknown field, access type or field-type mismatch (error)\n"
        "    range     an out-of-range field value (SFColor [0,1], etc.)\n"
        "    proto     an unresolved EXTERNPROTO, a missing declaration, or a\n"
        "              PROTO/EXTERNPROTO that reuses a built-in node name\n"
        "    inline    an unresolved Inline url\n"
        "    node      an unknown or misspelled node element (kept as opaque\n"
        "              content)\n"
        "    field     an unknown or misspelled field name (discarded)\n"
        "    syntax    an authored statement error, reader syntax recovery, or a\n"
        "              Script program that does not compile in the linked engine\n"
        "    use       a USE inside the node it names, dropped by the reader\n"
        "    version   a node, field or ROUTE/IS endpoint newer than the declared\n"
        "              X3D version (error)\n"
        "    profile   an unknown profile= token coerced to Interchange, or a\n"
        "              component that exceeds the declared profile (error)\n"
        "    limit     more of something than every browser of the declared profile has to\n"
        "              support, such as 15,000 indices in Full 4.0 (warning). The file is\n"
        "              valid, and this SDK has no such limit\n"
        "    dup-meta  the same <meta> (name, content) pair more than once\n"
        "    unused-proto     a ProtoDeclare with no ProtoInstance\n"
        "    ifs-coord-index  an IndexedFaceSet with coordinates but no coordIndex\n"
        "    ils-coord-index  an IndexedLineSet with coordinates but no coordIndex\n"
        "    hanim     an HAnimHumanoid with a nonstandard name (warning) or a\n"
        "              broken skeleton: duplicate joint, invalid LOA, missing\n"
        "              required joint, unexpected parent (error)\n"
        "    def       an invalid DEF name or a collision among DEF and alias names\n"
        "    asset     with --assets, a texture, movie, sound or Script url list\n"
        "              naming only local files, none of them readable inside the input's directory\n"
        "\n"
        "  Hints follow the diagnostics. They name valid content that has no effect in\n"
        "  the scene as it starts: a first view with nothing in it, a rotation in\n"
        "  degrees, a surface that faces away, a sensor with no shape to point at, an\n"
        "  animation that nothing starts, a Script input without a function. A hint\n"
        "  leaves the file valid and the exit code as it is.\n"
        "\n"
        "  The report also gives the profile fit (the smallest profile that covers\n"
        "  the scene) and the version fit (the lowest X3D version that does).\n"
        "\n"
        "  Exit codes: 0 no diagnostics, 1 usage error, 2 parse or IO failure, 3 any\n"
        "  diagnostic, warnings included, but limit. Hints do not count either.\n";

    if (args.empty()) {
        std::cerr << kUsage;
        return 1;
    }
    Args a(args);
    if (a.wantsHelp()) {
        std::cout << kUsage;
        return 0;
    }

    std::string inPath;
    bool jsonMode = false;
    bool checkAssets = false;
    bool noHints = false;
    while (a.next()) {
        if (a.flag("--json")) jsonMode = true;
        else if (a.flag("--assets")) checkAssets = true;
        else if (a.flag("--no-hints")) noHints = true;
        else a.input(inPath);
    }
    if (inPath.empty()) throw UsageError("missing input file");

    // Parse
    sdk::X3DDocument doc = loadInput(inPath);

    sdk::ValidateOptions options;
    options.fileHeader = true;
    options.assetFiles = checkAssets;
    if (checkAssets)
        options.resourceResolver = x3d::runtime::io::file::makeFileResourceResolver(
            fs::absolute(inPath).parent_path().string());
    sdk::ValidationReport report = sdk::validate(doc, options);
    const auto &diags = report.diagnostics;
    addScriptDiagnostics(doc, report.diagnostics);
    const std::string profileFitName =
        report.profileFit ? x3d::runtime::toString(*report.profileFit) : "unknown (exceeds Full)";
    const std::string versionFitName = report.versionFit.str();

    const auto hints = noHints ? std::vector<sdk::Diagnostic>{} : hintsFor(doc, inPath);

    const bool valid = report.valid();
    const int exitCode = valid ? 0 : 3;

    // Output
    if (jsonMode) {
        std::cout << json_out::buildReport(inPath, valid, profileFitName,
                                           versionFitName, diags, hints);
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
                    std::cout << "[" << curCat << "]"
                              << (d.category == sdk::DiagnosticCategory::ProfileLimit
                                      ? " more than every browser of the profile must support; still valid\n"
                                      : "\n");
                }
                std::cout << "  " << sdk::severityName(d.severity) << ": " << printable(d.message)
                          << "\n";
            }
            std::cout << "\n";
            std::cout << "Total: " << diags.size() << " diagnostic(s)\n";
        }
        if (!hints.empty()) {
            std::cout << "\nHints (valid, but probably not what you meant):\n";
            for (const auto &hint : hints) std::cout << "  " << printable(hint.message) << "\n";
        }
    }

    if (!flushStdout()) return 2;
    return exitCode;
}

} // namespace x3d::cli
