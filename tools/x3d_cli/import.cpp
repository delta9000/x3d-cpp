#include "../cli_args.hpp"
#include "../cli_report.hpp"
#include "detail.hpp"
#include "loss_report.hpp"

#include "AssetImport.hpp"
#include "x3d/document.hpp"
#ifdef X3D_IMPORT_HAVE_STB
#include "StbTextureResolver.hpp"
#elif defined(X3D_IMPORT_HAVE_KTX2)
#include "Ktx2TextureResolver.hpp"
#endif

#include <cctype>
#include <exception>
#include <filesystem>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>

namespace x3d::cli {

namespace {

void addImportStats(LossReport &losses, const x3d::runtime::importer::ImportReport &report) {
    const auto &e = report.emit;
    const auto &t = report.textures;
    for (const auto &[name, value] : std::initializer_list<std::pair<const char *, std::size_t>>{
             {"transforms", e.transforms}, {"shapes", e.shapes}, {"materials", e.materials},
             {"textures", e.textures}, {"textureFiles", t.written}, {"viewpoints", e.viewpoints},
             {"lights", e.lights}, {"humanoids", e.humanoids}, {"joints", e.joints},
             {"animations", e.timeSensors}, {"interpolators", e.interpolators}, {"routes", e.routes}})
        losses.stat(name, value);
}

} // namespace

namespace fs = std::filesystem;

using detail::ext;
using detail::fmtFromExt;
using detail::fmtFromFlag;
using detail::importBackends;
using detail::OutFmt;
using detail::toLower;
using detail::writeOutput;

int cmdImport(const std::vector<std::string> &args) {
    namespace imp = x3d::runtime::importer;
    static const char *kUsage =
        "usage: x3d import <model> -o <output> [options]\n"
        "       x3d import --list-backends\n"
        "\n"
        "  Import a model as an X3D document:\n"
        "    .gltf .glb           glTF\n"
        "    .bvh                 BVH motion capture\n"
        "    .spz .ply            Gaussian splats\n"
        "    .obj .fbx .dae ...   with the Assimp backend, also mesh .ply, .stl, .3ds\n"
        "    .usda .usdc .usdz    with the USD backend\n"
        "  The last two are optional parts of the build. Textures are written once each,\n"
        "  named by content hash, to <assets-dir>/assets/ and referenced relative to\n"
        "  the output.\n"
        "\n"
        "  Options:\n"
        "    -o <output>           output file, or '-' for stdout; the encoding follows its\n"
        "                          extension (.x3d XML, .x3dv ClassicVRML, .x3dj or .json\n"
        "                          JSON)\n"
        "    -f xml|vrml|json      output encoding (needed when writing to stdout)\n"
        "    --assets-dir <dir>    where assets/ goes (default: the output's directory)\n"
        "    --texture-root <dir>  read external textures only inside <dir>\n"
        "                          (default: the model's directory)\n"
        "    --no-textures         write no images and no ImageTexture nodes\n"
        "    --recompress          re-encode PNG and JPEG images as PNG too\n"
        "    --profile <p>         auto (default: the smallest profile that fits),\n"
        "                          interchange, interactive, immersive or full\n"
        "    --backend <name>      force a backend (see --list-backends)\n"
        "    --bvh-unit <unit>     BVH length unit: m, cm (default), mm, in or ft\n"
        "    --hanim               map skeleton joint names and normalize humanoid frames\n"
        "    --live-morphs         keep morph targets as HAnimDisplacer nodes with weights\n"
        "                          that events can set (default: baked into the points)\n"
        "    --autoplay <which>    first (default), all or none: which animations start\n"
        "                          enabled\n"
        "    --samples <n>         samples per key interval for CUBICSPLINE curves\n"
        "                          (default 8)\n"
        "    --emit-glsl <dir>     also write one UsdPreviewSurface fragment shader per\n"
        "                          material to <dir>\n"
        "    --verify              re-read the written document and check it\n"
        "    --stats               print what was imported to stderr\n"
        "    --report <file>       write what was lost and what was imported as JSON ('-' is\n"
        "                          stdout), also when the import fails\n"
        "    --fail-on-loss        exit 4 when more than metadata was dropped; the\n"
        "                          output is still written\n"
        "    --list-backends       list the backends of this build and the extensions\n"
        "                          they read\n"
        "\n"
        "  Exit codes: 0 ok, 1 usage error, 2 import or IO failure, 3 --verify found\n"
        "  issues, whatever was dropped, 4 content was dropped (with --fail-on-loss).\n";

    if (args.empty()) {
        std::cerr << kUsage;
        return 1;
    }
    Args a(args);
    if (a.wantsHelp()) {
        std::cout << kUsage;
        return 0;
    }

    std::string inPath, outPath, fmtFlag, profileFlag = "auto", glslDir, v;
    imp::ImportOptions opts;
    LossReport losses("import");
    bool listBackends = false, verify = false, stats = false;
    while (a.next()) {
        if (a.output("-o", outPath) || a.value("-f", fmtFlag) ||
            a.value("--assets-dir", opts.assetsRoot) ||
            a.value("--texture-root", opts.textureRoot) || a.value("--profile", profileFlag) ||
            a.value("--backend", opts.backend) || a.value("--emit-glsl", glslDir) ||
            losses.option(a)) {
            continue;
        } else if (a.flag("--list-backends")) {
            listBackends = true;
        } else if (a.flag("--no-textures")) {
            opts.textures = false;
        } else if (a.flag("--recompress")) {
            opts.recompress = true;
        } else if (a.value("--bvh-unit", v)) {
            v = toLower(v);
            if (v == "m") opts.bvhMetresPerUnit = 1;
            else if (v == "cm") opts.bvhMetresPerUnit = 0.01;
            else if (v == "mm") opts.bvhMetresPerUnit = 0.001;
            else if (v == "in") opts.bvhMetresPerUnit = 0.0254;
            else if (v == "ft") opts.bvhMetresPerUnit = 0.3048;
            else throw UsageError("unknown --bvh-unit '" + v + "'; use m, cm, mm, in or ft");
        } else if (a.flag("--hanim")) {
            opts.hanim = true;
        } else if (a.flag("--live-morphs")) {
            opts.liveMorphs = true;
        } else if (a.value("--autoplay", v)) {
            v = toLower(v);
            if (v == "first") opts.autoplay = imp::Autoplay::First;
            else if (v == "all") opts.autoplay = imp::Autoplay::All;
            else if (v == "none") opts.autoplay = imp::Autoplay::None;
            else throw UsageError("unknown --autoplay '" + v + "'; use first, all or none");
        } else if (a.value("--samples", v)) {
            opts.samplesPerInterval =
                parseInteger("--samples", v, 1, std::numeric_limits<int>::max());
        } else if (a.flag("--verify")) {
            verify = true;
        } else if (a.flag("--stats")) {
            stats = true;
        } else {
            a.input(inPath);
        }
    }

    const imp::BackendRegistry registry = importBackends();
    if (listBackends) {
        for (const auto &b : registry.backends()) {
            std::cout << b.name << ":";
            for (const auto &e : b.extensions) std::cout << " " << e;
            std::cout << "\n";
        }
        return detail::flushStdout() ? 0 : 2;
    }
    if (inPath.empty()) throw UsageError("missing input model");
    if (!opts.backend.empty()) {
        std::string names;
        bool known = false;
        for (const auto &b : registry.backends()) {
            names += (names.empty() ? "" : ", ") + b.name;
            known = known || b.name == opts.backend;
        }
        if (!known)
            throw UsageError("unknown --backend '" + opts.backend + "'; this build has " + names);
    }

    OutFmt fmt = OutFmt::Unknown;
    if (!fmtFlag.empty()) {
        fmt = fmtFromFlag(fmtFlag);
        if (fmt == OutFmt::Unknown)
            throw UsageError("unknown format '" + fmtFlag + "'; use xml, vrml or json");
    } else if (outPath.empty()) {
        throw UsageError("missing -o <output>; writing to stdout needs -f xml|vrml|json");
    } else {
        fmt = fmtFromExt(ext(outPath));
        // The import writers produce X3D; a .wrl file would hold an X3D
        // ClassicVRML header that VRML97 readers reject.
        if (ext(outPath) == ".wrl")
            throw UsageError("import writes X3D; use .x3d, .x3dv, .x3dj or .json, then "
                             "'x3d convert' for VRML97 .wrl");
        if (fmt == OutFmt::Unknown)
            throw UsageError("cannot tell the output format from '" + outPath +
                             "'; use a .x3d, .x3dv, .x3dj or .json name, or pass -f xml|vrml|json");
    }

    std::optional<sdk::Profile> forced;
    profileFlag = toLower(profileFlag);
    if (profileFlag == "interchange") forced = sdk::Profile::Interchange;
    else if (profileFlag == "interactive") forced = sdk::Profile::Interactive;
    else if (profileFlag == "immersive") forced = sdk::Profile::Immersive;
    else if (profileFlag == "full") forced = sdk::Profile::Full;
    else if (profileFlag != "auto")
        throw UsageError("unknown --profile '" + profileFlag +
                         "'; use auto, interchange, interactive, immersive or full");

    opts.outputPath = outPath;
#ifdef X3D_IMPORT_HAVE_STB
    opts.decoder = x3d::runtime::io::stb::makeStbTextureResolver();
#elif defined(X3D_IMPORT_HAVE_KTX2)
    opts.decoder = x3d::runtime::io::ktx2::makeKtx2TextureResolver();
#endif

    return losses.run(inPath, outPath, [&]() -> int {
    requireFile(inPath);
    imp::ImportResult r;
    try {
        r = imp::importFile(inPath, opts, registry);
    } catch (const std::exception &e) {
        throw std::runtime_error("import of '" + inPath + "' failed: " + printable(e.what()));
    }
    for (const auto &w : r.report.warnings) std::cerr << "warning: " << r.report.backend << ": " << printable(w.message) << "\n";
    for (const auto &w : r.report.emit.warnings) std::cerr << "warning: emit: " << printable(w.message) << "\n";
    for (const auto &w : r.report.textures.warnings()) std::cerr << "warning: " << printable(w.message) << "\n";

    losses.addImportLosses(r.report);
    addImportStats(losses, r.report);

    r.document.profileRaw.clear();
    // What only the profile rejects, such as array sizes. Missing components
    // are listed on their own below.
    const auto diagnose = [&](bool profile) {
        return sdk::validate(r.document, {.routes = false, .hanim = false, .profile = profile,
                                          .defNames = false, .fits = false})
            .diagnostics;
    };
    std::set<std::string> anyProfile;
    for (auto &d : diagnose(false)) anyProfile.insert(std::move(d.message));
    const auto profileLimits = [&](sdk::Profile profile) {
        r.document.profile = profile;
        auto found = diagnose(true);
        std::erase_if(found, [&](const sdk::Diagnostic &d) {
            return d.message.starts_with("component ") || anyProfile.contains(d.message);
        });
        return found;
    };
    std::vector<sdk::Diagnostic> overLimits;
    if (forced) {
        overLimits = profileLimits(*forced);
    } else {
        // The narrowest general-purpose profile whose components and limits
        // hold the document, else the narrowest whose components do.
        std::optional<sdk::Profile> components;
        std::vector<sdk::Diagnostic> componentsLimits;
        bool found = false;
        for (const auto profile : {sdk::Profile::Interchange, sdk::Profile::Interactive,
                                   sdk::Profile::Immersive, sdk::Profile::Full}) {
            if (!sdk::profileShortfalls(r.document.scene, profile).empty()) continue;
            overLimits = profileLimits(profile);
            if ((found = overLimits.empty())) break;
            if (!components) {
                components = profile;
                componentsLimits = overLimits;
            }
        }
        if (!found) {
            r.document.profile = components.value_or(sdk::Profile::Full);
            overLimits = std::move(componentsLimits);
        }
    }
    if (!overLimits.empty())
        std::cerr << "warning: the document exceeds a limit of the "
                  << x3d::runtime::toString(r.document.profile)
                  << " profile: " << printable(overLimits.front().message)
                  << (overLimits.size() > 1
                          ? " (and " + std::to_string(overLimits.size() - 1) + " more; run x3d validate)"
                          : "")
                  << "; another browser may not load the file\n";
    for (const auto &s : sdk::profileShortfalls(r.document.scene, r.document.profile))
        std::cerr << "warning: profile " << x3d::runtime::toString(r.document.profile)
                  << " does not include " << s.component << " level " << s.level << "\n";

    std::string output;
    switch (fmt) {
        case OutFmt::XML: output = sdk::XmlWriter{}.writeDocument(r.document); break;
        case OutFmt::ClassicVRML: output = sdk::VrmlWriter{}.writeDocument(r.document); break;
        case OutFmt::JSON: output = sdk::JsonWriter{}.writeDocument(r.document); break;
        default: throw std::logic_error("no output format"); // resolved above
    }
    // The output directory is created only once the import succeeded.
    if (!outPath.empty()) {
        const fs::path parent = fs::path(outPath).parent_path();
        if (!parent.empty()) fs::create_directories(parent);
    }
    writeOutput(outPath, output);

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
            throw std::runtime_error(std::string("--emit-glsl: ") + e.what());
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
                  << t.deduplicated << " reused, " << t.reencoded << " re-encoded, " << t.packed << " packed)\n"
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
            const std::string error = "the written document does not parse: " + printable(e.what());
            std::cerr << "verify: " << error << "\n";
            losses.setError(error);
            return 3;
        }
        for (const auto &d : diags)
            std::cerr << "verify: " << sdk::severityName(d.severity) << ": "
                      << sdk::categoryName(d.category) << ": " << printable(d.message) << "\n";
        if (!diags.empty()) {
            losses.setError("--verify found " + std::to_string(diags.size()) + " issue(s), first: " +
                            diags.front().message);
            return 3;
        }
    }
    return 0;
    });
}

} // namespace x3d::cli
