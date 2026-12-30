#include "../cli_args.hpp"
#include "../cli_report.hpp"
#include "detail.hpp"
#include "loss_report.hpp"
#include "unexported.hpp"

#include "PathConfine.hpp"
#include "RouteDiagnostics.hpp"
#include "stl_write.hpp"
#include "x3d/extract.hpp"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::cli {

using detail::loadInput;
using x3d::core::SFVec3f;

namespace {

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
    const auto file = x3d::codec::confineLocalFile(path, baseDir.string(), root.string());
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

// Only the linear part of the world transform affects winding. Evaluate
// in double so large or small scales do not overflow or underflow the sign.
bool reflects(const sdk::Mat4 &world) {
    const auto &m = world.m;
    const double a = m[0], b = m[4], c = m[8];
    const double d = m[1], e = m[5], f = m[9];
    const double g = m[2], h = m[6], i = m[10];
    return a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g) < 0;
}

} // namespace

int cmdExtract(const std::vector<std::string> &args) {
    // x3d extract <in> [-o out.stl|out.glb] [-f stl|glb] [--allow-partial]
    static const char *kUsage =
        "usage: x3d extract <input> [-o <output.stl|output.glb>] [-f stl|glb] [--allow-partial]\n"
        "                   [--report <file>] [--fail-on-loss]\n"
        "\n"
        "  Export the geometry of an X3D scene as it stands before the first tick.\n"
        "\n"
        "  Options:\n"
        "    -o <output>      output file; '-', or no -o, is stdout\n"
        "    -f stl|glb       output format. Default: the output file's extension, and\n"
        "                     STL for stdout\n"
        "    --allow-partial  write an incomplete scene if extraction hits a walk or\n"
        "                     vertex limit. By default no output is written.\n"
        "    --report <file>  write what was lost as JSON ('-' is stdout), also when the\n"
        "                     export fails\n"
        "    --fail-on-loss   exit 4 when more than metadata was dropped; the output\n"
        "                     is still written\n"
        "\n"
        "  glb: binary glTF 2.0.\n"
        "    Shapes      world-space placements, shared meshes for DEF/USE; normals,\n"
        "                texture coordinates, vertex colours, lines and points;\n"
        "                H-Anim humanoids as skins\n"
        "    Materials   PhysicalMaterial directly, Material approximated,\n"
        "                UnlitMaterial as KHR_materials_unlit\n"
        "    Textures    PixelTexture, and ImageTexture files (PNG, JPEG) under the\n"
        "                input's directory, are embedded; other images stay urls.\n"
        "                Movie, multi, cube and 3D textures are not exported\n"
        "    Scene       lights as KHR_lights_punctual, viewpoints as cameras,\n"
        "                background and fog as extras\n"
        "    Animation   one per TimeSensor: interpolators that drive transforms,\n"
        "                viewpoints, lights, materials, coordinates, normals or\n"
        "                texture coordinates; HAnimMotion and displacers\n"
        "\n"
        "  stl: one binary STL of every triangle in world space. STL has no lines or\n"
        "  points, so those shapes are left out.\n"
        "\n"
        "  Anything left out is listed on stderr. For STL that is geometry only: the format\n"
        "  holds no materials, lights, viewpoints or behaviour.\n"
        "\n"
        "  Exit codes: 0 ok (also for a scene without geometry), 1 usage error, 2 parse\n"
        "  or IO failure, or incomplete extraction without --allow-partial, 4 content was\n"
        "  dropped (with --fail-on-loss).\n";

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
    std::string format;
    bool allowPartial = false;
    LossReport losses("extract");
    while (a.next()) {
        if (a.flag("--allow-partial")) allowPartial = true;
        else if (!a.output("-o", outPath) && !a.value("-f", format) && !losses.option(a))
            a.input(inPath);
    }
    if (inPath.empty()) throw UsageError("missing input file");
    if (!format.empty()) {
        format = detail::toLower(format);
        if (format != "stl" && format != "glb")
            throw UsageError("unknown format '" + format + "'; use stl or glb");
    } else if (outPath.empty()) {
        format = "stl";
    } else {
        const std::string extension = detail::ext(outPath);
        if (extension != ".glb" && extension != ".stl")
            throw UsageError("cannot tell the output format from '" + outPath +
                             "'; use a .stl or .glb name, or pass -f stl|glb");
        format = extension.substr(1);
    }
    if (outPath.empty() && detail::stdoutIsTerminal())
        throw UsageError("not writing binary " + std::string(format == "glb" ? "GLB" : "STL") +
                         " to a terminal; pass -o <output> or redirect stdout");
    const bool glb = format == "glb";

    return losses.run(inPath, outPath, [&]() -> int {
    // Each loss goes to stderr and to the report.
    const auto lose = [&](Loss loss) {
        std::cerr << "note: " << printable(loss.message);
        if (!loss.nodes.empty()) {
            std::cerr << ": ";
            for (std::size_t i = 0; i < loss.nodes.size() && i < 3; ++i)
                std::cerr << (i ? ", " : "") << loss.nodes[i].type
                          << (loss.nodes[i].def.empty() ? "" : " '" + printable(loss.nodes[i].def) + "'");
            if (loss.nodes.size() > 3) std::cerr << ", ...";
        }
        std::cerr << "\n";
        losses.add(std::move(loss));
    };

    // Parse.
    // A file counts once, however often it is named; what the reader dropped
    // in it also counts once when an Inline and an EXTERNPROTO both load it.
    std::set<std::string> inlined;
    std::set<std::string> libraries;
    std::set<std::string> read;
    std::error_code ec;
    if (const auto self = std::filesystem::canonical(inPath, ec); !ec) read.insert(self.string());
    LossReport nested("extract");
    sdk::X3DDocument doc = loadInput(inPath, [&](const std::string &path, const sdk::X3DDocument &child,
                                                 const x3d::runtime::importer::ImportReport *import) {
        if (!inlined.insert(path).second) return;
        if (read.insert(path).second) nested.addReaderLosses(child, false, path);
        nested.addSceneLosses(child, path, !libraries.contains(path));
        if (import) nested.addImportLosses(*import, path);
    }, [&](const std::string &path, const sdk::X3DDocument &library) {
        if (read.insert(path).second) nested.addReaderLosses(library, false, path);
        // What its own scene loads is not part of the prototype, and what a
        // prototype loads the main scene reports.
        if (libraries.insert(path).second && !inlined.contains(path)) nested.addSceneLosses(library, path, true, false);
    });
    printWarnings(doc, std::cerr);
    losses.addReaderLosses(doc, false);
    losses.addSceneLosses(doc);
    // What an STL lacks by design is not a loss (see unexportedContent()).
    const std::set<std::string> notInStl{"material", "texture", "light", "camera", "environment", "animation"};
    std::unordered_set<std::string> said; // by printWarnings()
    for (const auto &w : doc.protoWarnings) said.insert(w.detail);
    for (const auto &w : doc.inlineWarnings) said.insert(w.detail);
    for (const Loss &loss : nested.losses()) {
        if (!glb && notInStl.contains(loss.content)) continue;
        const std::string where = loss.file + ": ";
        const std::string text = where + (loss.subject.empty() ? "" : loss.subject + ": ") + loss.message;
        if (!said.contains(text) && !said.contains(where + loss.message))
            std::cerr << "warning: " << (inlined.contains(loss.file) ? "inline: " : "proto: ") << printable(text)
                      << "\n";
        losses.add(loss);
    }
    for (const auto &problem : x3d::runtime::routeDiagnostics(doc.scene)) {
        std::cerr << "warning: route: " << printable(problem.message) << "\n";
        if (glb) losses.add({.content = "route", .message = problem.message, .line = problem.line});
    }

    // Build scene graph + extract.
    std::string glbBytes;
    sdk::GltfWriteReport glbReport;
    std::vector<SFVec3f> positions; // world-space, 3 per tri.
    std::vector<Loss> unexported;

    try {
        sdk::X3DExecutionContext ctx;
        ctx.buildSceneGraph(doc.scene);
        ctx.buildFrom(doc.scene);

        sdk::MeshBuildOptions opts;
        sdk::SceneExtractor ex(ctx, doc.scene, opts);
        sdk::RenderDelta frame0 = ex.fullSnapshot();

        if (frame0.truncated) {
            std::string what = "scene extraction truncated";
            if (ex.budgetExceeded())
                what += ": scene walk reached the limit of " + std::to_string(opts.maxWalkVisits) + " visits";
            if (const auto dropped = ex.droppedForSize())
                what += ": " + std::to_string(dropped) + " geometry node(s) exceeded the vertex limits (" +
                        std::to_string(opts.maxMeshVertices) + " per mesh, " +
                        std::to_string(opts.maxSceneVertices) + " per scene)";
            if (!allowPartial) {
                std::cerr << "error: " << what << ". Use --allow-partial to export the incomplete scene.\n";
                losses.setError(what);
                return 2;
            }
            std::cerr << "warning: " << what << ". Writing a partial scene.\n";
            losses.add({.content = "geometry", .message = what});
        }

        std::vector<const sdk::RenderItem *> items;
        for (const sdk::RenderItemId id : frame0.added) items.push_back(&ex.item(id));
        sdk::GltfSceneExtras extras;

        if (glb) {
            // Embed local PNG/JPEG texture files so the .glb does not depend on
            // where it is written. A url is resolved against the document its
            // texture node came from, else against the input file.
            sdk::GltfWriteOptions glbOptions;
            glbOptions.readImage = [&inPath](const std::string &url, const std::string &baseUrl) {
                return readConfinedImage(inPath, url, baseUrl);
            };
            extras = sdk::gltfExtrasFrom(ex, &glbReport);
            std::vector<const sdk::RenderItem *> shown;
            for (const sdk::RenderItem *item : items)
                if (!item->renderedTexture) shown.push_back(item);
            glbBytes = sdk::writeGlb(shown, extras, glbOptions, &glbReport);
            for (const sdk::RenderItem &item : extras.zeroScaleItems) items.push_back(&item);
        }

        unexported = unexportedContent(doc, ctx, items, ex.skippedGeometryCounts(), glb ? &extras : nullptr, glbReport);

        // For each RenderItem, transform its local-frame triangles to world space.
        for (const sdk::RenderItem *drawn : glb ? std::vector<const sdk::RenderItem *>{} : items) {
            const sdk::RenderItem &item = *drawn;
            if (item.renderedTexture || item.volume || item.particles) continue;
            const sdk::MeshData &mesh = *item.mesh;
            const sdk::Mat4 &W = item.worldTransform;

            // MeshData uses expanded layout: indices are trivial 0..N-1 (or
            // explicitly listed); positions[indices[i]] is the i-th vertex.
            // Walk triangles via the index buffer (3 indices per triangle).
            // STL holds triangles only; line and point meshes have no facets.
            if (mesh.topology != sdk::Topology::Triangles) continue;
            // STL uses counterclockwise faces. A reflection flips the authored winding.
            const bool reverse = mesh.ccw == reflects(W);
            const std::size_t triCount = mesh.indices.size() / 3;
            for (std::size_t t = 0; t < triCount; ++t) {
                const std::uint32_t *tri = &mesh.indices[t * 3];
                // A malformed index drops the whole triangle, never one corner,
                // so the following triangles keep their alignment.
                if (tri[0] >= mesh.positions.size() || tri[1] >= mesh.positions.size() ||
                    tri[2] >= mesh.positions.size())
                    continue;
                positions.push_back(W.transformPoint(mesh.positions[tri[0]]));
                positions.push_back(W.transformPoint(mesh.positions[tri[reverse ? 2 : 1]]));
                positions.push_back(W.transformPoint(mesh.positions[tri[reverse ? 1 : 2]]));
            }
        }
    } catch (const std::exception &e) {
        throw std::runtime_error(std::string("scene extraction failed: ") + e.what());
    }

    for (Loss &loss : unexported) lose(std::move(loss));

    const std::size_t triCount = glb ? glbReport.triangles : positions.size() / 3;
    if (glb ? glbReport.nodes == 0 : triCount == 0)
        std::cerr << "note: no geometry found in '" << inPath << "'\n";
    const std::string bytes =
        glb ? std::move(glbBytes) : x3d::cli::writeStlBinary(positions);
    detail::writeOutput(outPath, bytes);

    std::cerr << "extract: ";
    if (glb)
        std::cerr << glbReport.nodes << " node(s), " << glbReport.meshes
                  << " mesh(es), " << glbReport.materials << " material(s), "
                  << glbReport.textures << " texture(s), " << glbReport.lights
                  << " light(s), " << glbReport.cameras << " camera(s), "
                  << glbReport.animations << " animation(s), ";
    std::cerr << triCount << " triangle(s) written"
              << (outPath.empty() ? " (stdout)" : " to '" + outPath + "'") << "\n";
    losses.stat("triangles", triCount);
    if (glb) {
        losses.stat("nodes", glbReport.nodes);
        losses.stat("meshes", glbReport.meshes);
        losses.stat("materials", glbReport.materials);
        losses.stat("textures", glbReport.textures);
        losses.stat("lights", glbReport.lights);
        losses.stat("cameras", glbReport.cameras);
        losses.stat("animations", glbReport.animations);
    }
    return 0;
    });
}

} // namespace x3d::cli
