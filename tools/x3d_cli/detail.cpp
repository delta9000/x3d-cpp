// Shared option normalization, scene loading, and CLI output.
#include "detail.hpp"

#include "x3d/import.hpp"
#ifdef X3D_IMPORT_HAVE_ASSIMP
#include "AssimpSource.hpp"
#endif
#ifdef X3D_IMPORT_HAVE_USD
#include "UsdSource.hpp"
#endif

#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

#ifdef _WIN32
#include <io.h>
#include <stdio.h>
#else
#include <unistd.h>
#endif

namespace x3d::cli::detail {

namespace fs = std::filesystem;

std::string toLower(std::string s) {
    for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Returns the lower-cased extension including the dot, e.g. ".x3d".
std::string ext(const std::string &path) {
    return toLower(fs::path(path).extension().string());
}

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

bool stdoutIsTerminal() {
#ifdef _WIN32
    return _isatty(_fileno(stdout)) != 0;
#else
    return isatty(STDOUT_FILENO) != 0;
#endif
}

} // namespace x3d::cli::detail
