#include "../cli_args.hpp"
#include "../cli_report.hpp"
#include "detail.hpp"

#include "PathConfine.hpp"
#include "stl_write.hpp"
#include "x3d/extract.hpp"

#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <system_error>
#include <utility>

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
        "\n"
        "  Export the geometry of an X3D scene as it stands before the first tick.\n"
        "\n"
        "  Options:\n"
        "    -o <output>      output file; '-', or no -o, is stdout\n"
        "    -f stl|glb       output format. Default: the output file's extension, and\n"
        "                     STL for stdout\n"
        "    --allow-partial  write an incomplete scene if extraction hits a walk or\n"
        "                     vertex limit. By default no output is written.\n"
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
        "  Anything left out is listed on stderr.\n"
        "\n"
        "  Exit codes: 0 ok (also for a scene without geometry), 1 usage error, 2 parse\n"
        "  or IO failure, or incomplete extraction without --allow-partial.\n";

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
    while (a.next()) {
        if (a.flag("--allow-partial")) allowPartial = true;
        else if (!a.output("-o", outPath) && !a.value("-f", format)) a.input(inPath);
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

    // Parse.
    sdk::X3DDocument doc = loadInput(inPath);
    printWarnings(doc, std::cerr);
    printRouteWarnings(doc.scene, std::cerr);

    // Build scene graph + extract.
    std::string glbBytes;
    sdk::GltfWriteReport glbReport;
    std::vector<SFVec3f> positions; // world-space, 3 per tri.
    std::map<std::string, int> skipped;
    std::map<std::string, int> notInStl; // meshed, but STL has no line or point facets

    try {
        sdk::X3DExecutionContext ctx;
        ctx.buildSceneGraph(doc.scene);
        ctx.buildFrom(doc.scene);

        sdk::MeshBuildOptions opts;
        sdk::SceneExtractor ex(ctx, doc.scene, opts);
        sdk::RenderDelta frame0 = ex.fullSnapshot();

        if (frame0.truncated) {
            std::cerr << (allowPartial ? "warning: " : "error: ") << "scene extraction truncated";
            if (ex.budgetExceeded())
                std::cerr << ": scene walk reached the limit of " << opts.maxWalkVisits << " visits";
            if (const auto dropped = ex.droppedForSize())
                std::cerr << ": " << dropped << " geometry node(s) exceeded the vertex limits ("
                          << opts.maxMeshVertices << " per mesh, " << opts.maxSceneVertices << " per scene)";
            if (!allowPartial) {
                std::cerr << ". Use --allow-partial to export the incomplete scene.\n";
                return 2;
            }
            std::cerr << ". Writing a partial scene.\n";
        }

        // Gather skipped geometry types.
        skipped = ex.skippedGeometryCounts();

        if (glb) {
            // Embed local PNG/JPEG texture files so the .glb does not depend on
            // where it is written. A url is resolved against the document its
            // texture node came from, else against the input file.
            sdk::GltfWriteOptions glbOptions;
            glbOptions.readImage = [&inPath](const std::string &url,
                                             const std::string &baseUrl) {
                return readConfinedImage(inPath, url, baseUrl);
            };
            glbBytes = sdk::writeGlb(ex, frame0.added, glbOptions, &glbReport);
        }

        // For each RenderItem, transform its local-frame triangles to world space.
        for (sdk::RenderItemId id : glb ? std::vector<sdk::RenderItemId>{} : frame0.added) {
            const sdk::RenderItem &item = ex.item(id);
            const sdk::MeshData &mesh = *item.mesh;
            const sdk::Mat4 &W = item.worldTransform;

            // MeshData uses expanded layout: indices are trivial 0..N-1 (or
            // explicitly listed); positions[indices[i]] is the i-th vertex.
            // Walk triangles via the index buffer (3 indices per triangle).
            // STL holds triangles only; line and point meshes have no facets.
            if (mesh.topology != sdk::Topology::Triangles) {
                ++notInStl[mesh.topology == sdk::Topology::Lines ? "line set" : "point set"];
                continue;
            }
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
        std::cerr << "error: scene extraction failed: " << e.what() << "\n";
        return 2;
    }

    // Report skipped geometry types to stderr.
    for (const auto &kv : skipped) {
        std::cerr << "note: skipped geometry type '" << kv.first
                  << "' (" << kv.second << " instance(s)) — not supported by MeshBuilder\n";
    }
    for (const auto &kv : notInStl) {
        std::cerr << "note: skipped geometry type '" << kv.first << "' (" << kv.second
                  << " instance(s)) — STL holds triangles only; use -f glb to keep it\n";
    }

    const std::size_t triCount = glb ? glbReport.triangles : positions.size() / 3;
    if (glb ? glbReport.nodes == 0 : triCount == 0)
        std::cerr << "note: no geometry found in '" << inPath << "'\n";
    if (glb) {
        auto note = [](std::size_t n, const char *what) {
            if (n) std::cerr << "note: " << n << " " << what << "\n";
        };
        note(glbReport.externalImages, "texture(s) left as url references (file not found, or not local)");
        note(glbReport.droppedTextures, "texture(s) not exported (movie, multi, cube, 3D, generated-coordinate, or undecoded non-PNG/JPEG image)");
        note(glbReport.unmappedTextureSlots, "texture(s) in a slot glTF has no property for (specular, shininess, ambient, or lighting maps of an unlit surface)");
        note(glbReport.skippedAnimationRoutes, "interpolator route(s) not exported (no glTF equivalent, a second TimeSensor on one geometry, or a vertex count that changes between keys)");
        note(glbReport.skippedAnimationChannels, "animation channel(s) not exported (target not exported, key/keyValue counts differ, or a colour replaced by vertex colours)");
        note(glbReport.skippedPacked, "packed-geometry item(s) not exported");
        note(glbReport.staticSkins, "skinned item(s) exported as static meshes");
        note(glbReport.skippedMotions, "HAnimMotion(s) not exported (disabled or no frames)");
        note(glbReport.droppedBackMaterials, "back material(s) not exported");
        note(glbReport.droppedShaders, "author shader(s) not exported");
    }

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
    return 0;
}

} // namespace x3d::cli
