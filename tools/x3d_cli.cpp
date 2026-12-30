// x3d — thin CLI over the x3d::sdk façade.
#include "cli_args.hpp"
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

// A command: name + one-liner + a handler.
// The handler receives the argv tail after the command name.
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
    {"extract",     "Export X3D geometry to glTF (.glb) or binary STL", x3d::cli::cmdExtract},
    {"import",      "Import a glTF, BVH, splat, OBJ, FBX or USD model as X3D", x3d::cli::cmdImport},
    {"canonicalize","Emit the X3D Canonical Form (X3DC14N)",        x3d::cli::cmdCanonicalize},
    // sim: headless behavior simulation / field-change trace
    {"sim",         "Headless behavior simulation + field-change trace", x3d::cli::cmdSim},
    {"run",         "Play timed input to a scene and print its events as JSON", x3d::cli::cmdRun},
    {"render",      "Draw a picture of a scene as PNG",             x3d::cli::cmdRender},
    {"view",        "Serve a scene to the browser viewer and reload it on save", x3d::cli::cmdView},
};

std::string topUsage() {
    std::string s =
        "x3d — X3D scene tool\n"
        "\n"
        "usage: x3d <command> [args]\n"
        "       x3d <command> --help, or x3d help <command>\n"
        "       x3d --help | --version\n"
        "\n"
        "commands:\n";
    for (const auto &cmd : kCmds)
        s += "  " + cmd.name + std::string(14 - cmd.name.size(), ' ') + cmd.brief + "\n";
    return s +
           "\n"
           "Exit codes: 0 ok, 1 usage or scenario error, 2 parse, IO or run failure,\n"
           "3 'validate' or 'import --verify' found issues or 'render' drew an empty picture,\n"
           "4 content lost ('convert', or --fail-on-loss).\n";
}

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
    // CRLF translation on stdout or stderr.
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stderr), _O_BINARY);
    const Utf8Console console;
#endif
    if (argc < 2) {
        std::cerr << topUsage();
        return 1;
    }

    std::string sub = argv[1];
    std::vector<std::string> tail(argv + 2, argv + argc);

    // `x3d help <command>` is `x3d <command> --help`.
    if (sub == "help" && !tail.empty()) {
        sub = tail[0];
        tail = {"--help"};
    }
    if (sub == "--help" || sub == "-h" || sub == "help") {
        std::cout << topUsage();
        return 0;
    }
    if (sub == "--version") {
        std::cout << "x3d " << X3D_CLI_VERSION << "\n";
        return 0;
    }

    // Dispatch.
    for (const auto &cmd : kCmds) {
        if (cmd.name == sub)
            return x3d::cli::runCommand("x3d " + sub, [&] { return cmd.run(tail); });
    }

    std::cerr << "error: unknown command '" << sub << "'\nRun 'x3d --help' for the commands.\n";
    return 1;
}
