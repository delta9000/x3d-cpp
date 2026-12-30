// Shared option normalization, scene loading, and CLI output.
#include "detail.hpp"

#include "JsonString.hpp"

#include "../cli_report.hpp"

#include "x3d/import.hpp"
#ifdef X3D_IMPORT_HAVE_ASSIMP
#include "AssimpSource.hpp"
#endif
#ifdef X3D_IMPORT_HAVE_USD
#include "UsdSource.hpp"
#endif

#include <cctype>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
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
    if (e == ".json" || e == ".x3dj") return OutFmt::JSON;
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
sdk::X3DDocument parseInput(const std::string &path, const x3d::runtime::importer::InlineObserver &onInline,
                            const x3d::codec::ProtoFileObserver &onProto) {
    const auto protos = x3d::codec::makeLocalFileProtoResolver(onProto);
    return x3d::codec::parseFile(path, "", {}, protos,
                                 sdk::meshInlineResolver(importBackends(), onInline, protos));
}

sdk::X3DDocument loadInput(const std::string &path, const x3d::runtime::importer::InlineObserver &onInline,
                           const x3d::codec::ProtoFileObserver &onProto) {
    requireFile(path);
    try {
        return parseInput(path, onInline, onProto);
    } catch (const std::exception &e) {
        throw std::runtime_error("failed to parse '" + path + "': " + printable(e.what()));
    }
}

// Write bytes to a file, or to stdout if path is empty.
void writeOutput(const std::string &out, const std::string &content) {
    if (out.empty()) {
        if (!(std::cout << content << std::flush))
            throw std::runtime_error("cannot write to stdout");
    } else {
        std::ofstream ofs(out, std::ios::binary | std::ios::trunc);
        if (!ofs)
            throw std::runtime_error("cannot write '" + out + "': " + std::strerror(errno));
        ofs << content;
        ofs.close();
        if (!ofs)
            throw std::runtime_error("cannot write '" + out + "': " + std::strerror(errno));
    }
}

// Flush stdout; false (with a message) when the write failed, so a command
// whose report did not reach its reader exits 2 instead of 0.
bool flushStdout() {
    if (std::cout.flush()) return true;
    std::cerr << "error: cannot write to stdout\n";
    return false;
}

std::string escapeString(const std::string &s) { return x3d::json::quote(s); }

bool stdoutIsTerminal() {
#ifdef _WIN32
    // _isatty is also true for NUL, the null device.
    DWORD mode = 0;
    return GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode) != 0;
#else
    return isatty(STDOUT_FILENO) != 0;
#endif
}

} // namespace x3d::cli::detail
