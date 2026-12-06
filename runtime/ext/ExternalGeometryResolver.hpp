// Lazy ExternalGeometry materialization. The extension depends on core.
// Candidates are considered in authored order. The first decoded mesh or
// Pending fetch ends the attempt. Only Pending retries on later ticks.
#ifndef X3D_RUNTIME_EXT_EXTERNAL_GEOMETRY_RESOLVER_HPP
#define X3D_RUNTIME_EXT_EXTERNAL_GEOMETRY_RESOLVER_HPP

#include "ExternalGeometry.hpp"      // x3d::runtime::ext::ExternalGeometry
#include "codecs/StlReader.hpp"      // x3d::runtime::ext::parseStlBinary
#include "PackedMesh.hpp"            // x3d::runtime::extract::{ExternalGeometryRequest, ExternalGeometryResult}

#include <cctype>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>

namespace x3d::runtime::ext {
namespace external_geometry_detail {

using extract::AssetKind;
using extract::AssetResult;
using extract::ExternalGeometryRequest;
using extract::ExternalGeometryResult;
using extract::PackedMesh;
using extract::ResourceDiagnostic;
using extract::ResourceRequest;
using extract::resolveCandidates;

struct Cache {
    std::mutex mutex;
    std::unordered_map<std::string, PackedMesh> meshes;
};

inline ExternalGeometryResult resolveStl(const ExternalGeometryRequest& request,
                                         Cache* cache = nullptr) {
    using Reason = ResourceDiagnostic::Reason;
    ResourceDiagnostic diagnostic;
    diagnostic.sourceUrl = request.baseUrl;
    if (request.node) {
        diagnostic.nodeType = request.node->nodeTypeName();
        diagnostic.nodeDEF = request.node->getDEF();
    }

    const auto* node = dynamic_cast<const ExternalGeometry*>(request.node);
    if (!node) {
        diagnostic.reason = Reason::Unsupported;
        return ExternalGeometryResult::unsupported(std::move(diagnostic));
    }
    diagnostic.field = "url";

    const MFString urls = node->getUrl();
    std::size_t unsupported = urls.size();
    std::size_t unresolved = urls.size();
    std::size_t malformed = urls.size();
    PackedMesh mesh;

    ResourceRequest resource;
    resource.baseUrl = request.baseUrl;
    resource.kind = AssetKind::ExternalGeometry;
    resource.source = request.node;
    resource.field = diagnostic.field;

    // Candidate success requires a decoded mesh. Return Failed to the
    // shared walker for unsupported formats and bytes that cannot decode.
    const AssetResult resolved = resolveCandidates(
        [&](const ResourceRequest& candidate) -> AssetResult {
            const std::string& url = candidate.url;
            if (url.size() < 4 || url[url.size() - 4] != '.' ||
                std::tolower(static_cast<unsigned char>(url[url.size() - 3])) != 's' ||
                std::tolower(static_cast<unsigned char>(url[url.size() - 2])) != 't' ||
                std::tolower(static_cast<unsigned char>(url[url.size() - 1])) != 'l') {
                if (unsupported == urls.size()) unsupported = candidate.candidate;
                return AssetResult::makeFailed();
            }

            // The same relative url names different files under different
            // documents, so the cache key includes the requesting base.
            const std::string cacheKey = candidate.baseUrl + '\n' + url;
            if (cache) {
                std::scoped_lock lock(cache->mutex);
                const auto found = cache->meshes.find(cacheKey);
                if (found != cache->meshes.end()) {
                    mesh = found->second;
                    return AssetResult::makeReady({});
                }
            }
            if (!request.resourceResolver) return AssetResult::makePending();
            AssetResult bytes = request.resourceResolver(candidate);
            if (bytes.pending()) return bytes;
            if (bytes.failed()) {
                if (unresolved == urls.size()) unresolved = candidate.candidate;
                return bytes;
            }

            mesh = parseStlBinary(bytes.bytes);
            if (mesh.empty()) {
                if (malformed == urls.size()) malformed = candidate.candidate;
                return AssetResult::makeFailed();
            }
            if (cache) {
                std::scoped_lock lock(cache->mutex);
                const auto entry = cache->meshes.try_emplace(cacheKey, std::move(mesh)).first;
                mesh = entry->second;
            }
            return AssetResult::makeReady({});
        },
        urls, std::move(resource));

    if (resolved.ready()) return ExternalGeometryResult(std::move(mesh));
    if (resolved.pending()) return ExternalGeometryResult::pending();
    if (malformed < urls.size()) {
        diagnostic.reason = Reason::Malformed;
        diagnostic.url = urls[malformed];
    } else if (unresolved < urls.size()) {
        diagnostic.reason = Reason::Unresolved;
        diagnostic.url = urls[unresolved];
    } else if (unsupported < urls.size()) {
        diagnostic.reason = Reason::Unsupported;
        diagnostic.url = urls[unsupported];
        return ExternalGeometryResult::unsupported(std::move(diagnostic));
    } else {
        diagnostic.reason = Reason::Unresolved;
    }
    return ExternalGeometryResult::failed(std::move(diagnostic));
}

} // namespace external_geometry_detail

// Contextual lookups use the requesting session's resource policy on every ask.
inline std::function<x3d::runtime::extract::ExternalGeometryResult(
    const x3d::runtime::extract::ExternalGeometryRequest&)>
makeExternalGeometryResolver() {
    return [](const x3d::runtime::extract::ExternalGeometryRequest& request) {
        return external_geometry_detail::resolveStl(request);
    };
}

// Legacy factory for hosts that inject bytes here. The captured resolver has
// priority over the legacy call-site resolver and has its own success cache.
inline std::function<x3d::runtime::extract::ExternalGeometryResult(
    const X3DNode*, x3d::runtime::extract::AssetResolver)>
makeExternalGeometryResolver(x3d::runtime::extract::AssetResolver bytesResolver) {
    using extract::AssetResolver;
    using extract::ResourceRequest;
    using extract::resourceResolverFrom;
    return [bytes = resourceResolverFrom(std::move(bytesResolver)),
            cache = std::make_shared<external_geometry_detail::Cache>()](
               const X3DNode* node, AssetResolver siteResolver) {
        if (!bytes) {
            return external_geometry_detail::resolveStl(
                {node, {}, resourceResolverFrom(std::move(siteResolver))});
        }
        return external_geometry_detail::resolveStl(
            {node, {}, [&bytes](const ResourceRequest& request) { return bytes(request); }},
            cache.get());
    };
}

} // namespace x3d::runtime::ext
#endif // X3D_RUNTIME_EXT_EXTERNAL_GEOMETRY_RESOLVER_HPP
