// runtime/ext/ExtResolver.hpp
// Factories and opt-in EXTERNPROTO resolver for ExternalGeometry and the CAVE
// sensors/composed RoomGroup. Namespace: x3d::runtime::ext.
// Part of the runtime/ext/ quarantine (x3d_cpp_ext target, default OFF).
// Core (x3d_cpp, sdk.hpp) must never include this file.
//
// Usage:
//   auto resolver = x3d::runtime::ext::install();  // or install(myBaseResolver)
//   auto doc = x3d::codec::parseDocument(text, Encoding::XML, "", resolver);
//
// The returned resolver intercepts "urn:x3d-cpp-gen:ext:ExternalGeometry" in the
// url list and returns a factory ProtoDeclaration whose body is an ExternalGeometry
// node with IS-wired interface fields. All other urls are delegated to `base`.
//
// Each returned resolver owns a fresh declaration and its explicit clone factory.
// Opting one resolver into this extension never changes another world's cloning.
#ifndef X3D_RUNTIME_EXT_RESOLVER_HPP
#define X3D_RUNTIME_EXT_RESOLVER_HPP

#include "CaveProtos.hpp"
#include "ExtensionRegistry.hpp"
#include "ExternalGeometry.hpp"

#include <memory>
#include <utility>

namespace x3d::runtime::ext {

/// The URN that identifies the ExternalGeometry native implementation.
inline constexpr const char* kExternalGeometryUrn =
    "urn:x3d-cpp-gen:ext:ExternalGeometry";

/// Return a fresh declaration for one resolver. The body wires interface fields
/// through IS connections; its native node is cloned with resolver-local services.
inline std::shared_ptr<ProtoDeclaration> makeExternalGeometryProto() {
    return makeExtensionProto({
        .urn = kExternalGeometryUrn,
        .name = "ExternalGeometry",
        .factory = [] { return std::make_shared<ExternalGeometry>(); },
        .access = AccessType::InitializeOnly,
    });
}

/// Intercepts supported ext URNs and returns resolver-local declarations;
/// delegates other URL lists to `base`. CAVE URNs carry a :1 version suffix.
///
/// Resolver-local declaration and clone services; there is no global installation.
inline x3d::codec::ProtoDeclarationResolver
install(x3d::codec::ProtoDeclarationResolver base =
            x3d::codec::localFileProtoResolver) {
    ExtensionRegistry registry;
    registry.add(kExternalGeometryUrn, makeExternalGeometryProto);
    registry.add(kTrackedDeviceSensorUrn, makeTrackedDeviceSensorProto);
    registry.add(kRoomFrameSensorUrn, makeRoomFrameSensorProto);
    registry.add(kRoomGroupUrn, makeRoomGroupProto);
    return install(registry, std::move(base));
}

} // namespace x3d::runtime::ext
#endif // X3D_RUNTIME_EXT_RESOLVER_HPP
