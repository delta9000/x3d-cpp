#include "detail.hpp"

#include "x3d/document.hpp"

#include <cassert>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace x3d::cli {

using detail::ext;
using detail::fmtFromExt;
using detail::fmtFromFlag;
using detail::OutFmt;
using detail::parseInput;
using detail::surfaceWarnings;
using detail::toLower;
using detail::writeOutput;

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

} // namespace x3d::cli
