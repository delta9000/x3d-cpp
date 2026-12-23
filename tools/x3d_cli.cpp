// x3d — thin CLI over the x3d::sdk façade.
#include "x3d_cli/detail.hpp"

#include <cstdio>
#include <functional>
#include <iostream>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#endif

namespace {

// A subcommand: name + one-liner + a handler.
// The handler receives the argv tail after the subcommand name.
// Returns an exit code.
struct SubCmd {
    std::string name;
    std::string brief;
    std::function<int(const std::vector<std::string> &)> run;
};

// top-level dispatch

static const SubCmd kCmds[] = {
    {"convert",     "Convert an X3D scene between encodings",       x3d::cli::cmdConvert},
    {"validate",    "Validate an X3D scene and report diagnostics", x3d::cli::cmdValidate},
    {"extract",     "Export X3D geometry to binary STL or glTF (.glb)", x3d::cli::cmdExtract},
    {"import",      "Import a glTF/BVH/OBJ/FBX/USD model as X3D",    x3d::cli::cmdImport},
    {"canonicalize","Emit the X3D Canonical Form (X3DC14N)",        x3d::cli::cmdCanonicalize},
    // sim: headless behavior simulation / field-change trace
    {"sim",         "Headless behavior simulation + field-change trace", x3d::cli::cmdSim},
    {"run",         "Run a scene under a scripted input scenario (JSON)", x3d::cli::cmdRun},
    {"view",        "Serve a scene to the browser viewer and reload it on save", x3d::cli::cmdView},
};

static const char *kTopUsage =
    "x3d — X3D scene tool\n"
    "\n"
    "usage: x3d <subcommand> [args]\n"
    "       x3d --help | --version\n"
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

#ifdef _WIN32
// Names and scene text are printed as UTF-8; the console goes back to its own
// code page when the command ends.
struct Utf8Console {
    UINT saved = GetConsoleOutputCP();
    Utf8Console() { SetConsoleOutputCP(CP_UTF8); }
    ~Utf8Console() { if (saved) SetConsoleOutputCP(saved); }
};
#endif

}  // namespace

int main(int argc, char **argv) {
#ifdef _WIN32
    // Reports and converted scenes are byte-identical on every platform: no
    // CRLF translation on stdout.
    _setmode(_fileno(stdout), _O_BINARY);
    const Utf8Console console;
#endif
    if (argc < 2) {
        std::cerr << kTopUsage;
        return 1;
    }

    const std::string sub = argv[1];

    if (sub == "--help" || sub == "-h") {
        std::cout << kTopUsage;
        return 0;
    }

    if (sub == "--version") {
        std::cout << "x3d " << X3D_CLI_VERSION << "\n";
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
