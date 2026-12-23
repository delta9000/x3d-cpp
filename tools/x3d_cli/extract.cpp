#include "detail.hpp"

#include "PathConfine.hpp"
#include "stl_write.hpp"
#include "x3d/extract.hpp"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace x3d::cli {

using detail::parseInput;
using detail::surfaceWarnings;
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
        "  Export the tessellated geometry of an X3D scene. The format is -f, else\n"
        "  the -o extension (.stl or .glb; any other needs -f), else STL on stdout.\n"
        "\n"
        "  glb: binary glTF 2.0. One node per placed shape with its world\n"
        "  matrix, shared meshes for DEF/USE, normals, texture coordinates,\n"
        "  vertex colours, lines and points, and materials (PhysicalMaterial\n"
        "  directly, Material approximated, UnlitMaterial as\n"
        "  KHR_materials_unlit). Local PNG/JPEG ImageTexture files and\n"
        "  PixelTextures are embedded; an image that cannot be read is left as a\n"
        "  url reference. Lights are written as\n"
        "  KHR_lights_punctual. Viewpoint, OrthoViewpoint and GeoViewpoint become cameras.\n"
        "  Scene and node extras carry background and fog.\n"
        "  Interpolators driving a Transform, viewpoint or light pose become glTF\n"
        "  animations, one per TimeSensor; ones driving material, light and\n"
        "  camera properties use KHR_animation_pointer, and ones driving\n"
        "  coordinates, normals, texture coordinates or a TextureTransform become\n"
        "  morph targets.\n"
        "  H-Anim humanoids become glTF skins; HAnimMotion and displacers animate.\n"
        "  Not exported: movie, multi, cube and 3D textures.\n"
        "\n"
        "  stl: a single merged binary STL file (world-space, one triangle soup).\n"
        "  The STL is produced by running the full SceneExtractor pipeline\n"
        "  (parse → buildSceneGraph → fullSnapshot) and baking every RenderItem's\n"
        "  local-frame triangles to world space using its per-path world transform.\n"
        "  All geometry types supported by MeshBuilder are included, including\n"
        "  NurbsCurve and NurbsPatchSurface. STL holds triangles only, so line and\n"
        "  point geometry (IndexedLineSet, Circle2D, Polyline2D, PointSet, ...) is\n"
        "  left out and reported to stderr, as are geometry types with no mesh\n"
        "  (e.g. trimmed NURBS surfaces).\n"
        "\n"
        "  STL output: 80-byte header + N × 50-byte facet records.\n"
        "    -o <output>  write to file; stdout if omitted (then the format is\n"
        "                 STL unless -f glb)\n"
        "\n"
        "  Exit codes:\n"
        "    0  ok (including scenes without geometry)\n"
        "    1  usage error\n"
        "    2  parse / IO failure\n";

    if (args.empty()) {
        std::cerr << kUsage;
        return 1;
    }

    std::string inPath;
    std::string outPath;
    std::string format;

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
        } else if (a == "-f") {
            if (i + 1 >= static_cast<int>(args.size())) {
                std::cerr << "error: -f requires an argument\n" << kUsage;
                return 1;
            }
            format = args[static_cast<size_t>(++i)];
            if (format != "stl" && format != "glb") {
                std::cerr << "error: unknown format: " << format << "\n" << kUsage;
                return 1;
            }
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
    if (format.empty()) {
        const auto dot = outPath.rfind('.');
        std::string ext = dot == std::string::npos ? "" : outPath.substr(dot);
        for (char &c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (!outPath.empty() && ext != ".glb" && ext != ".stl") {
            std::cerr << "error: cannot tell the output format from '" << outPath
                      << "': use a .stl or .glb name, or pass -f stl|glb\n";
            return 1;
        }
        format = ext == ".glb" ? "glb" : "stl";
    }
    const bool glb = format == "glb";

    // Parse.
    sdk::X3DDocument doc;
    try {
        doc = parseInput(inPath);
    } catch (const std::exception &e) {
        std::cerr << "error: failed to parse '" << inPath << "': " << e.what() << "\n";
        return 2;
    }
    surfaceWarnings(doc);
    for (const auto &w : doc.inlineWarnings)
        std::cerr << "warning: inline: " << detail::printable(w.detail) << "\n";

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

    if (outPath.empty() && detail::stdoutIsTerminal()) {
        std::cerr << "error: not writing binary " << (glb ? "GLB" : "STL")
                  << " to a terminal; pass -o <output> or redirect stdout\n";
        return 1;
    }

    // Write binary STL (or hand over the GLB).
    std::string stlBytes;
    try {
        stlBytes = glb ? std::move(glbBytes)
                       : x3d::cli::writeStlBinary(positions, normals);
    } catch (const std::exception &e) {
        std::cerr << "error: STL serialization failed: " << e.what() << "\n";
        return 2;
    }

    // Write output (file or stdout).
    try {
        if (outPath.empty()) {
            std::cout.write(stlBytes.data(), static_cast<std::streamsize>(stlBytes.size()));
            if (!std::cout.flush())
                throw std::runtime_error("write to stdout failed");
        } else {
            std::ofstream ofs(outPath, std::ios::binary | std::ios::trunc);
            if (!ofs)
                throw std::runtime_error("cannot open output file: " + outPath);
            ofs.write(stlBytes.data(), static_cast<std::streamsize>(stlBytes.size()));
            ofs.close();
            if (!ofs)
                throw std::runtime_error("write to '" + outPath + "' failed");
        }
    } catch (const std::exception &e) {
        std::cerr << "error: " << e.what() << "\n";
        return 2;
    }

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
