#include "../cli_args.hpp"
#include "../cli_report.hpp"
#include "detail.hpp"
#include "loss_report.hpp"

#include "FieldRead.hpp"
#include "x3d/document.hpp"
#include "x3d/nodes/Inline.hpp"

#include <algorithm>
#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace x3d::cli {

using detail::ext;
using detail::fmtFromExt;
using detail::fmtFromFlag;
using detail::OutFmt;
using detail::loadInput;
using detail::toLower;
using detail::writeOutput;

namespace {

// Conversion does not follow Inline urls: say which still name VRML files,
// which some X3D browsers do not read.
void noteVrmlLinks(const sdk::Scene &scene) {
    std::vector<const sdk::X3DNode *> stack;
    for (const auto &root : scene.rootNodes)
        if (root) stack.push_back(root.get());
    std::reverse(stack.begin(), stack.end());
    std::unordered_set<const sdk::X3DNode *> seen;
    while (!stack.empty()) {
        const sdk::X3DNode &node = *stack.back();
        stack.pop_back();
        if (!seen.insert(&node).second) continue;
        if (const auto *link = dynamic_cast<const x3d::nodes::Inline *>(&node)) {
            for (const auto &url : link->getUrl()) {
                const std::string extension = ext(url.substr(0, url.find_first_of("?#")));
                if (extension != ".wrl" && extension != ".wrz") continue;
                std::cerr << "note: Inline.url still names a VRML file: " << printable(url);
                if (link->sourceLine()) std::cerr << " (line " << link->sourceLine() << ")";
                std::cerr << "\n";
            }
        }
        const auto first = static_cast<std::ptrdiff_t>(stack.size());
        x3d::runtime::forEachChildNode(node, [&](const auto &, const auto &child) {
            if (child) stack.push_back(child.get());
        });
        std::reverse(stack.begin() + first, stack.end());
    }
}

} // namespace

int cmdConvert(const std::vector<std::string> &args) {
    static const char *kUsage =
        "usage: x3d convert <input> [<output> | -o <output>] [-f xml|vrml|vrml97|json]\n"
        "                   [--precision N] [--allow-lossy] [--report <file>]\n"
        "                   [--fail-on-loss]\n"
        "\n"
        "  Convert an X3D scene between encodings.\n"
        "\n"
        "  <input> is X3D XML, ClassicVRML, VRML97 or X3D JSON, plain or gzipped\n"
        "  (.x3dz, .x3dvz, .wrz); the encoding is detected.\n"
        "\n"
        "  The output encoding follows the output file's extension:\n"
        "    .x3d   X3D XML               -f xml\n"
        "    .x3dv  X3D ClassicVRML       -f vrml\n"
        "    .x3dj  X3D JSON (or .json)   -f json\n"
        "    .wrl   VRML97                -f vrml97\n"
        "\n"
        "  Options:\n"
        "    -o <output>      output file; '-', or no output file, is stdout (needs -f)\n"
        "    -f <format>      output encoding, whatever the extension\n"
        "    --precision N    round floating-point fields to N significant digits (1-17)\n"
        "    --allow-lossy    write the output even when content is lost\n"
        "    --report <file>  write what was lost as JSON ('-' is stdout), also when the\n"
        "                     conversion fails\n"
        "    --fail-on-loss   exit 4 when more than metadata was dropped; the output\n"
        "                     is still written\n"
        "\n"
        "  A conversion that would lose content (unknown nodes or fields, input skipped\n"
        "  while recovering from bad syntax) stops before it writes, unless\n"
        "  --allow-lossy is given. What else VRML97 cannot hold is a warning, and an exit 4\n"
        "  with --fail-on-loss. Warnings go to stderr.\n"
        "\n"
        "  Exit codes: 0 ok, 1 usage error, 2 parse or IO failure, 4 content would be\n"
        "  lost, or was dropped (with --fail-on-loss).\n";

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
    std::string outPath;
    std::string fmtFlag;
    std::string precision;
    sdk::WriterOptions options;
    bool allowLossy = false;
    LossReport losses("convert");
    while (a.next()) {
        if (a.output("-o", outPath) || a.value("-f", fmtFlag) || losses.option(a)) continue;
        if (a.value("--precision", precision))
            options.significantDigits = parseInteger("--precision", precision, 1, 17);
        else if (a.flag("--allow-lossy")) allowLossy = true;
        else if (inPath.empty()) a.input(inPath);
        else a.setOutput(a.positional(), outPath);
    }
    if (inPath.empty()) throw UsageError("missing input file");

    // Resolve output format.
    OutFmt fmt = OutFmt::Unknown;
    if (!fmtFlag.empty()) {
        fmt = toLower(fmtFlag) == "vrml97" ? OutFmt::VRML97 : fmtFromFlag(fmtFlag);
        if (fmt == OutFmt::Unknown)
            throw UsageError("unknown format '" + fmtFlag + "'; use xml, vrml, vrml97 or json");
    } else if (outPath.empty()) {
        throw UsageError("writing to stdout needs -f xml|vrml|vrml97|json");
    } else {
        const auto extension = ext(outPath);
        fmt = extension == ".wrl" ? OutFmt::VRML97 : fmtFromExt(extension);
        if (fmt == OutFmt::Unknown)
            throw UsageError("cannot tell the output format from '" + outPath +
                             "'; use a .x3d, .x3dv, .wrl, .x3dj or .json name, or pass "
                             "-f xml|vrml|vrml97|json");
    }

    return losses.run(inPath, outPath, [&]() -> int {
    // Parse.
    sdk::X3DDocument doc = loadInput(inPath);
    printWarnings(doc, std::cerr);
    // With --allow-lossy the VRML97 writer names the unknown nodes it omits.
    losses.addReaderLosses(doc, fmt != OutFmt::VRML97 || allowLossy);

    // XML, ClassicVRML and JSON retain opaque unknown nodes; VRML97 cannot.
    // A reader may also already have discarded unknown content: an unknown
    // node or field, or input skipped while recovering from bad syntax. Fail
    // before opening the output file so a rejected conversion cannot
    // truncate it.
    const auto refuse = [&](const std::string &error) {
        std::cerr << "error: " << error << "; use --allow-lossy to permit this loss\n";
        losses.setError(error);
        return kExitLoss;
    };
    using ReaderKind = x3d::runtime::ReaderWarning::Kind;
    for (const auto &w : doc.readerWarnings) {
        if (allowLossy) break;
        if (w.kind == ReaderKind::UnknownNode && (!w.preserved || fmt == OutFmt::VRML97)) {
            return refuse("conversion would lose unknown-node content");
        }
        if ((w.kind == ReaderKind::UnknownField || w.kind == ReaderKind::Syntax) &&
            !w.preserved) {
            return refuse("conversion would lose content the reader discarded (" +
                          printable(w.detail) + ")");
        }
    }

    // Serialize.
    std::string output;
    switch (fmt) {
        case OutFmt::XML: output = sdk::XmlWriter(options).writeDocument(doc); break;
        case OutFmt::ClassicVRML: output = sdk::VrmlWriter(options).writeDocument(doc); break;
        case OutFmt::JSON: output = sdk::JsonWriter(options).writeDocument(doc); break;
        case OutFmt::VRML97: {
            sdk::Vrml97Writer w(options);
            output = w.writeDocument(doc);
            for (const auto &warning : w.warnings()) {
                std::cerr << "warning: vrml97: " << printable(warning.message) << "\n";
                using Kind = x3d::codec::Vrml97WriteWarning::Kind;
                Loss loss{.content = warning.kind == Kind::Metadata           ? "metadata"
                                     : warning.kind == Kind::UnsupportedField ? "field"
                                     : warning.kind == Kind::UnsupportedRoute ? "route"
                                     : warning.kind == Kind::UnsupportedNode  ? "node"
                                                                              : "statement",
                          .message = warning.message};
                if (!warning.nodeType.empty())
                    loss.nodes.push_back({.type = warning.nodeType, .def = warning.defName});
                losses.add(std::move(loss));
            }
            break;
        }
        case OutFmt::Unknown: throw std::logic_error("no output format"); // resolved above
    }
    writeOutput(outPath, output);
    if (fmt != OutFmt::VRML97) noteVrmlLinks(doc.scene);
    return 0;
    });
}

} // namespace x3d::cli
