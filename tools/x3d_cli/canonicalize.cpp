#include "../cli_args.hpp"
#include "../cli_report.hpp"
#include "detail.hpp"

#include "x3d/document.hpp"

#include <iostream>

namespace x3d::cli {

using detail::loadInput;
using detail::writeOutput;

int cmdCanonicalize(const std::vector<std::string> &args) {
    // x3d canonicalize <in> [-o out.x3d]
    static const char *kUsage =
        "usage: x3d canonicalize <input> [-o <output>]\n"
        "\n"
        "  Write a scene in X3D Canonical Form (X3DC14N): the same scene always gives\n"
        "  the same bytes, for diffs, deduplication, version control and signatures.\n"
        "\n"
        "  <input> is any encoding 'x3d convert' reads. The output is always XML, with\n"
        "  sorted single-quoted attributes, a DOCTYPE, the shortest number format and\n"
        "  two-space indentation.\n"
        "\n"
        "  Options:\n"
        "    -o <output>    output file; '-', or no -o, is stdout\n"
        "\n"
        "  Content the reader cannot keep, such as an unknown field, is a warning and does\n"
        "  not stop the command. 'x3d convert -f xml' stops there.\n"
        "\n"
        "  Exit codes: 0 ok, 1 usage error, 2 parse or IO failure.\n";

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
    while (a.next())
        if (!a.output("-o", outPath)) a.input(inPath);
    if (inPath.empty()) throw UsageError("missing input file");

    // Parse (any encoding).
    sdk::X3DDocument doc = loadInput(inPath);
    printWarnings(doc, std::cerr);

    writeOutput(outPath, sdk::CanonicalXmlWriter{}.writeDocument(doc));
    return 0;
}

} // namespace x3d::cli
