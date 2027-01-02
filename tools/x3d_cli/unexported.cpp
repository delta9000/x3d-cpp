#include "unexported.hpp"

#include "Utf8.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/nodes/Anchor.hpp"
#include "x3d/nodes/ClipPlane.hpp"
#include "x3d/nodes/CollidableShape.hpp"
#include "x3d/nodes/FillProperties.hpp"
#include "x3d/nodes/LineProperties.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/SpotLight.hpp"
#include "x3d/nodes/TextureProperties.hpp"
#include "x3d/nodes/X3DBackgroundNode.hpp"
#include "x3d/nodes/X3DFollowerNode.hpp"
#include "x3d/nodes/X3DMetadataObject.hpp"
#include "x3d/nodes/X3DRigidJointNode.hpp"
#include "x3d/nodes/X3DScriptNode.hpp"
#include "x3d/nodes/X3DSensorNode.hpp"
#include "x3d/nodes/X3DSequencerNode.hpp"
#include "x3d/nodes/X3DSoundNode.hpp"
#include "x3d/nodes/X3DTextureNode.hpp"
#include "x3d/nodes/X3DTextureProjectorNode.hpp"
#include "x3d/nodes/X3DTriggerNode.hpp"
#include "x3d/nodes/X3DVertexAttributeNode.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace x3d::cli {

namespace {

namespace nodes = x3d::nodes;
using nodes::X3DNode;

template <class T> bool is(const X3DNode &node) { return dynamic_cast<const T *>(&node) != nullptr; }

// Node types with no glTF form, or an approximate one. The text follows the
// count of nodes.
struct Group {
    const char *content;
    bool dropped;
    const char *text;
    bool (*holds)(const X3DNode &, std::string_view type);
};

bool any(std::string_view type, std::initializer_list<std::string_view> types) {
    return std::find(types.begin(), types.end(), type) != types.end();
}

// The first group that holds a node takes it.
const Group kGroups[] = {
    {"texture", true, "", [](const X3DNode &n, std::string_view) { return is<nodes::X3DTextureNode>(n); }},
    {"network", true, "DIS node(s) not exported",
     [](const X3DNode &, std::string_view t) {
         return any(t, {"DISEntityManager", "DISEntityTypeMapping", "EspduTransform", "ReceiverPdu",
                        "SignalPdu", "TransmitterPdu"});
     }},
    {"sound", true, "sound node(s) not exported",
     [](const X3DNode &n, std::string_view t) { return is<nodes::X3DSoundNode>(n) || t == "AcousticProperties"; }},
    {"script", true, "Script(s) not exported",
     [](const X3DNode &n, std::string_view) { return is<nodes::X3DScriptNode>(n); }},
    {"physics", true, "rigid body physics node(s) not exported",
     [](const X3DNode &n, std::string_view t) {
         return is<nodes::X3DRigidJointNode>(n) ||
                any(t, {"RigidBody", "RigidBodyCollection", "CollisionCollection", "CollisionSensor"});
     }},
    {"interaction", true, "sensor(s) not exported",
     [](const X3DNode &n, std::string_view t) { return is<nodes::X3DSensorNode>(n) && t != "TimeSensor"; }},
    {"interaction", true, "Anchor link(s) not exported (their children are)",
     [](const X3DNode &n, std::string_view) {
         const auto *anchor = dynamic_cast<const nodes::Anchor *>(&n);
         return anchor && !anchor->getUrl().empty();
     }},
    {"animation", true, "event logic node(s) not exported",
     [](const X3DNode &n, std::string_view t) {
         return is<nodes::X3DFollowerNode>(n) || is<nodes::X3DSequencerNode>(n) ||
                is<nodes::X3DTriggerNode>(n) || any(t, {"BooleanFilter", "BooleanToggle", "HAnimPose"});
     }},
    {"light", true, "light(s) with no glTF form not exported",
     [](const X3DNode &n, std::string_view t) {
         return is<nodes::X3DTextureProjectorNode>(n) || t == "EnvironmentLight";
     }},
    {"navigation", true, "NavigationInfo node(s) not exported",
     [](const X3DNode &, std::string_view t) { return t == "NavigationInfo"; }},
    {"geometry", true, "ClipPlane(s) not applied: what they cut away is exported",
     [](const X3DNode &n, std::string_view) {
         const auto *plane = dynamic_cast<const nodes::ClipPlane *>(&n);
         return plane && plane->getEnabled();
     }},
    {"geometry", true, "vertex attribute(s) or fog depth(s) not exported",
     [](const X3DNode &n, std::string_view t) { return is<nodes::X3DVertexAttributeNode>(n) || t == "FogCoordinate"; }},
    {"texture", false, "TextureProperties exported without their anisotropy or border",
     [](const X3DNode &n, std::string_view) {
         const auto *p = dynamic_cast<const nodes::TextureProperties *>(&n);
         return p && (p->getAnisotropicDegree() > 1 || p->getBorderWidth() > 0);
     }},
    {"material", true, "line, fill or point style(s) not exported",
     [](const X3DNode &n, std::string_view t) {
         if (const auto *line = dynamic_cast<const nodes::LineProperties *>(&n)) return line->getApplied();
         if (const auto *fill = dynamic_cast<const nodes::FillProperties *>(&n))
             return fill->getHatched() || !fill->getFilled();
         return t == "PointProperties";
     }},
    {"material", false, "Material(s) exported as metallic-roughness (specular and ambient colour lost)",
     [](const X3DNode &, std::string_view t) { return any(t, {"Material", "TwoSidedMaterial"}); }},
    {"hierarchy", false, "Billboard(s) exported as they face at export",
     [](const X3DNode &, std::string_view t) { return t == "Billboard"; }},
    {"hierarchy", false, "layer or layout node(s) flattened into one scene",
     [](const X3DNode &, std::string_view t) {
         return any(t, {"Layer", "LayoutLayer", "Layout", "LayoutGroup", "ScreenGroup", "Viewport"});
     }},
    {"metadata", true, "metadata node(s) not exported",
     [](const X3DNode &n, std::string_view t) { return t == "WorldInfo" || is<nodes::X3DMetadataObject>(n); }},
};

const X3DNode *geometryOf(const sdk::RenderItem &item) {
    if (item.path.empty() || !item.path.back()) return nullptr;
    const auto *shape = dynamic_cast<const nodes::Shape *>(item.path.back());
    return shape ? shape->getGeometry().get() : nullptr;
}

} // namespace

std::vector<Loss> unexportedContent(const sdk::X3DDocument &doc, const sdk::X3DExecutionContext &ctx,
                                    const std::vector<const sdk::RenderItem *> &items,
                                    const std::map<std::string, int> &skippedTypes,
                                    const sdk::GltfSceneExtras *extras,
                                    const sdk::GltfWriteReport &report) {
    const bool glb = extras != nullptr;
    const sdk::Scene &scene = doc.scene;
    std::vector<Loss> out;
    const auto counted = [&](std::size_t n, const char *content, bool dropped, const std::string &text,
                             const std::vector<const X3DNode *> &named = {}) {
        if (!n) return;
        Loss loss{.content = content, .dropped = dropped, .message = std::to_string(n) + " " + text, .count = n};
        for (const X3DNode *node : named)
            if (node) loss.name(*node);
        out.push_back(std::move(loss));
    };

    // The nodes of the scene, once each.
    std::vector<const X3DNode *> all;
    x3d::runtime::detail::forEachNode(scene, [&](X3DNode *node) { all.push_back(node); });

    std::unordered_set<const X3DNode *> placed;
    std::vector<const X3DNode *> lines, points, volumes, particles, texts, empty;
    for (const sdk::RenderItem *item : items) {
        placed.insert(item->path.begin(), item->path.end());
        if (item->renderedTexture) continue;
        const X3DNode *leaf = item->path.empty() ? nullptr : item->path.back();
        const X3DNode *geometry = geometryOf(*item);
        if (item->volume) volumes.push_back(leaf);
        else if (item->particles) particles.push_back(leaf);
        else if (geometry && geometry->nodeTypeName() == "Text") texts.push_back(geometry);
        else if (item->mesh->positions.empty() && item->geometry_ext.kind != x3d::runtime::extract::Geometry::Kind::Packed)
            empty.push_back(geometry ? geometry : leaf);
        else if (!glb && item->mesh->topology == sdk::Topology::Lines) lines.push_back(geometry);
        else if (!glb && item->mesh->topology == sdk::Topology::Points) points.push_back(geometry);
    }

    for (const auto &[type, count] : skippedTypes) {
        std::vector<const X3DNode *> named;
        for (const X3DNode *node : all)
            if (node->nodeTypeName() == type) named.push_back(node);
        out.push_back({.content = "geometry",
                       .message = "skipped geometry type '" + type + "' (" + std::to_string(count) +
                                  " instance(s)) — not supported by MeshBuilder",
                       .count = static_cast<std::size_t>(count)});
        for (const X3DNode *node : named) out.back().name(*node);
    }
    const auto notInStl = [&](const char *kind, const std::vector<const X3DNode *> &skipped) {
        if (skipped.empty()) return;
        Loss loss{.content = "geometry",
                  .message = std::string("skipped geometry type '") + kind + "' (" +
                             std::to_string(skipped.size()) +
                             " instance(s)) — STL holds triangles only; use -f glb to keep it",
                  .count = skipped.size()};
        for (const X3DNode *node : skipped)
            if (node) loss.name(*node);
        out.push_back(std::move(loss));
    };
    notInStl("line set", lines);
    notInStl("point set", points);

    // Shapes the scene holds but does not show. Only the first node of a PROTO
    // body is meant to show, so the others (protoPeerNodes) are not walked.
    std::unordered_set<const X3DNode *> seen;
    std::vector<const X3DNode *> stack, hidden;
    for (auto root = scene.rootNodes.rbegin(); root != scene.rootNodes.rend(); ++root) stack.push_back(root->get());
    std::unordered_set<const X3DNode *> colliders;
    for (const X3DNode *node : all)
        if (const auto *body = dynamic_cast<const nodes::CollidableShape *>(node))
            colliders.insert(body->getShape().get());
    while (!stack.empty()) {
        const X3DNode *node = stack.back();
        stack.pop_back();
        if (!node || !seen.insert(node).second) continue;
        const auto first = static_cast<std::ptrdiff_t>(stack.size());
        x3d::runtime::forEachSceneChild(scene.expandedInlineScenes, *node,
                                        [&](const auto &, const auto &child) { stack.push_back(child.get()); });
        std::reverse(stack.begin() + first, stack.end());
        if (placed.contains(node) || colliders.contains(node)) continue;
        const auto *shape = dynamic_cast<const nodes::Shape *>(node);
        if (shape ? shape->getGeometry() && !skippedTypes.contains(shape->getGeometry()->nodeTypeName())
                  : is<nodes::ParticleSystem>(*node) || is<nodes::X3DVolumeDataNode>(*node))
            hidden.push_back(node);
    }
    counted(hidden.size(), "hierarchy", true,
            "shape(s) not exported because the scene does not show them (another Switch choice or "
            "LOD level, visible FALSE, no size, or empty geometry)",
            hidden);

    counted(volumes.size(), "volume", true, "volume(s) not exported", volumes);
    counted(particles.size(), "particles", true, "particle system(s) not exported", particles);
    counted(empty.size(), "geometry", true, "shape(s) without any geometry to export", empty);
    counted(texts.size(), "text", true, "Text node(s) exported as blank rectangles, not as letters", texts);
    if (!glb) return out;

    std::map<const Group *, std::vector<const X3DNode *>> byGroup;
    std::vector<const X3DNode *> otherTextures, shaders, fogs, backgrounds, lights, softSpots;
    const X3DNode *boundFog = extras->fog ? ctx.boundFog(ctx.activeLayer()) : nullptr;
    std::unordered_set<const X3DNode *> lit;
    for (const auto &light : extras->lights) lit.insert(light.node);
    for (const X3DNode *node : all) {
        const std::string type = node->nodeTypeName();
        for (const Group &group : kGroups)
            if (group.holds(*node, type)) {
                byGroup[&group].push_back(node);
                break;
            }
        if (is<nodes::X3DTextureNode>(*node) && !any(type, {"ImageTexture", "PixelTexture"}))
            otherTextures.push_back(node);
        if (type == "Fog" && node != boundFog) fogs.push_back(node);
        if (is<nodes::X3DBackgroundNode>(*node) && !(extras->background && extras->background->node == node))
            backgrounds.push_back(node);
        if (any(type, {"DirectionalLight", "PointLight", "SpotLight"}) && !lit.contains(node))
            lights.push_back(node);
        if (const auto *spot = dynamic_cast<const nodes::SpotLight *>(node);
            spot && lit.contains(node) && spot->getBeamWidth() < spot->getCutOffAngle())
            softSpots.push_back(node);
        if (any(type, {"ComposedShader", "PackagedShader", "ProgramShader"})) shaders.push_back(node);
    }
    counted(backgrounds.size(), "environment", true, "background(s) not exported: glTF extras hold the bound one",
            backgrounds);
    counted(fogs.size(), "environment", true, "Fog node(s) not exported: glTF extras hold the bound one", fogs);
    counted(lights.size(), "light", true, "light(s) not exported because they are off or not shown", lights);
    counted(softSpots.size(), "light", false,
            "SpotLight(s) that fade between beamWidth and cutOffAngle on glTF's curve, not linearly with the angle",
            softSpots);
    if (report.externalImages) {
        std::string message = "texture(s) left as url references (file not found, or not local)";
        // Scene text, so bounded: a url can be a megabyte.
        constexpr std::size_t kMaxUrls = 20, kMaxUrlBytes = 200;
        for (std::size_t i = 0; i < report.externalImageUrls.size() && i < kMaxUrls; ++i) {
            const std::string &url = report.externalImageUrls[i];
            message += (i ? ", " : ": ") + x3d::codec::utf8::sanitize(url.substr(0, kMaxUrlBytes)) + (url.size() > kMaxUrlBytes ? "..." : "");
        }
        if (report.externalImageUrls.size() > kMaxUrls) message += ", ...";
        counted(report.externalImages, "texture", false, message);
    }
    counted(report.droppedTextures, "texture", true,
            "texture(s) not exported (movie, multi, cube, 3D, generated-coordinate, or undecoded "
            "non-PNG/JPEG image)",
            otherTextures);
    counted(report.unmappedTextureSlots, "texture", true,
            "texture(s) in a slot glTF has no property for (specular, shininess, ambient, or lighting "
            "maps of an unlit surface)");
    counted(report.skippedAnimationRoutes, "animation", true,
            "interpolator route(s) not exported (no glTF equivalent, a second TimeSensor on one "
            "geometry, or a vertex count that changes between keys)",
            report.skippedRouteNodes);
    counted(report.skippedAnimationChannels, "animation", true,
            "animation channel(s) not exported (target not exported, key/keyValue counts differ, or a "
            "colour replaced by vertex colours)",
            report.skippedChannelTargets);
    counted(report.skippedPacked, "geometry", true, "packed-geometry item(s) not exported");
    counted(report.staticSkins, "skin", true, "skinned item(s) exported as static meshes");
    counted(report.skippedMotions, "animation", true, "HAnimMotion(s) not exported (disabled or no frames)");
    counted(report.droppedBackMaterials, "material", true, "back material(s) not exported");
    counted(report.droppedShaders, "material", true, "author shader(s) not exported", shaders);
    for (const Group &group : kGroups)
        if (const auto found = byGroup.find(&group); found != byGroup.end() && *group.text)
            counted(found->second.size(), group.content, group.dropped, group.text, found->second);
    counted(doc.head.meta.size(), "metadata", true, "meta statement(s) not exported");
    return out;
}

} // namespace x3d::cli
