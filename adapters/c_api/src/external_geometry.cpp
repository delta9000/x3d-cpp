// External geometry for C hosts: the host's x3d_external_geometry_handler, or
// the SDK's binary STL reader when the library has the ext layer.
#include "c_api_internal.hpp"

#include "FieldRead.hpp"
#include "PackedMesh.hpp"
#include "X3DProto.hpp"

#if defined(X3D_HAVE_EXT)
#include "ExternalGeometryResolver.hpp"
#include "io/file/FileResolver.hpp"
#endif

#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace x3d::c_api {
namespace {

using runtime::extract::ComponentType;
using runtime::extract::ExternalGeometryRequest;
using runtime::extract::ExternalGeometryResult;
using runtime::extract::PackedMesh;
using runtime::extract::ResourceDiagnostic;
using runtime::extract::VertexAttrib;
using runtime::extract::VertexBufferView;

// Bytes the slab views can reach. The extractor validates the layout against
// these copies, so a short or inconsistent description becomes a typed
// Malformed failure rather than a read past the host's buffer.
std::vector<uint8_t> slab(const uint8_t *data, size_t size) {
  if (!data || !size) return {};
  return std::vector<uint8_t>(data, data + size);
}

VertexBufferView viewOf(const x3d_packed_attribute &a, uint32_t count) {
  VertexBufferView view;
  view.byte_offset = a.byte_offset;
  view.byte_stride = a.byte_stride;
  view.component_type = static_cast<ComponentType>(a.component_type);
  view.components_per_vertex = a.components;
  view.normalized = a.normalized != 0;
  view.vertex_count = count;
  return view;
}

runtime::extract::Topology topologyOf(x3d_topology t) {
  switch (t) {
  case X3D_LINES: return runtime::extract::Topology::Lines;
  case X3D_POINTS: return runtime::extract::Topology::Points;
  default: return runtime::extract::Topology::Triangles;
  }
}

ExternalGeometryResult malformed(const ExternalGeometryRequest &request) {
  ResourceDiagnostic diagnostic;
  diagnostic.reason = ResourceDiagnostic::Reason::Malformed;
  diagnostic.sourceUrl = request.baseUrl;
  if (request.node) {
    diagnostic.nodeType = request.node->nodeTypeName();
    diagnostic.nodeDEF = request.node->getDEF();
  }
  return ExternalGeometryResult::failed(std::move(diagnostic));
}

ExternalGeometryResult packedFrom(const ExternalGeometryRequest &request,
                                  const x3d_packed_mesh &m, size_t maxVertices) {
  // An unnamed topology or a count past the mesh limit is malformed.
  if (m.topology > X3D_POINTS) return malformed(request);
  if (m.vertex_count > maxVertices || m.index_count > std::numeric_limits<uint32_t>::max() / 4)
    return malformed(request);
  PackedMesh mesh;
  for (size_t slot = 0; slot < X3D_PACKED_SLOTS; ++slot) {
    const auto &a = m.attributes[slot];
    if (!a.data) continue;
    mesh.set_attrib(static_cast<VertexAttrib>(slot), viewOf(a, m.vertex_count),
                    slab(a.data, a.size));
  }
  if (m.indices && m.index_count) {
    mesh.index_data = slab(m.indices, m.index_size);
    mesh.index_view.component_type = static_cast<ComponentType>(m.index_type);
    mesh.index_view.components_per_vertex = 1;
    mesh.index_view.vertex_count = m.index_count;
    mesh.index_count = m.index_count;
  }
  mesh.vertex_count = m.vertex_count;
  mesh.topology = topologyOf(m.topology);
  mesh.ccw = m.ccw != 0;
  mesh.solid = m.solid != 0;
  // The extractor rejects a layout PackedMeshView does not accept.
  return ExternalGeometryResult(std::move(mesh));
}

// A reflected field, or the fieldValue of an instance whose PROTO did not
// expand (an EXTERNPROTO the loader could not resolve).
template <class T> std::optional<T> fieldOf(const sdk::X3DNode &node, const char *name) {
  if (const auto *field = runtime::findField(node, name))
    if (runtime::FieldRef<T> value(node, *field); value) return *value;
  if (const auto *instance = dynamic_cast<const runtime::ProtoInstanceTemplate *>(&node))
    for (const auto &value : instance->instance.fieldValues)
      if (value.name == name)
        if (const auto *typed = std::any_cast<T>(&value.value)) return *typed;
  return std::nullopt;
}

ExternalGeometryResult askHost(x3d_session &state, x3d_external_geometry_handler handler,
                               void *user, size_t maxVertices,
                               const ExternalGeometryRequest &request) {
  const auto *node = request.node;
  if (!node) return ExternalGeometryResult::unsupported();
  const auto urls = fieldOf<x3d::core::MFString>(*node, "url").value_or(x3d::core::MFString{});
  const auto contentType = fieldOf<x3d::core::SFString>(*node, "contentType").value_or("");
  std::vector<const char *> urlViews;
  urlViews.reserve(urls.size());
  for (const auto &url : urls) urlViews.push_back(url.c_str());
  std::string typeName = node->nodeTypeName();
  if (const auto *instance = dynamic_cast<const runtime::ProtoInstanceTemplate *>(node))
    typeName = instance->instance.name;
  const x3d_external_geometry_request view{
      state.runtime ? handleFor(state, node) : nullptr, typeName.c_str(),
      request.baseUrl.c_str(), urlViews.data(), urlViews.size(), contentType.c_str()};
  x3d_packed_mesh mesh{};
  const bool outer = std::exchange(state.inHook, true);
  const auto status = handler(user, &view, &mesh);
  state.inHook = outer;
  switch (status) {
  case X3D_RESOURCE_READY: return packedFrom(request, mesh, maxVertices);
  case X3D_RESOURCE_PENDING: return ExternalGeometryResult::pending();
  default: {
    ResourceDiagnostic diagnostic;
    diagnostic.sourceUrl = request.baseUrl;
    diagnostic.nodeType = typeName;
    diagnostic.nodeDEF = node->getDEF();
    return ExternalGeometryResult::failed(std::move(diagnostic));
  }
  }
}

} // namespace

void configureExternalGeometry(x3d_session &session, sdk::SessionOptions &options,
                               const x3d_session_options *opts) {
  auto &mesh = options.meshOptions;
  if (hasOption(opts, offsetof(x3d_session_options, external_geometry_user), sizeof(void *)) &&
      opts->external_geometry) {
    mesh.externalGeometryResolverWithContext =
        [state = &session, handler = opts->external_geometry, user = opts->external_geometry_user,
         limit = mesh.maxMeshVertices](const ExternalGeometryRequest &request) {
          return askHost(*state, handler, user, limit, request);
        };
    return;
  }
#if defined(X3D_HAVE_EXT)
  // Without a resource handler, the request's own directory confines reads,
  // so a nested Inline's relative url names a file beside that Inline.
  mesh.externalGeometryResolverWithContext = [](ExternalGeometryRequest request) {
    if (!request.resourceResolver)
      request.resourceResolver = [](const runtime::extract::ResourceRequest &r) {
        return runtime::io::file::detail::readLocalAsset(
            r.url, r.baseUrl, x3d::codec::detail::activeConfineRoot());
      };
    return runtime::ext::makeExternalGeometryResolver()(request);
  };
#endif
}

} // namespace x3d::c_api
