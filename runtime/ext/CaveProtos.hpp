#ifndef X3D_RUNTIME_EXT_CAVE_PROTOS_HPP
#define X3D_RUNTIME_EXT_CAVE_PROTOS_HPP

#include "CaveSensors.hpp"
#include "ExtensionRegistry.hpp"
#include "x3d/nodes/Transform.hpp"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace x3d::runtime::ext {
inline constexpr const char *kTrackedDeviceSensorUrn =
    "urn:x3d-cpp-gen:ext:TrackedDeviceSensor:1";
inline constexpr const char *kRoomFrameSensorUrn =
    "urn:x3d-cpp-gen:ext:RoomFrameSensor:1";
inline constexpr const char *kRoomGroupUrn = "urn:x3d-cpp-gen:ext:RoomGroup:1";

namespace cave_detail {
inline std::shared_ptr<X3DNode> createSensor(const std::string &type) {
  if (type == "TrackedDeviceSensor") return std::make_shared<TrackedDeviceSensor>();
  if (type == "RoomFrameSensor") return std::make_shared<RoomFrameSensor>();
  if (type == "RoomGroupFrameSensor") return std::make_shared<RoomGroupFrameSensor>();
  return nullptr;
}

inline std::shared_ptr<ProtoDeclaration> makeCaveProto(const ExtensionNodeSpec &spec) {
  auto decl = makeExtensionProto(spec);
  // CAVE bodies can include auxiliary native sensors as well as the primary.
  decl->createNode = createSensor;
  return decl;
}
} // namespace cave_detail

inline std::shared_ptr<ProtoDeclaration> makeTrackedDeviceSensorProto() {
  return cave_detail::makeCaveProto({
      .urn = kTrackedDeviceSensorUrn,
      .name = "TrackedDeviceSensor",
      .factory = [] { return std::make_shared<TrackedDeviceSensor>(); },
      .fields = std::vector<std::string>{"metadata", "description", "enabled", "device",
          "isActive", "position_changed", "orientation_changed", "roomPosition_changed",
          "roomOrientation_changed", "buttons_changed", "joystick_changed"},
  });
}

inline std::shared_ptr<ProtoDeclaration> makeRoomFrameSensorProto() {
  return cave_detail::makeCaveProto({
      .urn = kRoomFrameSensorUrn,
      .name = "RoomFrameSensor",
      .factory = [] { return std::make_shared<RoomFrameSensor>(); },
      .fields = std::vector<std::string>{"metadata", "description", "enabled", "isActive",
          "position_changed", "orientation_changed", "scale_changed"},
  });
}

// Standard Transform semantics throughout: this is a PROTO, not a RoomGroup
// native class. The auxiliary sensor is enrolled through scene.protoPeerNodes.
inline std::shared_ptr<ProtoDeclaration> makeRoomGroupProto() {
  auto decl = cave_detail::makeCaveProto({
      .urn = kRoomGroupUrn,
      .name = "RoomGroup",
      .factory = [] {
        auto transform = std::make_shared<x3d::nodes::Transform>();
        transform->setDEF("RoomTransform");
        return transform;
      },
      .fields = std::vector<std::string>{"metadata", "children", "addChildren",
          "removeChildren", "visible", "bboxDisplay", "bboxCenter", "bboxSize"},
  });
  // The private sensor type, not this DEF, marks the anchor (CaveInputSystem).
  auto sensor = std::make_shared<cave_detail::RoomGroupFrameSensor>();
  sensor->setDEF("RoomGroupFrame");
  decl->body.nodes.push_back(sensor);
  for (const auto &[from, to] : {std::pair{"position_changed", "translation"},
                               std::pair{"orientation_changed", "rotation"},
                               std::pair{"scale_changed", "scale"}}) {
    Route route;
    route.fromNode = "RoomGroupFrame";
    route.fromField = from;
    route.toNode = "RoomTransform";
    route.toField = to;
    decl->body.routes.push_back(std::move(route));
  }
  return decl;
}
} // namespace x3d::runtime::ext
#endif
