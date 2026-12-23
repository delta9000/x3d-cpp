#include "../cli_args.hpp"
#include "../cli_report.hpp"
#include "detail.hpp"

#include "PathConfine.hpp"
#include "stl_write.hpp"
#include "x3d/extract.hpp"

#include <cmath>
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
    const auto file = x3d::codec::confineLocalIncludePath(path, baseDir.string(), root.string());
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

// Normals transform by the inverse transpose of the upper 3x3, so a
// non-uniform scale keeps them perpendicular to the surface.
sdk::Mat4 normalMatrix(const sdk::Mat4 &W) {
    const sdk::Mat4 inv = W.inverse();
    sdk::Mat4 n = sdk::Mat4::identity();
    for (int c = 0; c < 3; ++c)
        for (int r = 0; r < 3; ++r) n.m[static_cast<std::size_t>(c * 4 + r)] = inv.m[static_cast<std::size_t>(r * 4 + c)];
    return n;
}

SFVec3f transformNormal(const sdk::Mat4 &N, const SFVec3f &n) {
    SFVec3f d = N.transformDirection(n);
    const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    if (!(len > 1e-20f) || !std::isfinite(len)) return SFVec3f{0.0f, 0.0f, 0.0f};
    return SFVec3f{d.x / len, d.y / len, d.z / len};
}

} // namespace

int cmdExtract(const std::vector<std::string> &args) {
    // x3d extract <in> [-o out.stl|out.glb] [-f stl|glb]
    static const char *kUsage =
        "usage: x3d extract <input> [-o <output.stl|output.glb>] [-f stl|glb]\n"
        "\n"
        "  Export the geometry of an X3D scene as it stands before the first tick.\n"
        "\n"
        "  Options:\n"
        "    -o <output>    output file; '-', or no -o, is stdout\n"
        "    -f stl|glb     output format. Default: the output file's extension, and\n"
        "                   STL for stdout\n"
        "\n"
        "  glb: binary glTF 2.0.\n"
        "    Shapes      one node per placed shape with its world matrix; shared\n"
        "                meshes for DEF/USE; normals, texture coordinates, vertex\n"
        "                colours, lines and points; H-Anim humanoids as skins\n"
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
        "  or IO failure.\n";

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
    while (a.next())
        if (!a.output("-o", outPath) && !a.value("-f", format)) a.input(inPath);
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
    std::vector<SFVec3f> normals;   // world-space per-vertex normals (3 per tri).
    std::map<std::string, int> skipped;
    std::map<std::string, int> notInStl; // meshed, but STL has no line or point facets

    try {
        sdk::X3DExecutionContext ctx;
        ctx.buildSceneGraph(doc.scene);
        ctx.buildFrom(doc.scene);

        sdk::MeshBuildOptions opts;
        sdk::SceneExtractor ex(ctx, doc.scene, opts);
        sdk::RenderDelta frame0 = ex.fullSnapshot();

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
            const sdk::Mat4 N = normalMatrix(W);
            const std::size_t triCount = mesh.indices.size() / 3;
            for (std::size_t t = 0; t < triCount; ++t) {
                const std::uint32_t *tri = &mesh.indices[t * 3];
                // A malformed index drops the whole triangle, never one corner,
                // so the following triangles keep their alignment.
                if (tri[0] >= mesh.positions.size() || tri[1] >= mesh.positions.size() ||
                    tri[2] >= mesh.positions.size())
                    continue;
                for (int v = 0; v < 3; ++v) {
                    const std::uint32_t idx = tri[v];
                    positions.push_back(W.transformPoint(mesh.positions[idx]));
                    // One normal per corner keeps `normals` parallel to
                    // `positions`; a zero normal makes the writer use the
                    // facet's geometric normal.
                    normals.push_back(mesh.hasNormals && idx < mesh.normals.size()
                                          ? transformNormal(N, mesh.normals[idx])
                                          : SFVec3f{0.0f, 0.0f, 0.0f});
                }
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
        glb ? std::move(glbBytes) : x3d::cli::writeStlBinary(positions, normals);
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
