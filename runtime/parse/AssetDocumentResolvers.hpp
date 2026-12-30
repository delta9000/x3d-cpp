// AssetDocumentResolvers.hpp — synchronous, explicitly paired asset loaders.
#ifndef X3D_PARSE_ASSET_DOCUMENT_RESOLVERS_HPP
#define X3D_PARSE_ASSET_DOCUMENT_RESOLVERS_HPP

#include "X3DParse.hpp"
#include "../AssetResolver.hpp"
#include "Inflate.hpp"
#include "InlineExpand.hpp" // inline_detail::isInlineLike
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/DISEntityTypeMapping.hpp"
#include "x3d/nodes/GeoLOD.hpp"

#include <algorithm>
#include <cctype>
#include <exception>
#include <functional>
#include <memory>
#include <new>
#include <optional>
#include <type_traits>
#include <string>
#include <utility>
#include <vector>
#include "RecursionLimits.hpp"

namespace x3d::codec {

/// Pass both callbacks to parseDocument to keep one asset policy across Inline
/// and EXTERNPROTO boundaries. Neither callback falls back to local-file I/O.
struct AssetDocumentResolvers {
  ProtoDeclarationResolver proto;
  runtime::InlineResolver inlineScene;
};

enum class InlineExternProtos { Wait, Defer };

/// Wraps the asset-backed PROTO callback at every document boundary. The
/// supplied base is synchronous; decorators must not retain it after a call.
using ProtoResolverDecorator =
    std::function<ProtoDeclarationResolver(ProtoDeclarationResolver)>;

namespace asset_document_detail {

inline std::size_t schemeEnd(const std::string &url) {
  if (url.empty() || !std::isalpha(static_cast<unsigned char>(url.front())))
    return std::string::npos;
  for (std::size_t i = 1; i < url.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(url[i]);
    // One letter before the colon is a Windows drive (C:\dir, C:/dir), not a
    // scheme: no registered URI scheme has a single letter.
    if (c == ':') return i == 1 ? std::string::npos : i;
    if (!std::isalnum(c) && c != '+' && c != '-' && c != '.') break;
  }
  return std::string::npos;
}

// Normalize only URL path segments, never the authority, query or opaque URN.
// This is lexical URL handling; it performs no filesystem or network access.
inline std::string normalizeUrl(const std::string &url) {
  // A slash in a query/fragment is data, never the start of an authority's
  // path. Split those bytes before locating or normalizing path segments.
  const auto suffixStart = url.find_first_of("?#");
  const std::string address = url.substr(0, suffixStart);
  const auto scheme = schemeEnd(address);
  std::size_t pathStart = 0;
  if (scheme != std::string::npos) {
    if (address.compare(scheme + 1, 2, "//") != 0) return url;
    pathStart = address.find('/', scheme + 3);
    if (pathStart == std::string::npos) return url;
  } else if (address.rfind("//", 0) == 0) {
    pathStart = address.find('/', 2);
    if (pathStart == std::string::npos) return url;
  }
  const std::string path = address.substr(pathStart);
  const bool absolute = !path.empty() && path.front() == '/';
  const bool trailing = !path.empty() &&
      (path.back() == '/' || path == "." || path == ".." ||
       path.ends_with("/.") || path.ends_with("/.."));
  std::vector<std::string> parts;
  for (std::size_t i = 0; i <= path.size();) {
    const auto end = path.find('/', i);
    const std::string part = path.substr(i, end - i);
    if (part == "..") {
      if (!parts.empty() && parts.back() != "..") parts.pop_back();
      else if (!absolute) parts.push_back(part);
    } else if (part != "." && (!part.empty() || (i != 0 && end != std::string::npos))) {
      parts.push_back(part); // preserve significant interior empty URL segments
    }
    if (end == std::string::npos) break;
    i = end + 1;
  }
  std::string result = address.substr(0, pathStart);
  if (absolute) result += '/';
  for (std::size_t i = 0; i < parts.size(); ++i) {
    if (i != 0) result += '/';
    result += parts[i];
  }
  if (trailing && !parts.empty()) result += '/';
  // A relative path such as child/.. still denotes the current directory.
  // Keeping ./ prevents a fetched directory from becoming a file-like base.
  if (trailing && result.empty()) result = "./";
  if (suffixStart != std::string::npos) result += url.substr(suffixStart);
  return result;
}

inline std::string resolveUrl(const std::string &url,
                              const std::string &baseDir) {
  if (schemeEnd(url) != std::string::npos || baseDir.empty())
    return normalizeUrl(url);
  const auto scheme = schemeEnd(baseDir);
  if (url.rfind("//", 0) == 0)
    return normalizeUrl(scheme == std::string::npos
                            ? url : baseDir.substr(0, scheme + 1) + url);
  if (!url.empty() && url.front() == '/') {
    const std::string baseAddress = baseDir.substr(0, baseDir.find_first_of("?#"));
    const auto authorityStart = scheme != std::string::npos &&
        baseAddress.compare(scheme + 1, 2, "//") == 0 ? scheme + 3
        : baseAddress.rfind("//", 0) == 0 ? std::size_t{2} : std::string::npos;
    if (authorityStart != std::string::npos) {
      const auto slash = baseAddress.find('/', authorityStart);
      return normalizeUrl(baseAddress.substr(0, slash) + url);
    }
    return normalizeUrl(url);
  }
  // An opaque source identifier has no relative directory hierarchy.
  if (scheme != std::string::npos &&
      baseDir.compare(scheme + 1, 2, "//") != 0) return normalizeUrl(url);
  return normalizeUrl(baseDir + (baseDir.back() == '/' ? "" : "/") + url);
}

inline std::string documentBaseDir(const std::string &url) {
  const std::string path = url.substr(0, url.find_first_of("?#"));
  const auto scheme = schemeEnd(path);
  if (scheme != std::string::npos) {
    if (path.compare(scheme + 1, 2, "//") != 0) return {};
    if (path.find('/', scheme + 3) == std::string::npos) return path;
  } else if (path.rfind("//", 0) == 0 && path.find('/', 2) == std::string::npos) {
    return path; // an authority-only network-path reference keeps its host
  }
  const auto slash = path.find_last_of('/');
  if (slash == std::string::npos) return {};
  return slash == 0 ? std::string("/") : path.substr(0, slash);
}

struct Policy {
  runtime::extract::AssetResolver assets;
  Encoding hint = Encoding::Unknown;
  // Optional opaque callbacks are copied unchanged through every nested parse.
  // Empty means use the corresponding asset-backed loader, never a file loader.
  ProtoDeclarationResolver protoOverride;
  runtime::InlineResolver inlineOverride;
  ProtoResolverDecorator decorateProto;
  InlineExternProtos inlineExternProtos = InlineExternProtos::Wait;
};

struct Context {
  const Policy &policy;
  std::vector<std::string> active;
  bool pending = false;
  std::string pendingUrl; // the first candidate that answered Pending
};

struct ActiveGuard {
  std::vector<std::string> &active;
  ActiveGuard(std::vector<std::string> &a, const std::string &url) : active(a) {
    active.push_back(url);
  }
  ~ActiveGuard() { active.pop_back(); }
  ActiveGuard(const ActiveGuard &) = delete;
  ActiveGuard &operator=(const ActiveGuard &) = delete;
};

inline std::shared_ptr<runtime::ProtoDeclaration>
resolveProto(Context &, const std::vector<std::string> &, const std::string &);
inline std::shared_ptr<runtime::Scene>
resolveInline(Context &, const std::vector<std::string> &, const std::string &);

// All nested callbacks have an explicitly bounded synchronous lifetime. They
// refer to this invocation's context; no shared ownership cycle or hidden
// thread-local/global loader policy is needed.
inline AssetDocumentResolvers nestedResolvers(Context &context,
                                               ProtoDeclarationResolver independentProto = {}) {
  const bool independent = bool(independentProto);
  AssetDocumentResolvers result{
      independent ? std::move(independentProto)
          : context.policy.protoOverride ? context.policy.protoOverride
          : ProtoDeclarationResolver{[&context](const auto &urls, const auto &base) {
              return resolveProto(context, urls, base);
            }},
      context.policy.inlineOverride ? context.policy.inlineOverride
          : runtime::InlineResolver{[&context](const auto &urls, const auto &base) {
              return resolveInline(context, urls, base);
            }}};
  if (!independent && context.policy.decorateProto)
    result.proto = context.policy.decorateProto(std::move(result.proto));
  return result;
}

inline AssetDocumentResolvers makeResolvers(Policy policy,
                                           std::vector<std::string> active = {});

// A fetched document has no host-facing lifetime of its own. Forward all its
// warning channels as source-qualified prose on the enclosing load channel,
// each with a typed ResourceDiagnostic (ADR-0079): reason Source naming the
// fetched URL, or the nested warning's own typed reason when it has one.
template <class Emit>
void sourceWarnings(const runtime::X3DDocument &doc, const std::string &url,
                    const std::string &baseDir, bool skipInlineCapabilityErrors, Emit emit) {
  using Diagnostic = runtime::extract::ResourceDiagnostic;
  const auto source = [&] {
    Diagnostic d;
    d.reason = Diagnostic::Reason::Source;
    d.sourceUrl = baseDir;
    d.url = url;
    return d;
  };
  const auto nested = [&](const Diagnostic &own) {
    return own.present() ? own : source();
  };
  for (const auto &warning : doc.readerWarnings)
    emit(url + ": " + warning.detail, nested(warning.resource));
  for (const auto &warning : doc.rangeWarnings)
    emit(url + ": " + warning.message(), source());
  for (const auto &warning : doc.protoWarnings)
    emit(url + ": " + warning.instanceName + ": " + warning.detail,
         nested(warning.resource));
  for (const auto &warning : doc.inlineWarnings) {
    if (skipInlineCapabilityErrors &&
        warning.kind == runtime::InlineWarning::Kind::CapabilityMismatch) continue;
    emit(url + ": " + warning.inlineDEF + ": " + warning.detail,
         nested(warning.resource));
  }
}

template <typename Result, typename Select>
std::shared_ptr<Result> resolveDocument(Context &context,
    const std::vector<std::string> &urls, const std::string &baseDir,
    runtime::extract::AssetKind kind, Select select) {
  const bool isInline = kind == runtime::extract::AssetKind::Inline;
  // An Inline whose bytes (or whose document's EXTERNPROTO bytes) are still on
  // their way is pending, not failed: the runtime asks for it again. Pending
  // EXTERNPROTO declarations still stop the whole recursive load.
  const auto pending = [&](const std::string &url) -> std::shared_ptr<Result> {
    if (isInline) throw runtime::InlinePendingError(url);
    if (!context.pending) context.pendingUrl = url;
    context.pending = true;
    return nullptr;
  };
  if (context.pending) return isInline ? pending(urls.empty() ? "" : urls.front()) : nullptr;
  if (context.active.size() >= kMaxNestingDepth) return nullptr;
  std::string cycleUrl;
  for (const auto &raw : urls) {
    const auto hash = raw.find('#');
    const std::string fragment = hash == std::string::npos ? "" : raw.substr(hash + 1);
    const std::string candidate = raw.substr(0, hash);
    if (candidate.empty()) continue;
    const std::string url = resolveUrl(candidate, baseDir);
    if (std::find(context.active.begin(), context.active.end(), url) !=
        context.active.end()) {
      cycleUrl = url;
      continue;
    }
    ActiveGuard guard(context.active, url);
    bool fetched = false;
    try {
      // One top-level parse fetches each URL once (ADR-0099).
      auto *sources = detail::activeParseSources();
      const std::string key = "asset:" + url, finalKey = "final:" + url;
      std::string body, finalUrl;
      bool cached = false;
      if (sources)
        if (const auto hit = sources->find(key); hit != sources->end()) {
          body = hit->second;
          if (const auto to = sources->find(finalKey); to != sources->end()) finalUrl = to->second;
          cached = true;
        }
      if (!cached) {
        const auto result = context.policy.assets(url, kind);
        if (result.pending()) return pending(url);
        if (!result.ready()) continue;
        body.assign(result.bytes.begin(), result.bytes.end());
        finalUrl = result.finalUrl.substr(0, result.finalUrl.find('#'));
        if (sources) {
          sources->emplace(key, body);
          if (!finalUrl.empty()) sources->emplace(finalKey, finalUrl);
          if (auto *meter = parse_meter::active()) ++meter->counts.fileReads;
        }
      }
      fetched = true;
      // A redirected document is the one at its final url: that is the base of
      // its relative urls, and loading it again below itself is a cycle.
      const std::string source = finalUrl.empty() ? url : finalUrl;
      std::optional<ActiveGuard> sourceGuard;
      if (source != url) {
        if (std::find(context.active.begin(), context.active.end(), source) != context.active.end()) {
          cycleUrl = source;
          continue;
        }
        sourceGuard.emplace(context.active, source);
      }
      // A fetched .x3dz/.wrz (or any gzip body) is inflated as parseFile does,
      // under the same decompressed-size ceiling.
      if (isGzip(body)) body = inflateGzip(body, kMaxDecompressedBytes);
      const Encoding enc = context.policy.hint == Encoding::Unknown
          ? sniff(source, body) : context.policy.hint;
      if (enc == Encoding::Unknown) {
        runtime::LoadFailureScope::note(raw, "the content is not X3D in a known encoding");
        continue;
      }
      const bool defer = isInline && context.policy.inlineExternProtos == InlineExternProtos::Defer;
      auto nested = nestedResolvers(context, defer ? makeResolvers(context.policy, context.active).proto
                                                   : ProtoDeclarationResolver{});
      auto doc = detail::parseFetchedDocument(body, enc, documentBaseDir(source), url,
                                              nested.proto, nested.inlineScene);
      if (context.pending) return pending(url);
      if (isInline) detail::requireX3D(doc, url);
      if (defer && !doc.scene.pendingExternProtos.empty()) {
        if (!doc.scene.canResumeExternProtos()) return pending(url);
        doc.scene.pendingProtoResolver = std::move(nested.proto);
      }
      // EXTERNPROTO: only the selected declaration carries the document's
      // warnings (attached after selection below); its siblings are unused.
      std::vector<runtime::ProtoWarning> protoSource;
      if (isInline)
        for (auto &warning : doc.inlineWarnings)
          if (warning.kind == runtime::InlineWarning::Kind::CapabilityMismatch)
            doc.scene.pendingInlineWarnings.push_back(std::move(warning));
      sourceWarnings(doc, url, baseDir, isInline, [&](const std::string &detail,
                                            runtime::extract::ResourceDiagnostic typed) {
        if (kind == runtime::extract::AssetKind::Inline)
          doc.scene.pendingInlineWarnings.push_back(
              {runtime::InlineWarning::Kind::SourceWarning, "", detail, std::move(typed)});
        else
          protoSource.push_back(
              {runtime::ProtoWarning::Kind::SourceWarning, "", detail, std::move(typed)});
      });
      const auto deferred = context.policy.inlineOverride
          ? context.policy.inlineOverride
          : makeResolvers(context.policy, context.active).inlineScene;
      for (const auto &[node, base] : doc.scene.nodeBaseUrls)
        if (auto owned = node.lock(); owned &&
            (runtime::inline_detail::isInlineLike(owned.get()) ||
             dynamic_cast<nodes::GeoLOD *>(owned.get()) ||
             dynamic_cast<nodes::DISEntityTypeMapping *>(owned.get())))
          doc.scene.deferredInlineResolvers.try_emplace(node, deferred);
      if (auto selected = select(std::move(doc), fragment)) {
        if constexpr (std::is_same_v<Result, runtime::ProtoDeclaration>)
          selected->sourceWarnings.insert(selected->sourceWarnings.end(),
                                          protoSource.begin(), protoSource.end());
        return selected;
      }
    } catch (const ParseResourceLimitError &) {
      throw;
    } catch (const runtime::InlinePendingError &) {
      throw;
    } catch (const std::bad_alloc &) {
      throw; // out of memory is not a bad candidate
    } catch (const std::exception &error) {
      // Missing/unparseable candidates and backend failures remain lenient.
      if (context.pending) return pending(url);
      if (fetched) runtime::LoadFailureScope::note(raw, error.what());
    }
  }
  if (!cycleUrl.empty() && kind == runtime::extract::AssetKind::Inline)
    throw runtime::InlineCycleError("Inline cycle rejected: " + cycleUrl, cycleUrl);
  return nullptr;
}

inline std::shared_ptr<runtime::ProtoDeclaration>
resolveProto(Context &context, const std::vector<std::string> &urls,
             const std::string &baseDir) {
  return resolveDocument<runtime::ProtoDeclaration>(context, urls, baseDir,
      runtime::extract::AssetKind::ExternProto,
      [](runtime::X3DDocument doc, const std::string &fragment) {
        if (!fragment.empty()) return doc.scene.findProto(fragment);
        return doc.scene.protoDeclarations.empty()
            ? std::shared_ptr<runtime::ProtoDeclaration>{}
            : doc.scene.protoDeclarations.front();
      });
}

inline std::shared_ptr<runtime::Scene>
resolveInline(Context &context, const std::vector<std::string> &urls,
              const std::string &baseDir) {
  return resolveDocument<runtime::Scene>(context, urls, baseDir,
      runtime::extract::AssetKind::Inline,
      [](runtime::X3DDocument doc, const std::string &) {
        return std::make_shared<runtime::Scene>(std::move(doc.scene));
      });
}

inline AssetDocumentResolvers makeResolvers(Policy policy,
                                           std::vector<std::string> active) {
  if (!policy.assets) policy.assets = runtime::extract::makeNullAssetResolver();
  return {
      [policy, active](const auto &urls, const auto &base) {
        Context context{policy, active, false, {}};
        auto declaration = nestedResolvers(context).proto(urls, base);
        if (context.pending) throw ProtoPendingError(context.pendingUrl);
        return declaration;
      },
      [policy, active = std::move(active)](const auto &urls, const auto &base) {
        Context context{policy, active, false, {}};
        return resolveInline(context, urls, base);
      }};
}

} // namespace asset_document_detail

/// Build both parse-time loaders from one synchronous asset policy. URLs sent
/// to the backend are fragment-free and resolved against the source directory.
/// AssetResult::finalUrl, when set, is the base of a document's own urls.
/// Failed candidates are skipped. A Pending Inline throws InlinePendingError
/// (the Inline loads later). A Pending EXTERNPROTO makes the Inline that
/// needs it pending; in the top-level document it throws ProtoPendingError
/// (the load reports Status::Pending).
/// Defer mounts Inline documents whose pending declarations have scene
/// placements, with a retained loader that can resume them during ticks.
/// The policy is used for every nested Inline/EXTERNPROTO, with no I/O fallback.
inline AssetDocumentResolvers assetResolversFrom(
    runtime::extract::AssetResolver resolver, Encoding hint,
    ProtoResolverDecorator decorateProto,
    InlineExternProtos inlineExternProtos = InlineExternProtos::Wait) {
  return asset_document_detail::makeResolvers(
      {std::move(resolver), hint, {}, {}, std::move(decorateProto), inlineExternProtos});
}

/// Existing callers need no decorator.
inline AssetDocumentResolvers assetResolversFrom(
    runtime::extract::AssetResolver resolver, Encoding hint = Encoding::Unknown) {
  return assetResolversFrom(std::move(resolver), hint, {});
}

} // namespace x3d::codec
#endif // X3D_PARSE_ASSET_DOCUMENT_RESOLVERS_HPP
