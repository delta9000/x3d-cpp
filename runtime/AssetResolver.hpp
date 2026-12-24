// Caller-owned asset-byte callback; see ADR-0023.
// Render-time requests may return Pending and are retried without blocking.
// Inline/EXTERNPROTO requests run synchronously inside a parse or tick.
// AssetDocumentResolvers supplies fragment-free URLs relative to the source
// directory. Pending leaves an Inline unloaded until a later tick, and makes a
// top-level EXTERNPROTO load report Pending (ADR-0101).
#ifndef X3D_RUNTIME_EXTRACT_ASSET_RESOLVER_HPP
#define X3D_RUNTIME_EXTRACT_ASSET_RESOLVER_HPP

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime::extract {

// What kind of asset is being requested. Lets one resolver branch on intent
// (e.g. a texture cache vs an Inline scene-graph fetch) and pick a sync-vs-async
// policy per the two invocation contracts documented above.
enum class AssetKind {
  Texture,       // ImageTexture / Appearance.texture URL — contract (A), render-time.
  Movie,         // MovieTexture URL — contract (A), render-time (descriptor-only PoC).
  Inline,        // Inline node url — contract (B); Pending defers the Inline to a later tick.
  ExternProto,   // EXTERNPROTO url — contract (B); Pending makes the Inline or load pending.
  ExternalGeometry, // external mesh blob for an ExternalGeometry node — contract (A), lazy materialize.
  Audio,         // AudioClip url — contract (A); decoded app-side via AudioDecoder.
  Shader,        // ShaderPart / ShaderProgram url — contract (A): Pending retries.
  Anchor,        // Anchor activation provenance. The SDK never fetches this kind.
  Font,          // FontLibrary url (X3D 4.1) — contract (A): Pending retries.
  Script,        // Script url entry (§29.4.1) — Pending retries on a later tick.
  Metadata,      // GeoMetadata hypertext link (§25.3.5).
};

// The lifecycle state of a resolve. On the render-time paths (contract A)
// Pending retries later. On the document path (contract B) a Pending Inline
// stays unloaded and a session asks again on a later tick; a Pending
// EXTERNPROTO makes its Inline pending, or the top-level load report Pending.
enum class AssetStatus {
  Ready,   // `bytes` carry the resolved asset.
  Pending, // not ready yet; asked again later. `bytes` empty.
  Failed,  // resolution failed (missing file, bad URL, IO error). `bytes` empty.
};

// The result of resolving one url. A status + the raw bytes (still encoded,
// e.g. a PNG/JPEG byte stream for a Texture — the consumer DECODES; the SDK
// never decodes either). For Pending/Failed `bytes` is empty.
struct AssetResult {
  AssetStatus status = AssetStatus::Failed;
  std::vector<std::uint8_t> bytes;
  // Where the bytes came from when that is not the requested url, such as the
  // end of a redirect chain. A document's relative urls resolve against it.
  // Empty: the requested url.
  std::string finalUrl = {};

  bool ready() const { return status == AssetStatus::Ready; }
  bool pending() const { return status == AssetStatus::Pending; }
  bool failed() const { return status == AssetStatus::Failed; }

  // Convenience constructors for the common cases.
  static AssetResult makeReady(std::vector<std::uint8_t> b, std::string finalUrl = {}) {
    return AssetResult{AssetStatus::Ready, std::move(b), std::move(finalUrl)};
  }
  static AssetResult makePending() {
    return AssetResult{AssetStatus::Pending, {}};
  }
  static AssetResult makeFailed() { return AssetResult{AssetStatus::Failed, {}}; }
};

// Caller-owned, copyable callback with the render-time and parse-time contracts above.
// Runs on the thread inside the session call that needs the asset, so one shared by
// sessions on different threads must allow concurrent calls.
using AssetResolver =
    std::function<AssetResult(const std::string &url, AssetKind kind)>;

/**
 * @brief Marks the asset requests made while it lives as an autoRefresh (§9.3.2).
 * @details A host that caches by url reads current() in its resolver: 0 for an
 *          ordinary request, else a number that is larger for a later refresh
 *          and the same while one refresh waits for its bytes. It fetches the
 *          url again when the number is above the one it last fetched for. The
 *          runtime sets it; each thread has its own.
 */
class RefreshScope {
public:
  explicit RefreshScope(std::uint64_t refresh);
  ~RefreshScope();
  RefreshScope(const RefreshScope &) = delete;
  RefreshScope &operator=(const RefreshScope &) = delete;

  static std::uint64_t current();

private:
  std::uint64_t outer_;
};

// Contextual render-time variant, currently used by LoadSensor. Authored URL,
// intent, and the watched node's source directory; the host owns resolution.
// Parse-time loaders already pass resolved URLs to the legacy AssetResolver.
using AssetResolverWithBase = std::function<AssetResult(
    const std::string &url, AssetKind kind, const std::string &baseUrl)>;

// ResourceRequest — one authored URL candidate with its provenance (ADR-0079).
// For byte resolution the SDK walks an authored MFString in order and asks once
// per non-empty entry, stopping at the first Ready (or Pending for this attempt).
// `url` is the entry verbatim; the SDK never joins it with `baseUrl`, never
// widens a root and never fetches on its own: the host resolves, confines and
// reads. `source` is borrowed from the scene and only valid during the call.
struct ResourceRequest {
  std::string url;      // authored entry, verbatim
  std::string baseUrl;  // directory of the document that authored `url`
  AssetKind kind = AssetKind::Texture;
  const x3d::nodes::X3DNode *source = nullptr; // authoring node (borrowed)
  std::string field;    // authoring field, e.g. "url" or "frontUrl"
  std::size_t candidate = 0;  // index of `url` in the authored list
  std::size_t candidates = 1; // size of the authored list
};

// The uniform host callback over ResourceRequest. Same Ready/Pending/Failed
// contract as AssetResolver for the request's kind.
using ResourceResolver = std::function<AssetResult(const ResourceRequest &)>;

// Adapters so a host that wrote one of the older callbacks keeps working where
// a ResourceResolver is expected. A null input yields a null resolver.
inline ResourceResolver resourceResolverFrom(AssetResolverWithBase r) {
  if (!r) return {};
  return [r = std::move(r)](const ResourceRequest &q) {
    return r(q.url, q.kind, q.baseUrl);
  };
}
inline ResourceResolver resourceResolverFrom(AssetResolver r) {
  if (!r) return {};
  return [r = std::move(r)](const ResourceRequest &q) { return r(q.url, q.kind); };
}

// resolveCandidates — ask `resolver` for each non-empty entry of `urls` in
// authored order, filling the per-candidate fields of `request` (url, candidate,
// candidates). Returns the first Ready or Pending result, else Failed; `chosen`
// receives the index of the answering entry (urls.size() when none answered).
// A null resolver answers Pending: the host has not wired one yet.
inline AssetResult resolveCandidates(const ResourceResolver &resolver,
                                     const std::vector<std::string> &urls,
                                     ResourceRequest request,
                                     std::size_t *chosen = nullptr) {
  if (chosen) *chosen = urls.size();
  if (!resolver) return AssetResult::makePending();
  request.candidates = urls.size();
  for (std::size_t i = 0; i < urls.size(); ++i) {
    if (urls[i].empty()) continue;
    request.url = urls[i];
    request.candidate = i;
    AssetResult r = resolver(request);
    if (r.ready() || r.pending()) {
      if (chosen) *chosen = i;
      return r;
    }
  }
  return AssetResult::makeFailed();
}

// ResourceDiagnostic — a typed resource-load report, so a host can count and
// present failures without parsing prose (ADR-0079). It rides on the existing
// warning channels (InlineWarning, ProtoWarning) and on consumer-specific
// lists; `detail` keeps the human-readable text those channels always had.
struct ResourceDiagnostic {
  enum class Reason : std::uint8_t {
    None,        // not a resource diagnostic (the default on older channels)
    Unresolved,  // no candidate resolved, or an Anchor Viewpoint was missing
    Pending,     // a candidate answered Pending where only Ready/Failed is legal
    Malformed,   // bytes arrived but could not be decoded/parsed
    Unsupported, // the format or node type is not handled by the resolver
    Cycle,       // the load would recurse into a document already loading
    Source,      // a warning reported inside a fetched child document
    CapabilityMismatch, // the candidate requires components beyond its containing world
    InterfaceMismatch,  // the EXTERNPROTO declaration and resolved field disagree
  };
  Reason reason = Reason::None;
  std::string sourceUrl; // base of the document that authored the request
  std::string url;       // the candidate concerned; empty for the whole list
  std::string nodeType;  // e.g. "Inline", "ExternProtoDeclare", "Anchor"
  std::string nodeDEF;   // DEF of the authoring node (EXTERNPROTO: its name)
  std::string field;     // authoring field, e.g. "url"

  bool present() const { return reason != Reason::None; }
  bool isAuthoredNameConflict() const {
    return reason == Reason::Malformed && (field == "DEF" ||
           (field == "AS" && (nodeType == "IMPORT" || nodeType == "EXPORT")));
  }
  bool isAuthoredStatementError() const {
    return reason == Reason::Malformed && ((nodeType == "IMPORT" && field == "inlineDEF") ||
           (nodeType == "EXPORT" && field == "localDEF") ||
           (nodeType == "X3D" && field == "header"));
  }
  bool isAuthoredRouteOrderError() const {
    return reason == Reason::Malformed && nodeType == "ROUTE" &&
           (field == "fromNode" || field == "toNode");
  }
  bool isAuthoredProtoFieldNameError() const {
    return reason == Reason::Malformed && field == "field" &&
           (nodeType == "ProtoDeclare" || nodeType == "ExternProtoDeclare");
  }
  bool isAuthoredDocumentError() const {
    return isAuthoredNameConflict() || isAuthoredStatementError() || isAuthoredRouteOrderError() ||
           isAuthoredProtoFieldNameError() ||
           (reason == Reason::Malformed && nodeType == "Script" && field == "name");
  }
};

// default stub: makeNullAssetResolver() returns a callable that always answers
// makeFailed() — the IO-free default, mirroring makeNullTextureResolver(). The
// SDK ships no concrete backend (a local-file/HTTP/S3 resolver is a backend, kept
// out of the public headers, ADR — IO-free SDK); an app or embedder injects one.
// A null std::function is not legal to call — always use this stub as the default.
inline AssetResolver makeNullAssetResolver() {
  return [](const std::string &, AssetKind) { return AssetResult::makeFailed(); };
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_ASSET_RESOLVER_HPP
