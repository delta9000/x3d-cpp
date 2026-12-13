#include "detail.hpp"

#include "x3d/document.hpp"

#include <exception>
#include <iostream>

namespace x3d::cli {

using detail::parseInput;
using detail::surfaceWarnings;
using detail::writeOutput;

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

} // namespace x3d::cli
