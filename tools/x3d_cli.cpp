// tools/x3d_cli.cpp
// x3d — thin CLI over the x3d::sdk façade.
//
// Shape: x3d <subcommand> [args]
//   x3d --help / -h                 list subcommands
//   x3d <cmd> --help                subcommand help
//   x3d convert <in> [<out> | -o <out>] [-f xml|vrml|vrml97|json]
//   x3d validate <in> [--json] [--assets]
//   x3d extract <in> [-o <out.stl|out.glb>] [-f stl|glb]
//   x3d import <model> -o <out.x3d>
//   x3d canonicalize <in> [-o <out>]
//   x3d sim <in> [--fps F] [--ticks N | --duration D] ...
//
// Subcommands are registered in a dispatch table (see SubCmd); adding a new
// command requires only a new entry in kCmds + a Cmd* impl.
//
// Exit codes: 0 = ok, 1 = usage error, 2 = parse/IO failure, 3 = issues found.
//
// Encoding inference:
//   Input:  parseFile() sniffs encoding; gzip transparent (SDK handles it).
//   Convert output: .x3d→XML, .x3dv→ClassicVRML, .wrl→VRML97, .json→JSON.
//                   Override with -f xml|vrml|vrml97|json.
#include "x3d/sdk.hpp"
#include "io/file/FileResolver.hpp"

// STL writer (binary-STL export; core, not ext-gated).
#include "stl_write.hpp"

// sim subcommand: full-runtime wiring helper + field-change tracer.
#include "sim_runtime.hpp"
#ifdef X3D_SIM_HAVE_JAVA
#include "x3drc/script_host.hpp"
#endif
#include "sim_tracer.hpp"
#include "scene_run.hpp"
#include "view.hpp"

// Profile-fit machinery (used by `validate --profile-fit`); promoted to a
// reusable header so other tools/consumers can compute the narrowest profile.

#ifdef X3D_IMPORT_HAVE_ASSIMP
#include "AssimpSource.hpp"
#endif
#ifdef X3D_IMPORT_HAVE_USD
#include "UsdSource.hpp"
#endif
#ifdef X3D_IMPORT_HAVE_STB
#include "StbTextureResolver.hpp"
#elif defined(X3D_IMPORT_HAVE_KTX2)
#include "Ktx2TextureResolver.hpp"
#endif

#include <algorithm>
#include <cassert>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <functional>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;
namespace sdk = x3d::sdk;

using namespace x3d::core;

// helpers

namespace {

std::string toLower(std::string s) {
    for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Returns the lower-cased extension including the dot, e.g. ".x3d".
std::string ext(const std::string &path) {
    return toLower(fs::path(path).extension().string());
}

// The mesh-import backends this build carries (glTF always).
x3d::runtime::importer::BackendRegistry importBackends() {
    auto registry = x3d::runtime::importer::builtinBackends();
#ifdef X3D_IMPORT_HAVE_ASSIMP
    x3d::runtime::importer::addAssimpBackend(registry);
#endif
#ifdef X3D_IMPORT_HAVE_USD
    x3d::runtime::importer::addUsdBackend(registry);
#endif
    return registry;
}

// Parse an input file. Inline and X3D 4.1 InlineGeometry urls that name a mesh
// file (glTF, and with the optional backends OBJ, STL, PLY, USD, ...) are
// imported in place.
sdk::X3DDocument parseInput(const std::string &path) {
    return x3d::codec::parseFile(path, "", {}, x3d::codec::localFileProtoResolver,
                                 sdk::meshInlineResolver(importBackends()));
}

// Write bytes to a file, or to stdout if path is empty.
void writeOutput(const std::string &out, const std::string &content) {
    if (out.empty()) {
        if (!(std::cout << content << std::flush))
            throw std::runtime_error("cannot write to stdout");
    } else {
        std::ofstream ofs(out, std::ios::binary | std::ios::trunc);
        if (!ofs)
            throw std::runtime_error("cannot open output file: " + out);
        ofs << content;
        ofs.close();
        if (!ofs)
            throw std::runtime_error("cannot write output file: " + out);
    }
}

// Scene text for a terminal: control bytes (C0, DEL) become \xNN so a hostile
// DEF name or url cannot drive the terminal with escape sequences.
std::string printable(std::string_view s) {
    static const char *const kHex = "0123456789abcdef";
    std::string out;
    out.reserve(s.size());
    for (const char c : s) {
        const auto u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7f) {
            out += "\\x";
            out += kHex[u >> 4];
            out += kHex[u & 0xF];
        } else {
            out += c;
        }
    }
    return out;
}

// Flush stdout; false (with a message) when the write failed, so a command
// whose report did not reach its reader exits 2 instead of 0.
bool flushStdout() {
    if (std::cout.flush()) return true;
    std::cerr << "error: cannot write to stdout\n";
    return false;
}

// Emit each range/proto warning to stderr (non-fatal).
void surfaceWarnings(const sdk::X3DDocument &doc) {
    for (const auto &w : doc.readerWarnings)
        std::cerr << "warning: reader: " << w.detail << "\n";
    for (const auto &w : doc.rangeWarnings)
        std::cerr << "warning: out-of-range: " << w.message() << "\n";
    for (const auto &w : doc.protoWarnings)
        std::cerr << "warning: proto/inline: " << w.detail << "\n";
}

// output format tag

enum class OutFmt { XML, ClassicVRML, VRML97, JSON, Unknown };

OutFmt fmtFromExt(const std::string &e) {
    if (e == ".x3d")  return OutFmt::XML;
    if (e == ".x3dv") return OutFmt::ClassicVRML;
    if (e == ".json") return OutFmt::JSON;
    return OutFmt::Unknown;
}

OutFmt fmtFromFlag(const std::string &f) {
    const std::string lf = toLower(f);
    if (lf == "xml")  return OutFmt::XML;
    if (lf == "vrml") return OutFmt::ClassicVRML;
    if (lf == "json") return OutFmt::JSON;
    return OutFmt::Unknown;
}

// subcommand registry

// A subcommand: name + one-liner + a handler.
// The handler receives the argv tail after the subcommand name.
// Returns an exit code.
struct SubCmd {
    std::string name;
    std::string brief;
    std::function<int(const std::vector<std::string> &)> run;
};

// convert

int cmdConvert(const std::vector<std::string> &args) {
    static const char *kUsage =
        "usage: x3d convert <input> [<output> | -o <output>] [-f xml|vrml|vrml97|json]\n"
        "                   [--precision N] [--allow-lossy]\n"
        "\n"
        "  Convert an X3D scene between encodings.\n"
        "\n"
        "  Input encoding is inferred automatically (XML/ClassicVRML/VRML97/JSON;\n"
        "  gzip variants .x3dz/.x3dvz/.wrz are transparently decompressed).\n"
        "\n"
        "  Output encoding is inferred from <output>'s extension:\n"
        "    .x3d   → X3D-XML\n"
        "    .x3dv  → ClassicVRML (X3D ISO 19776-2)\n"
        "    .json  → X3D-JSON\n"
        "    .wrl   → VRML97 (ISO/IEC 14772-1)\n"
        "  Override with -f xml|vrml|vrml97|json. Use -f without an output file for stdout.\n"
        "  Use --precision N to round floating-point fields to N significant digits (1-17).\n"
        "\n"
        "  Data loss (unknown nodes, unknown fields, input skipped during syntax\n"
        "  recovery) is rejected before writing. Use --allow-lossy to explicitly\n"
        "  permit it; reader warnings still describe the loss.\n"
        "  VRML97 down-conversion warnings are printed to stderr.\n"
        "  Exit codes: 0 ok, 1 usage error, 2 parse/IO failure or lossy conversion.\n";

    if (args.empty()) {
        std::cerr << kUsage;
        return 1;
    }

    std::string inPath;
    std::string outPath;
    std::string fmtFlag;
    sdk::WriterOptions options;
    bool allowLossy = false;

    for (int i = 0; i < static_cast<int>(args.size()); ++i) {
        const std::string &a = args[static_cast<size_t>(i)];
        if (a == "--help" || a == "-h") {
            std::cout << kUsage;
            return 0;
        } else if (a == "-o") {
            if (i + 1 >= static_cast<int>(args.size())) {
                std::cerr << "error: -o requires an argument\n" << kUsage;
                return 1;
            }
            if (!outPath.empty()) {
                std::cerr << "error: multiple output paths\n" << kUsage;
                return 1;
            }
            outPath = args[static_cast<size_t>(++i)];
        } else if (a == "-f") {
            if (i + 1 >= static_cast<int>(args.size())) {
                std::cerr << "error: -f requires an argument\n" << kUsage;
                return 1;
            }
            fmtFlag = args[static_cast<size_t>(++i)];
        } else if (a == "--precision") {
            if (i + 1 < static_cast<int>(args.size())) {
                const auto &value = args[static_cast<size_t>(++i)];
                std::size_t end = 0;
                try {
                    const int digits = std::stoi(value, &end);
                    if (end == value.size() && digits >= 1 && digits <= 17 &&
                        value.find_first_of(" \t\n\r\f\v") == std::string::npos) {
                        options.significantDigits = digits;
                        continue;
                    }
                } catch (const std::logic_error &) {
                    // Malformed or out of range.
                }
            }
            std::cerr << "error: --precision requires an integer from 1 to 17\n";
            return 1;
        } else if (a == "--allow-lossy") {
            allowLossy = true;
        } else if (!a.empty() && a[0] == '-') {
            std::cerr << "error: unknown option: " << a << "\n" << kUsage;
            return 1;
        } else if (inPath.empty()) {
            inPath = a;
        } else if (outPath.empty()) {
            outPath = a;
        } else {
            std::cerr << "error: unexpected argument: " << a << "\n" << kUsage;
            return 1;
        }
    }

    if (inPath.empty()) {
        std::cerr << "error: missing input file\n" << kUsage;
        return 1;
    }

    // Resolve output format.
    OutFmt fmt = OutFmt::Unknown;
    if (!fmtFlag.empty()) {
        fmt = toLower(fmtFlag) == "vrml97" ? OutFmt::VRML97 : fmtFromFlag(fmtFlag);
        if (fmt == OutFmt::Unknown) {
            std::cerr << "error: unknown format '" << fmtFlag << "'; use xml, vrml, vrml97, or json\n";
            return 1;
        }
    } else if (!outPath.empty()) {
        const auto extension = ext(outPath);
        fmt = extension == ".wrl" ? OutFmt::VRML97 : fmtFromExt(extension);
        if (fmt == OutFmt::Unknown) {
            std::cerr << "error: cannot infer output format from extension '"
                      << extension << "'; use -f xml|vrml|vrml97|json\n";
            return 1;
        }
    } else {
        // stdout without -f: require -f
        std::cerr << "error: cannot infer output format; use -f xml|vrml|vrml97|json "
                     "or provide an output file with a known extension\n";
        return 1;
    }

    // Parse.
    sdk::X3DDocument doc;
    try {
        doc = parseInput(inPath);
    } catch (const std::exception &e) {
        std::cerr << "error: failed to parse '" << inPath << "': " << e.what() << "\n";
        return 2;
    }
    surfaceWarnings(doc);

    // XML, ClassicVRML and JSON retain opaque unknown nodes; VRML97 cannot.
    // A reader may also already have discarded unknown content: an unknown
    // node or field, or input skipped while recovering from bad syntax. Fail
    // before opening the output file so a rejected conversion cannot
    // truncate it.
    using ReaderKind = x3d::runtime::ReaderWarning::Kind;
    for (const auto &w : doc.readerWarnings) {
        if (allowLossy) break;
        if (w.kind == ReaderKind::UnknownNode && (!w.preserved || fmt == OutFmt::VRML97)) {
            std::cerr << "error: conversion would lose unknown-node content; "
                         "use --allow-lossy to permit this loss\n";
            return 2;
        }
        if ((w.kind == ReaderKind::UnknownField || w.kind == ReaderKind::Syntax) &&
            !w.preserved) {
            std::cerr << "error: conversion would lose content the reader discarded ("
                      << w.detail << "); use --allow-lossy to permit this loss\n";
            return 2;
        }
    }

    // Serialize.
    std::string output;
    try {
        switch (fmt) {
            case OutFmt::XML: {
                sdk::XmlWriter w(options);
                output = w.writeDocument(doc);
                break;
            }
            case OutFmt::ClassicVRML: {
                sdk::VrmlWriter w(options);
                output = w.writeDocument(doc);
                break;
            }
            case OutFmt::VRML97: {
                sdk::Vrml97Writer w(options);
                output = w.writeDocument(doc);
                for (const auto &warning : w.warnings())
                    std::cerr << "warning: VRML97: " << warning.message << "\n";
                break;
            }
            case OutFmt::JSON: {
                sdk::JsonWriter w(options);
                output = w.writeDocument(doc);
                break;
            }
            default:
                assert(false && "unreachable: fmt resolved above");
                return 2;
        }
    } catch (const std::exception &e) {
        std::cerr << "error: serialization failed: " << e.what() << "\n";
        return 2;
    }

    // Write.
    try {
        writeOutput(outPath, output);
    } catch (const std::exception &e) {
        std::cerr << "error: " << e.what() << "\n";
        return 2;
    }

    return 0;
}

// validate

// JSON helpers

namespace json_out {

// Very small JSON builder — no dependency on a JSON library.
std::string escapeString(const std::string &s) {
    std::string out;
    out.reserve(s.size() + 2);
    out += '"';
    for (char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    // RFC 8259: every control character must be escaped.
                    static const char *const kHex = "0123456789abcdef";
                    out += "\\u00";
                    out += kHex[(static_cast<unsigned char>(c) >> 4) & 0xF];
                    out += kHex[static_cast<unsigned char>(c) & 0xF];
                } else {
                    out += c;
                }
        }
    }
    out += '"';
    return out;
}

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

// cmdValidate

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

// The `x3d validate --json` report of one file, for `x3d view`; a file that
// does not parse gives {"file": ..., "error": ...}.
std::string validateJson(const std::string &path) {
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

// cmdExtract

// Largest texture file `x3d extract --glb` embeds (a larger one stays a url).
constexpr std::uintmax_t kMaxEmbeddedImageBytes = 256u << 20;

// Read a texture file for GLB embedding under the local-file rules (ADR-0038):
// a relative url, resolved against its document, inside the input file's
// directory, and no larger than kMaxEmbeddedImageBytes. Anything else answers
// empty, which leaves the texture as a url reference.
std::string readConfinedImage(const std::string &inPath, const std::string &url,
                              const std::string &baseUrl) {
    namespace fs = std::filesystem;
    std::string path = url.substr(0, url.find_first_of("?#"));
    if (path.rfind("file://", 0) == 0) path.erase(0, 7);
    else if (path.find("://") != std::string::npos) return {};
    std::string base = baseUrl.empty() ? inPath : baseUrl;
    if (base.rfind("file://", 0) == 0) base.erase(0, 7);
    if (base.find("://") != std::string::npos) return {};
    std::error_code ec;
    // A base url may name the document or its directory.
    fs::path baseDir(base);
    if (!fs::is_directory(baseDir, ec)) baseDir = baseDir.parent_path();
    const fs::path root = fs::absolute(fs::path(inPath), ec).parent_path();
    const auto file = x3d::codec::confineLocalIncludePath(path, baseDir.string(), root.string());
    if (!file) return {};
    const auto size = fs::file_size(*file, ec);
    if (ec || size > kMaxEmbeddedImageBytes) return {};
    std::ifstream in(*file, std::ios::binary);
    if (!in) return {};
    std::string bytes(static_cast<std::size_t>(size), '\0');
    in.read(bytes.data(), static_cast<std::streamsize>(size));
    if (in.gcount() != static_cast<std::streamsize>(size)) return {};
    return bytes;
}

// Normals transform by the inverse transpose of the upper 3x3, so a
// non-uniform scale keeps them perpendicular to the surface.
sdk::Mat4 normalMatrix(const sdk::Mat4 &W) {
    const sdk::Mat4 inv = W.inverse();
    sdk::Mat4 n = sdk::Mat4::identity();
    for (int c = 0; c < 3; ++c)
        for (int r = 0; r < 3; ++r) n.m[static_cast<std::size_t>(c * 4 + r)] = inv.m[static_cast<std::size_t>(r * 4 + c)];
    return n;
}

SFVec3f transformNormal(const sdk::Mat4 &N, const SFVec3f &n) {
    SFVec3f d = N.transformDirection(n);
    const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    if (!(len > 1e-20f) || !std::isfinite(len)) return SFVec3f{0.0f, 0.0f, 0.0f};
    return SFVec3f{d.x / len, d.y / len, d.z / len};
}

int cmdExtract(const std::vector<std::string> &args) {
    // x3d extract <in> [-o out.stl|out.glb] [-f stl|glb]
    static const char *kUsage =
        "usage: x3d extract <input> [-o <output.stl|output.glb>] [-f stl|glb]\n"
        "\n"
        "  Export the tessellated geometry of an X3D scene. The format is -f, else\n"
        "  the -o extension (.glb), else STL.\n"
        "\n"
        "  glb: binary glTF 2.0. One node per placed shape with its world\n"
        "  matrix, shared meshes for DEF/USE, normals, texture coordinates,\n"
        "  vertex colours, lines and points, and materials (PhysicalMaterial\n"
        "  directly, Material approximated, UnlitMaterial as\n"
        "  KHR_materials_unlit). Local PNG/JPEG ImageTexture files and\n"
        "  PixelTextures are embedded; an image that cannot be read is left as a\n"
        "  url reference. Lights are written as\n"
        "  KHR_lights_punctual. Viewpoint, OrthoViewpoint and GeoViewpoint become cameras.\n"
        "  Scene and node extras carry background and fog.\n"
        "  Interpolators driving a Transform, viewpoint or light pose become glTF\n"
        "  animations, one per TimeSensor; ones driving material, light and\n"
        "  camera properties use KHR_animation_pointer, and ones driving\n"
        "  coordinates, normals, texture coordinates or a TextureTransform become\n"
        "  morph targets.\n"
        "  H-Anim humanoids become glTF skins; HAnimMotion and displacers animate.\n"
        "  Not exported: movie, multi, cube and 3D textures.\n"
        "\n"
        "  stl: a single merged binary STL file (world-space, one triangle soup).\n"
        "  The STL is produced by running the full SceneExtractor pipeline\n"
        "  (parse → buildSceneGraph → fullSnapshot) and baking every RenderItem's\n"
        "  local-frame triangles to world space using its per-path world transform.\n"
        "  All geometry types supported by MeshBuilder are included, including\n"
        "  NurbsCurve and NurbsPatchSurface; unsupported types (2D primitives\n"
        "  such as Rectangle2D/Circle2D/Disk2D, trimmed/swept/swung NURBS\n"
        "  surfaces, etc.) are counted and reported to stderr.\n"
        "\n"
        "  STL output: 80-byte header + N × 50-byte facet records.\n"
        "    -o <output>  write to file; stdout if omitted (then the format is\n"
        "                 STL unless -f glb)\n"
        "\n"
        "  Exit codes:\n"
        "    0  ok (including scenes without geometry)\n"
        "    1  usage error\n"
        "    2  parse / IO failure\n";

    if (args.empty()) {
        std::cerr << kUsage;
        return 1;
    }

    std::string inPath;
    std::string outPath;
    std::string format;

    for (int i = 0; i < static_cast<int>(args.size()); ++i) {
        const std::string &a = args[static_cast<size_t>(i)];
        if (a == "--help" || a == "-h") {
            std::cout << kUsage;
            return 0;
        } else if (a == "-o") {
            if (i + 1 >= static_cast<int>(args.size())) {
                std::cerr << "error: -o requires an argument\n" << kUsage;
                return 1;
            }
            if (!outPath.empty()) {
                std::cerr << "error: multiple output paths\n" << kUsage;
                return 1;
            }
            outPath = args[static_cast<size_t>(++i)];
        } else if (a == "-f") {
            if (i + 1 >= static_cast<int>(args.size())) {
                std::cerr << "error: -f requires an argument\n" << kUsage;
                return 1;
            }
            format = args[static_cast<size_t>(++i)];
            if (format != "stl" && format != "glb") {
                std::cerr << "error: unknown format: " << format << "\n" << kUsage;
                return 1;
            }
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
    if (format.empty()) {
        const auto dot = outPath.rfind('.');
        std::string ext = dot == std::string::npos ? "" : outPath.substr(dot);
        for (char &c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        format = ext == ".glb" ? "glb" : "stl";
    }
    const bool glb = format == "glb";

    // Parse.
    sdk::X3DDocument doc;
    try {
        doc = parseInput(inPath);
    } catch (const std::exception &e) {
        std::cerr << "error: failed to parse '" << inPath << "': " << e.what() << "\n";
        return 2;
    }
    surfaceWarnings(doc);

    // Build scene graph + extract.
    std::string glbBytes;
    sdk::GltfWriteReport glbReport;
    std::vector<SFVec3f> positions; // world-space, 3 per tri.
    std::vector<SFVec3f> normals;   // world-space per-vertex normals (3 per tri).
    std::map<std::string, int> skipped;

    try {
        sdk::X3DExecutionContext ctx;
        ctx.buildSceneGraph(doc.scene);
        ctx.buildFrom(doc.scene);

        sdk::MeshBuildOptions opts;
        sdk::SceneExtractor ex(ctx, doc.scene, opts);
        sdk::RenderDelta frame0 = ex.fullSnapshot();

        // Gather skipped geometry types.
        skipped = ex.skippedGeometryCounts();

        if (glb) {
            // Embed local PNG/JPEG texture files so the .glb does not depend on
            // where it is written. A url is resolved against the document its
            // texture node came from, else against the input file.
            sdk::GltfWriteOptions glbOptions;
            glbOptions.readImage = [&inPath](const std::string &url,
                                             const std::string &baseUrl) {
                return readConfinedImage(inPath, url, baseUrl);
            };
            glbBytes = sdk::writeGlb(ex, frame0.added, glbOptions, &glbReport);
        }

        // For each RenderItem, transform its local-frame triangles to world space.
        for (sdk::RenderItemId id : glb ? std::vector<sdk::RenderItemId>{} : frame0.added) {
            const sdk::RenderItem &item = ex.item(id);
            const sdk::MeshData &mesh = *item.mesh;
            const sdk::Mat4 &W = item.worldTransform;

            // MeshData uses expanded layout: indices are trivial 0..N-1 (or
            // explicitly listed); positions[indices[i]] is the i-th vertex.
            // Walk triangles via the index buffer (3 indices per triangle).
            // STL holds triangles only; line and point meshes have no facets.
            if (mesh.topology != sdk::Topology::Triangles) {
                ++skipped[mesh.topology == sdk::Topology::Lines ? "line set" : "point set"];
                continue;
            }
            const sdk::Mat4 N = normalMatrix(W);
            const std::size_t triCount = mesh.indices.size() / 3;
            for (std::size_t t = 0; t < triCount; ++t) {
                const std::uint32_t *tri = &mesh.indices[t * 3];
                // A malformed index drops the whole triangle, never one corner,
                // so the following triangles keep their alignment.
                if (tri[0] >= mesh.positions.size() || tri[1] >= mesh.positions.size() ||
                    tri[2] >= mesh.positions.size())
                    continue;
                for (int v = 0; v < 3; ++v) {
                    const std::uint32_t idx = tri[v];
                    positions.push_back(W.transformPoint(mesh.positions[idx]));
                    // One normal per corner keeps `normals` parallel to
                    // `positions`; a zero normal makes the writer use the
                    // facet's geometric normal.
                    normals.push_back(mesh.hasNormals && idx < mesh.normals.size()
                                          ? transformNormal(N, mesh.normals[idx])
                                          : SFVec3f{0.0f, 0.0f, 0.0f});
                }
            }
        }
    } catch (const std::exception &e) {
        std::cerr << "error: scene extraction failed: " << e.what() << "\n";
        return 2;
    }

    // Report skipped geometry types to stderr.
    for (const auto &kv : skipped) {
        std::cerr << "note: skipped geometry type '" << kv.first
                  << "' (" << kv.second << " instance(s)) — not supported by MeshBuilder\n";
    }

    const std::size_t triCount = glb ? glbReport.triangles : positions.size() / 3;
    if (glb ? glbReport.nodes == 0 : triCount == 0)
        std::cerr << "note: no geometry found in '" << inPath << "'\n";
    if (glb) {
        auto note = [](std::size_t n, const char *what) {
            if (n) std::cerr << "note: " << n << " " << what << "\n";
        };
        note(glbReport.externalImages, "texture(s) left as url references (file not found, or not local)");
        note(glbReport.droppedTextures, "texture(s) not exported (movie, multi, cube, 3D, generated-coordinate, or undecoded non-PNG/JPEG image)");
        note(glbReport.unmappedTextureSlots, "texture(s) in a slot glTF has no property for (specular, shininess, ambient, or lighting maps of an unlit surface)");
        note(glbReport.skippedAnimationRoutes, "interpolator route(s) not exported (no glTF equivalent, a second TimeSensor on one geometry, or a vertex count that changes between keys)");
        note(glbReport.skippedAnimationChannels, "animation channel(s) not exported (target not exported, key/keyValue counts differ, or a colour replaced by vertex colours)");
        note(glbReport.skippedPacked, "packed-geometry item(s) not exported");
        note(glbReport.staticSkins, "skinned item(s) exported as static meshes");
        note(glbReport.skippedMotions, "HAnimMotion(s) not exported (disabled or no frames)");
        note(glbReport.droppedBackMaterials, "back material(s) not exported");
        note(glbReport.droppedShaders, "author shader(s) not exported");
    }

    // Write binary STL (or hand over the GLB).
    std::string stlBytes;
    try {
        stlBytes = glb ? std::move(glbBytes)
                       : x3d::cli::writeStlBinary(positions, normals);
    } catch (const std::exception &e) {
        std::cerr << "error: STL serialization failed: " << e.what() << "\n";
        return 2;
    }

    // Write output (file or stdout).
    try {
        if (outPath.empty()) {
            std::cout.write(stlBytes.data(), static_cast<std::streamsize>(stlBytes.size()));
            if (!std::cout.flush())
                throw std::runtime_error("write to stdout failed");
        } else {
            std::ofstream ofs(outPath, std::ios::binary | std::ios::trunc);
            if (!ofs)
                throw std::runtime_error("cannot open output file: " + outPath);
            ofs.write(stlBytes.data(), static_cast<std::streamsize>(stlBytes.size()));
            ofs.close();
            if (!ofs)
                throw std::runtime_error("write to '" + outPath + "' failed");
        }
    } catch (const std::exception &e) {
        std::cerr << "error: " << e.what() << "\n";
        return 2;
    }

    std::cerr << "extract: ";
    if (glb)
        std::cerr << glbReport.nodes << " node(s), " << glbReport.meshes
                  << " mesh(es), " << glbReport.materials << " material(s), "
                  << glbReport.textures << " texture(s), " << glbReport.lights
                  << " light(s), " << glbReport.cameras << " camera(s), "
                  << glbReport.animations << " animation(s), ";
    std::cerr << triCount << " triangle(s) written"
              << (outPath.empty() ? " (stdout)" : " to '" + outPath + "'") << "\n";
    return 0;
}

// cmdCanonicalize

int cmdCanonicalize(const std::vector<std::string> &args) {
    // x3d canonicalize <in> [-o out.x3d]
    static const char *kUsage =
        "usage: x3d canonicalize <input> [-o <output>]\n"
        "\n"
        "  Emit the X3D Canonical Form (X3DC14N) of a scene.\n"
        "\n"
        "  The canonical form is a deterministic, byte-stable XML serialization\n"
        "  suitable for diffing, deduplication, VCS storage, and signatures.\n"
        "  Input: any supported encoding (XML/ClassicVRML/VRML97/JSON; gzip OK).\n"
        "  Output: always X3DC14N XML (sorted attrs, single-quoted, DTD line,\n"
        "          minimal number format, 2-space indent).\n"
        "\n"
        "  -o <output>  write to file; stdout if omitted\n"
        "\n"
        "  Exit codes: 0 ok, 1 usage error, 2 parse/IO failure.\n";

    if (args.empty()) {
        std::cerr << kUsage;
        return 1;
    }

    std::string inPath;
    std::string outPath;

    for (int i = 0; i < static_cast<int>(args.size()); ++i) {
        const std::string &a = args[static_cast<size_t>(i)];
        if (a == "--help" || a == "-h") {
            std::cout << kUsage;
            return 0;
        } else if (a == "-o") {
            if (i + 1 >= static_cast<int>(args.size())) {
                std::cerr << "error: -o requires an argument\n" << kUsage;
                return 1;
            }
            if (!outPath.empty()) {
                std::cerr << "error: multiple output paths\n" << kUsage;
                return 1;
            }
            outPath = args[static_cast<size_t>(++i)];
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

    // Parse (any encoding).
    sdk::X3DDocument doc;
    try {
        doc = parseInput(inPath);
    } catch (const std::exception &e) {
        std::cerr << "error: failed to parse '" << inPath << "': " << e.what() << "\n";
        return 2;
    }
    surfaceWarnings(doc);

    // Serialize to canonical form.
    std::string output;
    try {
        sdk::CanonicalXmlWriter w;
        output = w.writeDocument(doc);
    } catch (const std::exception &e) {
        std::cerr << "error: canonicalization failed: " << e.what() << "\n";
        return 2;
    }

    // Write.
    try {
        writeOutput(outPath, output);
    } catch (const std::exception &e) {
        std::cerr << "error: " << e.what() << "\n";
        return 2;
    }

    return 0;
}

// cmdSim

namespace sim_cmd {

// Parse a --move 'x y z -> x y z over Ds' driver spec. Returns true on success.
struct MovePath {
  bool active = false;
  SFVec3f from{0, 0, 0};
  SFVec3f to{0, 0, 0};
  double durationSec = 0.0;
};

bool parseMove(const std::string &spec, MovePath &out, std::string &err) {
  // Grammar: <fx> <fy> <fz> -> <tx> <ty> <tz> over <Ds>
  // Tolerant tokenizer: split on whitespace, find "->" and "over".
  std::vector<std::string> toks;
  {
    std::string cur;
    for (char c : spec) {
      if (std::isspace(static_cast<unsigned char>(c))) {
        if (!cur.empty()) { toks.push_back(cur); cur.clear(); }
      } else {
        cur += c;
      }
    }
    if (!cur.empty()) toks.push_back(cur);
  }
  // Expect: f0 f1 f2 -> t0 t1 t2 over Ds  (11 tokens).
  auto arrow = std::find(toks.begin(), toks.end(), "->");
  auto over = std::find(toks.begin(), toks.end(), "over");
  if (arrow == toks.end() || over == toks.end() || arrow >= over) {
    err = "expected 'x y z -> x y z over Ds'";
    return false;
  }
  std::vector<std::string> fromToks(toks.begin(), arrow);
  std::vector<std::string> toToks(arrow + 1, over);
  std::vector<std::string> durToks(over + 1, toks.end());
  if (fromToks.size() != 3 || toToks.size() != 3 || durToks.size() != 1) {
    err = "expected 3 from-coords, 3 to-coords, 1 duration";
    return false;
  }
  try {
    out.from = {std::stof(fromToks[0]), std::stof(fromToks[1]), std::stof(fromToks[2])};
    out.to = {std::stof(toToks[0]), std::stof(toToks[1]), std::stof(toToks[2])};
    // strip a trailing 's' on the duration (e.g. "2s" or "2").
    std::string d = durToks[0];
    if (!d.empty() && (d.back() == 's' || d.back() == 'S')) d.pop_back();
    out.durationSec = std::stod(d);
  } catch (const std::exception &) {
    err = "non-numeric coordinate or duration";
    return false;
  }
  const float coords[] = {out.from.x, out.from.y, out.from.z, out.to.x, out.to.y, out.to.z};
  for (const float c : coords) {
    if (!std::isfinite(c)) {
      err = "coordinates must be finite";
      return false;
    }
  }
  if (!std::isfinite(out.durationSec) || out.durationSec < 0) {
    err = "duration must be a finite number >= 0";
    return false;
  }
  out.active = true;
  return true;
}

// JSON-escape (reuse json_out::escapeString idiom; local minimal copy is the
// same as json_out::escapeString — kept local to avoid coupling sim to that
// validate-specific namespace).
std::string jstr(const std::string &s) { return json_out::escapeString(s); }

}  // namespace sim_cmd

// Upper bound on simulated ticks (a day at the default 30 fps would be 2.6M);
// keeps tick numbers inside int and the trace allocation bounded.
constexpr long kMaxSimTicks = 1'000'000;

int cmdSim(const std::vector<std::string> &args) {
    // x3d sim <in> [--fps F] [--ticks N | --duration D] [--move '...']
    //         [--watch DEF.field ...] [--json]
    static const char *kUsage =
        "usage: x3d sim <input> [--fps F] [--ticks N | --duration D]\n"
        "               [--move 'x y z -> x y z over Ds'] [--watch DEF.field ...] [--json]\n"
        "               [--java] [--java-classpath CP]\n"
        "\n"
        "  Headless behavior simulation: drive the full event/behavior runtime\n"
        "  (TimeSensors, interpolators, event utilities, scripts, view-dependent\n"
        "  sensors) for N ticks and trace every field that changes per tick.\n"
        "\n"
        "  Drivers:\n"
        "    Time (always): tick at 1/fps from t=0; loop=true TimeSensors animate.\n"
        "    --move 'a -> b over Ds': sweep the viewer position linearly from a to\n"
        "      b over D seconds (drives ProximitySensor/VisibilitySensor/LOD/Billboard).\n"
        "\n"
        "  Options:\n"
        "    --fps F        ticks per second (default 30)\n"
        "    --ticks N      number of ticks (default 60, at most 1000000)\n"
        "    --duration D   seconds to simulate => N = round(D * F) (overrides --ticks)\n"
        "    --watch S      restrict the trace to field spec 'Node.field' (repeatable;\n"
        "                   a spec that names no traced field is a usage error)\n"
        "    --json         emit a machine trace: [{tick,t,changes:[{node,field,value}]}]\n"
        "    --java         run Java Scripts (url \"X.class\" or \"java:pkg.X\") in a JVM\n"
        "                   (needs a build with X3DRC and a JDK; java from JAVA_HOME or PATH)\n"
        "    --java-classpath CP  classes and jars for java: url entries (implies --java)\n"
        "\n"
        "  Node names: DEF name if present, else a stable '<Type>#<index>' id.\n"
        "  Each Script's log (load errors and Browser.print output) goes to stderr\n"
        "  as 'script <name> (load|tick N): <line>'. For pointer, key and event\n"
        "  input, use 'x3d run'.\n"
        "\n"
        "  Exit codes: 0 ok, 1 usage error, 2 parse/IO failure.\n";

    if (args.empty()) {
        std::cerr << kUsage;
        return 1;
    }

    std::string inPath;
    double fps = 30.0;
    long ticks = 60;
    bool ticksFromDuration = false;
    double duration = 0.0;
    bool jsonMode = false;
    std::string moveSpec;
    std::vector<std::string> watch;
    bool java = false;
    std::string javaClasspath;

    for (int i = 0; i < static_cast<int>(args.size()); ++i) {
        const std::string &a = args[static_cast<size_t>(i)];
        auto needArg = [&](const char *flag) -> bool {
            if (i + 1 >= static_cast<int>(args.size())) {
                std::cerr << "error: " << flag << " requires an argument\n" << kUsage;
                return false;
            }
            return true;
        };
        if (a == "--help" || a == "-h") {
            std::cout << kUsage;
            return 0;
        } else if (a == "--fps") {
            if (!needArg("--fps")) return 1;
            try { fps = std::stod(args[static_cast<size_t>(++i)]); }
            catch (const std::exception &) { std::cerr << "error: --fps must be numeric\n"; return 1; }
            if (!std::isfinite(fps) || fps <= 0) { std::cerr << "error: --fps must be a finite number > 0\n"; return 1; }
        } else if (a == "--ticks") {
            if (!needArg("--ticks")) return 1;
            try { ticks = std::stol(args[static_cast<size_t>(++i)]); }
            catch (const std::exception &) { std::cerr << "error: --ticks must be an integer\n"; return 1; }
            if (ticks < 0 || ticks > kMaxSimTicks) {
                std::cerr << "error: --ticks must be from 0 to " << kMaxSimTicks << "\n";
                return 1;
            }
        } else if (a == "--duration") {
            if (!needArg("--duration")) return 1;
            try { duration = std::stod(args[static_cast<size_t>(++i)]); }
            catch (const std::exception &) { std::cerr << "error: --duration must be numeric\n"; return 1; }
            if (!std::isfinite(duration) || duration < 0) { std::cerr << "error: --duration must be a finite number >= 0\n"; return 1; }
            ticksFromDuration = true;
        } else if (a == "--move") {
            if (!needArg("--move")) return 1;
            moveSpec = args[static_cast<size_t>(++i)];
        } else if (a == "--watch") {
            if (!needArg("--watch")) return 1;
            watch.push_back(args[static_cast<size_t>(++i)]);
        } else if (a == "--json") {
            jsonMode = true;
        } else if (a == "--java") {
            java = true;
        } else if (a == "--java-classpath") {
            if (!needArg("--java-classpath")) return 1;
            javaClasspath = args[static_cast<size_t>(++i)];
            java = true;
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
    if (ticksFromDuration) {
        const double n = std::round(duration * fps);
        if (!(n <= static_cast<double>(kMaxSimTicks))) {
            std::cerr << "error: --duration * --fps exceeds " << kMaxSimTicks << " ticks\n";
            return 1;
        }
        ticks = static_cast<long>(n);
    }
    // Every tick time k/fps must be finite: a tiny --fps overflows them to inf,
    // which neither the runtime nor the JSON trace can carry.
    const double dt = 1.0 / fps;
    if (!std::isfinite(dt) ||
        !std::isfinite(static_cast<double>(ticks > 0 ? ticks - 1 : 0) * dt)) {
        std::cerr << "error: --fps is too small: tick times overflow\n";
        return 1;
    }

    // Parse the --move driver spec, if any.
    sim_cmd::MovePath move;
    if (!moveSpec.empty()) {
        std::string err;
        if (!sim_cmd::parseMove(moveSpec, move, err)) {
            std::cerr << "error: bad --move spec: " << err << "\n" << kUsage;
            return 1;
        }
    }

    // Parse the scene
    sdk::X3DDocument doc;
    try {
        doc = parseInput(inPath);
    } catch (const std::exception &e) {
        std::cerr << "error: failed to parse '" << inPath << "': " << e.what() << "\n";
        return 2;
    }
    surfaceWarnings(doc);

    // Wire the full behavior runtime
    sdk::X3DExecutionContext ctx;
    x3d::sim::RuntimeWiring wiring;
    x3d::sim::RuntimeOptions runtimeOptions;
    // Script and LoadSensor urls resolve against the input file's directory.
    runtimeOptions.resourceDir = std::filesystem::absolute(inPath).parent_path().string();
    runtimeOptions.document = &doc;
#ifdef X3D_SIM_HAVE_JAVA
    if (java) {
        x3d::x3drc::ScriptHostOptions host;
        host.command = x3d::x3drc::javaHostCommand(
            std::string(X3DRC_JAVA_HOST_JAR) + (javaClasspath.empty() ? "" : ":" + javaClasspath));
        host.scene = &doc.scene;
        host.document = &doc;
        host.resolver = x3d::runtime::io::file::makeFileResolver(runtimeOptions.resourceDir);
        host.log = [](const std::string &line) { std::cerr << "note: java: " << line << "\n"; };
        runtimeOptions.extraScriptEngines.push_back(
            std::make_shared<x3d::x3drc::ProxyScriptEngine>(std::move(host)));
    }
#else
    if (java) {
        std::cerr << "error: this x3d was built without the Java Script host "
                     "(configure with X3D_CPP_BUILD_X3DRC=ON and a JDK 17+)\n";
        return 1;
    }
#endif
    try {
        ctx.buildSceneGraph(doc.scene);
        ctx.buildFrom(doc.scene);
        wiring = x3d::sim::attachFullRuntime(doc.scene, ctx, runtimeOptions);
    } catch (const std::exception &e) {
        std::cerr << "error: failed to build runtime: " << e.what() << "\n";
        return 2;
    }
    if (!wiring.scriptEngineLinked)
        std::cerr << "note: no script engine linked in this build — Script nodes "
                     "are inert (not a failure)\n";
    else if (wiring.scriptsEnrolled > 0)
        std::cerr << "note: enrolled " << wiring.scriptsEnrolled
                  << " Script node(s)\n";

    // Build the tracer
    // A failure in buildNodeIndex must yield exit 2 + clean stderr, not an
    // unhandled exception. Returned (not std::exit) so destructors run.
    std::optional<x3d::sim::FieldTracer> tracer;
    try {
        tracer.emplace(doc.scene, watch);
    } catch (const std::exception &e) {
        std::cerr << "error: failed to build field tracer: " << e.what() << "\n";
        return 2;
    }

    // Each Script's log (load errors and Browser.print output) goes to stderr
    // as it grows, one line per message.
    struct ScriptLog {
        x3d::nodes::Script *script;
        std::string name;
        std::size_t printed = 0;
    };
    std::vector<ScriptLog> scriptLogs;
    if (wiring.scripts) {
        x3d::runtime::detail::forEachNode(doc.scene, [&](x3d::nodes::X3DNode *n) {
            if (auto *s = dynamic_cast<x3d::nodes::Script *>(n)) {
                std::string name = tracer->nameOf(n);
                scriptLogs.push_back({s, name.empty() ? std::string("Script") : name});
            }
        });
    }
    auto drainScriptLogs = [&](const char *when) {
        for (auto &sl : scriptLogs) {
            const auto *sai = wiring.scripts->saiFor(sl.script);
            if (!sai || sai->log().size() <= sl.printed) continue;
            std::string_view text(sai->log());
            text.remove_prefix(sl.printed);
            sl.printed = sai->log().size();
            while (!text.empty()) {
                const auto nl = text.find('\n');
                const std::string_view line = text.substr(0, nl);
                std::cerr << "script " << printable(sl.name) << " (" << when
                          << "): " << printable(std::string(line)) << "\n";
                if (nl == std::string_view::npos) break;
                text.remove_prefix(nl + 1);
            }
        }
    };

    // Tick loop
    std::vector<x3d::sim::TickTrace> traces;

    auto applyMove = [&](double t) {
        if (!move.active) return;
        double frac = (move.durationSec > 0.0)
                          ? std::min(1.0, std::max(0.0, t / move.durationSec))
                          : 1.0;
        SFVec3f p{
            move.from.x + (move.to.x - move.from.x) * static_cast<float>(frac),
            move.from.y + (move.to.y - move.from.y) * static_cast<float>(frac),
            move.from.z + (move.to.z - move.from.z) * static_cast<float>(frac)};
        // Drive the viewer via the head-pose seam; cameraWorldPosition() advances,
        // so ViewDependentSystem evaluates Proximity/Visibility/LOD against it.
        ctx.setHeadPose(p, SFRotation{0, 0, 1, 0});
    };

    try {
        // Baseline at t=0 BEFORE the first tick so tick 0's deltas reflect what
        // the first tick produced (initial sensor activations, fraction=0, ...).
        traces.reserve(static_cast<size_t>(ticks));
        applyMove(0.0);
        tracer->baseline();
        drainScriptLogs("load");
        // A --watch spec that names no traced field would print an empty trace.
        if (!watch.empty()) {
            std::set<std::string> traced;
            for (const auto &v : tracer->values()) traced.insert(v.node + "." + v.field);
            for (const auto &w : watch) {
                if (!traced.count(w)) {
                    std::cerr << "error: --watch '" << printable(w)
                              << "' names no traced field; expected 'Node.field' with a DEF "
                                 "name or '<Type>#<index>' id\n";
                    return 1;
                }
            }
        }
        for (long k = 0; k < ticks; ++k) {
            const double t = static_cast<double>(k) * dt;
            applyMove(t);
            ctx.tick(t);
            traces.push_back(tracer->diff(static_cast<int>(k), t));
            drainScriptLogs(("tick " + std::to_string(k)).c_str());
        }
    } catch (const std::exception &e) {
        std::cerr << "error: simulation failed: " << e.what() << "\n";
        return 2;
    }

    // Emit the trace
    if (jsonMode) {
        std::string s;
        s += "[\n";
        for (size_t ti = 0; ti < traces.size(); ++ti) {
            const auto &tr = traces[ti];
            s += "  {\"tick\": " + std::to_string(tr.tick);
            // Fixed 6-decimal time so the JSON is byte-stable across platforms.
            char tbuf[32];
            std::snprintf(tbuf, sizeof(tbuf), "%.6f", tr.t);
            s += ", \"t\": " + std::string(tbuf) + ", \"changes\": [";
            for (size_t ci = 0; ci < tr.changes.size(); ++ci) {
                const auto &c = tr.changes[ci];
                s += "{\"node\": " + sim_cmd::jstr(c.node) +
                     ", \"field\": " + sim_cmd::jstr(c.field) +
                     ", \"value\": " + sim_cmd::jstr(c.value) + "}";
                if (ci + 1 < tr.changes.size()) s += ", ";
            }
            s += "]}";
            if (ti + 1 < traces.size()) s += ",";
            s += "\n";
        }
        s += "]\n";
        std::cout << s;
    } else {
        // Scene-derived text goes through printable().
        if (std::all_of(traces.begin(), traces.end(),
                        [](const auto &tr) { return tr.changes.empty(); }))
            std::cerr << "note: no traced field changed in " << traces.size() << " tick(s)\n";
        for (const auto &tr : traces) {
            if (tr.changes.empty()) continue;
            char tbuf[32];
            std::snprintf(tbuf, sizeof(tbuf), "%.4f", tr.t);
            std::cout << "tick " << tr.tick << " (t=" << tbuf << "):\n";
            for (const auto &c : tr.changes)
                std::cout << "  " << printable(c.node) << "." << printable(c.field) << " = "
                          << printable(c.value) << "\n";
        }
    }

    return flushStdout() ? 0 : 2;
}

// import

int cmdImport(const std::vector<std::string> &args) {
    namespace imp = x3d::runtime::importer;
    static const char *kUsage =
        "usage: x3d import <model> -o <output> [options]\n"
        "       x3d import --list-backends\n"
        "\n"
        "  Import a model (glTF .gltf/.glb; BVH .bvh; OBJ, FBX, Collada, PLY, STL, 3DS, ...\n"
        "  with the Assimp backend; USD .usda/.usdc/.usdz with the USD backend) as an\n"
        "  X3D document. Textures are written once each, named by content hash,\n"
        "  to <assets-dir>/assets/ and referenced relative to the output.\n"
        "\n"
        "  -o <output>         output file; the encoding follows its extension\n"
        "                      (.x3d XML, .x3dv ClassicVRML, .json JSON)\n"
        "  -f xml|vrml|json    output encoding (needed when writing to stdout)\n"
        "  --assets-dir <dir>  where assets/ goes (default: the output's directory)\n"
        "  --texture-root <dir> read external textures only inside <dir>\n"
        "                      (default: the model's directory)\n"
        "  --no-textures       write no images and no ImageTexture nodes\n"
        "  --recompress        re-encode PNG and JPEG images as PNG too\n"
        "  --profile <p>       auto (default: the smallest profile that fits),\n"
        "                      interchange, interactive, immersive or full\n"
        "  --backend <name>    force a backend (see --list-backends)\n"
        "  --bvh-unit <unit>   BVH length unit: m, cm (default), mm, in or ft\n"
        "  --hanim             map skeleton joint names and normalize humanoid frames\n"
        "  --autoplay <which>  first (default), all or none: which animations start\n"
        "                      enabled\n"
        "  --samples <n>       samples per key interval for CUBICSPLINE curves (8)\n"
        "  --emit-glsl <dir>   also write one UsdPreviewSurface fragment shader per\n"
        "                      material to <dir>\n"
        "  --verify            re-read the written document and check it\n"
        "  --stats             print what was imported to stderr\n"
        "\n"
        "  Exit codes: 0 ok, 1 usage error, 2 import/IO failure, 3 --verify found issues.\n";

    imp::BackendRegistry registry = importBackends();

    if (args.empty()) {
        std::cerr << kUsage;
        return 1;
    }
    if (args[0] == "--list-backends") {
        for (const auto &b : registry.backends()) {
            std::cout << b.name << ":";
            for (const auto &e : b.extensions) std::cout << " " << e;
            std::cout << "\n";
        }
        return 0;
    }

    std::string inPath, outPath, fmtFlag, assetsDir, profileFlag = "auto", glslDir;
    imp::ImportOptions opts;
    bool verify = false, stats = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string &a = args[i];
        auto value = [&](std::string &dst) {
            if (i + 1 >= args.size()) {
                std::cerr << "error: " << a << " requires an argument\n" << kUsage;
                return false;
            }
            dst = args[++i];
            return true;
        };
        std::string v;
        if (a == "--help" || a == "-h") {
            std::cout << kUsage;
            return 0;
        } else if (a == "-o") {
            if (!outPath.empty()) {
                std::cerr << "error: multiple output paths\n" << kUsage;
                return 1;
            }
            if (!value(outPath)) return 1;
        } else if (a == "-f") {
            if (!value(fmtFlag)) return 1;
        } else if (a == "--assets-dir") {
            if (!value(assetsDir)) return 1;
        } else if (a == "--texture-root") {
            if (!value(opts.textureRoot)) return 1;
        } else if (a == "--no-textures") {
            opts.textures = false;
        } else if (a == "--recompress") {
            opts.recompress = true;
        } else if (a == "--profile") {
            if (!value(profileFlag)) return 1;
            profileFlag = toLower(profileFlag);
        } else if (a == "--backend") {
            if (!value(opts.backend)) return 1;
        } else if (a == "--bvh-unit") {
            if (!value(v)) return 1;
            v = toLower(v);
            if (v == "m") opts.bvhMetresPerUnit = 1;
            else if (v == "cm") opts.bvhMetresPerUnit = 0.01;
            else if (v == "mm") opts.bvhMetresPerUnit = 0.001;
            else if (v == "in") opts.bvhMetresPerUnit = 0.0254;
            else if (v == "ft") opts.bvhMetresPerUnit = 0.3048;
            else {
                std::cerr << "error: --bvh-unit takes m, cm, mm, in or ft\n";
                return 1;
            }
        } else if (a == "--hanim") {
            opts.hanim = true;
        } else if (a == "--autoplay") {
            if (!value(v)) return 1;
            v = toLower(v);
            if (v == "first") opts.autoplay = imp::Autoplay::First;
            else if (v == "all") opts.autoplay = imp::Autoplay::All;
            else if (v == "none") opts.autoplay = imp::Autoplay::None;
            else {
                std::cerr << "error: --autoplay takes first, all or none\n";
                return 1;
            }
        } else if (a == "--samples") {
            if (!value(v)) return 1;
            try {
                opts.samplesPerInterval = std::stoi(v);
            } catch (const std::exception &) {
                opts.samplesPerInterval = 0;
            }
            if (opts.samplesPerInterval < 1) {
                std::cerr << "error: --samples takes a positive integer\n";
                return 1;
            }
        } else if (a == "--emit-glsl") {
            if (!value(glslDir)) return 1;
        } else if (a == "--verify") {
            verify = true;
        } else if (a == "--stats") {
            stats = true;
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
        std::cerr << "error: missing input model\n" << kUsage;
        return 1;
    }

    OutFmt fmt = OutFmt::Unknown;
    if (!fmtFlag.empty()) {
        fmt = fmtFromFlag(fmtFlag);
        if (fmt == OutFmt::Unknown) {
            std::cerr << "error: unknown format '" << fmtFlag << "'; use xml, vrml, or json\n";
            return 1;
        }
    } else if (!outPath.empty()) {
        fmt = fmtFromExt(ext(outPath));
        if (ext(outPath) == ".wrl") {
            // The import writers produce X3D; a .wrl file would hold an X3D
            // ClassicVRML header that VRML97 readers reject.
            std::cerr << "error: import writes X3D; use .x3d, .x3dv or .json, then "
                         "'x3d convert' for VRML97 .wrl\n";
            return 1;
        }
        if (fmt == OutFmt::Unknown) {
            std::cerr << "error: cannot infer output format from extension '" << ext(outPath)
                      << "'; use -f xml|vrml|json\n";
            return 1;
        }
    } else {
        std::cerr << "error: cannot infer output format; use -o <file> or -f xml|vrml|json\n";
        return 1;
    }

    std::optional<sdk::Profile> forced;
    if (profileFlag == "interchange") forced = sdk::Profile::Interchange;
    else if (profileFlag == "interactive") forced = sdk::Profile::Interactive;
    else if (profileFlag == "immersive") forced = sdk::Profile::Immersive;
    else if (profileFlag == "full") forced = sdk::Profile::Full;
    else if (profileFlag != "auto") {
        std::cerr << "error: --profile takes auto, interchange, interactive, immersive or full\n";
        return 1;
    }

    opts.outputPath = outPath;
    opts.assetsRoot = assetsDir;
#ifdef X3D_IMPORT_HAVE_STB
    opts.decoder = x3d::runtime::io::stb::makeStbTextureResolver();
#elif defined(X3D_IMPORT_HAVE_KTX2)
    opts.decoder = x3d::runtime::io::ktx2::makeKtx2TextureResolver();
#endif

    imp::ImportResult r;
    try {
        r = imp::importFile(inPath, opts, registry);
    } catch (const std::exception &e) {
        std::cerr << "error: import of '" << inPath << "' failed: " << e.what() << "\n";
        return 2;
    }
    for (const auto &w : r.report.warnings) std::cerr << "warning: " << r.report.backend << ": " << w << "\n";
    for (const auto &w : r.report.emit.warnings) std::cerr << "warning: emit: " << w << "\n";
    for (const auto &k : r.report.textures.missing) std::cerr << "warning: texture not found: " << k << "\n";
    for (const auto &k : r.report.textures.failed) std::cerr << "warning: texture not written: " << k << "\n";
    for (const auto &k : r.report.textures.notWebSafe)
        std::cerr << "warning: texture copied without conversion (no decoder): " << k << "\n";

    // The narrowest general-purpose profile (Interchange, Interactive,
    // Immersive, Full) that holds every node, unless one was forced.
    if (forced) {
        r.document.profile = *forced;
    } else {
        static constexpr sdk::Profile kGeneral[] = {sdk::Profile::Interchange,
                                                    sdk::Profile::Interactive,
                                                    sdk::Profile::Immersive};
        r.document.profile =
            sdk::fittingProfile(r.document.scene, kGeneral).value_or(sdk::Profile::Full);
    }
    r.document.profileRaw.clear();
    for (const auto &s : sdk::profileShortfalls(r.document.scene, r.document.profile))
        std::cerr << "warning: profile " << x3d::runtime::toString(r.document.profile)
                  << " does not include " << s.component << " level " << s.level << "\n";

    std::string output;
    try {
        switch (fmt) {
            case OutFmt::XML: output = sdk::XmlWriter{}.writeDocument(r.document); break;
            case OutFmt::ClassicVRML: output = sdk::VrmlWriter{}.writeDocument(r.document); break;
            case OutFmt::JSON: output = sdk::JsonWriter{}.writeDocument(r.document); break;
            default: return 2;
        }
        // The output directory is created only once the import succeeded.
        if (!outPath.empty()) {
            const fs::path parent = fs::path(outPath).parent_path();
            if (!parent.empty()) fs::create_directories(parent);
        }
        writeOutput(outPath, output);
    } catch (const std::exception &e) {
        std::cerr << "error: " << e.what() << "\n";
        return 2;
    }

    if (!glslDir.empty()) {
        try {
            fs::create_directories(glslDir);
            std::set<std::string> used;
            for (std::size_t i = 0; i < r.scene.materials.size(); ++i) {
                std::string name = r.scene.materials[i].name;
                for (char &c : name)
                    if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') c = '_';
                if (name.empty()) name = "material";
                std::string file = name;
                for (int k = 1; used.count(file); ++k) file = name + "_" + std::to_string(k);
                used.insert(file);
                writeOutput((fs::path(glslDir) / (file + ".frag")).string(),
                            imp::materialGlsl(r.scene.materials[i]));
            }
        } catch (const std::exception &e) {
            std::cerr << "error: --emit-glsl: " << e.what() << "\n";
            return 2;
        }
    }

    if (stats) {
        const auto &e = r.report.emit;
        const auto &t = r.report.textures;
        std::cerr << "backend: " << r.report.backend << "\n"
                  << "profile: " << x3d::runtime::toString(r.document.profile) << "\n"
                  << "transforms: " << e.transforms << "\n"
                  << "shapes: " << e.shapes << "\n"
                  << "materials: " << e.materials << "\n"
                  << "textures: " << e.textures << " nodes, " << t.written << " files ("
                  << t.deduplicated << " reused, " << t.reencoded << " re-encoded)\n"
                  << "viewpoints: " << e.viewpoints << "\n"
                  << "lights: " << e.lights << "\n"
                  << "humanoids: " << e.humanoids << " (" << e.joints << " joints)\n"
                  << "animations: " << e.timeSensors << " (" << e.interpolators << " interpolators, "
                  << e.routes << " routes)\n";
    }

    if (verify) {
        std::vector<sdk::Diagnostic> diags;
        try {
            const sdk::Encoding enc = fmt == OutFmt::XML           ? sdk::Encoding::XML
                                      : fmt == OutFmt::ClassicVRML ? sdk::Encoding::ClassicVRML
                                                                   : sdk::Encoding::JSON;
            sdk::X3DDocument back = sdk::parseDocument(output, enc);
            diags = sdk::validate(back, {.routes = true, .hanim = false, .profile = false,
                                         .defNames = false})
                        .diagnostics;
        } catch (const std::exception &e) {
            std::cerr << "verify: the written document does not parse: " << e.what() << "\n";
            return 3;
        }
        for (const auto &d : diags)
            std::cerr << "verify: " << sdk::severityName(d.severity) << ": "
                      << sdk::categoryName(d.category) << ": " << d.message << "\n";
        if (!diags.empty()) return 3;
    }
    return 0;
}

// run

int cmdRun(const std::vector<std::string> &args) { return x3d::scene_run::run(args); }

// view

int cmdView(const std::vector<std::string> &args) { return x3d::view::run(args, validateJson); }

// top-level dispatch

static const SubCmd kCmds[] = {
    {"convert",     "Convert an X3D scene between encodings",       cmdConvert},
    {"validate",    "Validate an X3D scene and report diagnostics", cmdValidate},
    {"extract",     "Export X3D geometry to binary STL or glTF (.glb)", cmdExtract},
    {"import",      "Import a glTF/BVH/OBJ/FBX/USD model as X3D",    cmdImport},
    {"canonicalize","Emit the X3D Canonical Form (X3DC14N)",        cmdCanonicalize},
    // sim: headless behavior simulation / field-change trace
    {"sim",         "Headless behavior simulation + field-change trace", cmdSim},
    {"run",         "Run a scene under a scripted input scenario (JSON)", cmdRun},
    {"view",        "Serve a scene to the browser viewer and reload it on save", cmdView},
};

static const char *kTopUsage =
    "x3d — X3D scene tool\n"
    "\n"
    "usage: x3d <subcommand> [args]\n"
    "       x3d --help\n"
    "       x3d <subcommand> --help\n"
    "\n"
    "subcommands:\n"
    "  convert      Convert an X3D scene between encodings\n"
    "  validate     Validate an X3D scene and report diagnostics\n"
    "  extract      Export X3D geometry to binary STL or glTF (.glb)\n"
    "  import       Import a glTF/BVH/OBJ/FBX/USD model as X3D\n"
    "  canonicalize Emit the X3D Canonical Form (X3DC14N)\n"
    "  sim          Headless behavior simulation + field-change trace\n"
    "  run          Run a scene under a scripted input scenario (JSON)\n"
    "  view         Serve a scene to the browser viewer and reload it on save\n"
    "\n"
    "Run 'x3d <subcommand> --help' for subcommand-specific usage.\n";

}  // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        std::cerr << kTopUsage;
        return 1;
    }

    const std::string sub = argv[1];

    if (sub == "--help" || sub == "-h") {
        std::cout << kTopUsage;
        return 0;
    }

    // Build args tail (argv[2..]).
    std::vector<std::string> tail;
    tail.reserve(static_cast<size_t>(argc - 2));
    for (int i = 2; i < argc; ++i)
        tail.emplace_back(argv[i]);

    // Dispatch.
    for (const auto &cmd : kCmds) {
        if (cmd.name == sub)
            return cmd.run(tail);
    }

    std::cerr << "error: unknown subcommand '" << sub << "'\n" << kTopUsage;
    return 1;
}
