// Encoding detection and dispatch for X3D documents and files.
#ifndef X3D_PARSE_HPP
#define X3D_PARSE_HPP

#include "../InlineResolver.hpp"
#include "Encoding.hpp"
#include "X3DDocument.hpp"
#include "X3DProtoResolver.hpp"
#include "X3DReader.hpp"
#include "../RecursionLimits.hpp"
#include "../SceneTextFactory.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace x3d::codec {

/// Shared by all synchronous nested parseFile/parseDocument calls, including
/// custom resolvers. Counts the top-level document in depth. Input bytes include
/// every attempted file read and memory document; gzip additionally charges its
/// decoded bytes. Limits bound input work, not the resulting scene's heap size.
/// Only the outermost call chooses limits; each independent call resets them.
/// Exhaustion throws ParseResourceLimitError naming the limit, never a
/// recoverable URL warning. A set cancel flag or a passed deadline in `budget`
/// throws OperationCancelled (a ParseResourceLimitError) at the next charge.
/// Work counts (`maxNodes`, `maxProtoInstances`, `maxInlineLoads`) cover every
/// nested Inline and EXTERNPROTO document and PROTO expansion. ADR-0099.
struct ParseLimits {
  std::size_t maxDocumentDepth = 64;
  std::size_t maxInputBytes = 256u * 1024u * 1024u;
  /// Built-in nodes created: read, cloned by PROTO expansion, or Inline groups.
  std::size_t maxNodes = 10'000'000;
  /// PROTO instances expanded, nested body instances counted per expansion.
  std::size_t maxProtoInstances = 1'000'000;
  /// Inline and InlineGeometry loads attempted.
  std::size_t maxInlineLoads = 10'000;
  /// Largest field value: MF value tokens, or SF/MFString characters.
  std::size_t maxFieldElements = 64u * 1024u * 1024u;
  /// MF element and string bytes copied by PROTO expansion, summed over every
  /// instance: body fields, author fields and values forwarded through IS.
  std::size_t maxClonedFieldBytes = 512u * 1024u * 1024u;
  Budget budget;
};

/// Construct the reader for a known encoding, or null for Unknown.
std::unique_ptr<X3DReader> makeReader(Encoding enc);

/// Remove one leading UTF-8 BOM in place, preserving all other bytes.
/// Hosts that preprocess source before parsing can use the same normalization.
void stripUtf8Bom(std::string &text);

namespace detail {
/// Raw bytes fetched during the parse running on this thread, by file path or
/// "asset:" URL; null outside a parse. One top-level parse reads each source
/// once and parses each use afresh (ADR-0099).
std::unordered_map<std::string, std::string> *activeParseSources();
/// Parse bytes fetched from a known URL, preserving the identity of each
/// top-level declaration across independent resolutions of that source.
runtime::X3DDocument parseFetchedDocument(
    const std::string &text, Encoding hint, const std::string &baseUrl,
    const std::string &documentUrl, const ProtoDeclarationResolver &resolver,
    const runtime::InlineResolver &inlineResolver);
} // namespace detail

namespace detail {
/// Confinement root for the default local resolvers (ADR-0038). The
/// outermost parseFile/parseDocument sets it (default: the top-level file's own
/// directory; a trusted tool may widen it); nested re-parses driven by the
/// resolvers inherit it, so `../` confinement is measured against one stable
/// root rather than narrowing per hop. Empty when parsing from memory with no
/// base — the confine helper then falls back to the per-call baseUrl.
inline std::string &activeConfineRoot() {
  static thread_local std::string r;
  return r;
}
} // namespace detail

/// Default EXTERNPROTO resolver: resolves file-like urls relative to `baseUrl`,
/// parses the target, and returns its matching ProtoDeclaration. http/https/urn
/// urls are skipped (embedder-override territory). Lenient: a
/// missing/unparsable candidate is skipped rather than thrown. A thread_local
/// active-file stack bounds cross-file EXTERN cycles (A.x3d#P -> B.x3d#Q ->
/// A.x3d#P ...).
std::shared_ptr<runtime::ProtoDeclaration>
localFileProtoResolver(const std::vector<std::string> &urls,
                       const std::string &baseUrl);

/// Default Inline resolver: resolve file-like urls relative to `baseUrl`, parse
/// the target, return its Scene. Like localFileProtoResolver above, resolved
/// paths are confined to the SEC-3 confinement root (bare absolute paths and
/// escapes above the root are rejected, and the canonical path doubles as the
/// cycle-guard key). http/https/urn skipped (embedder territory). A
/// thread_local active-file stack makes self-referential / indirect Inline
/// loops terminate (ISO 19775-1 §9.4.2: browsers shall not honor such loops).
std::shared_ptr<runtime::Scene>
localFileInlineResolver(const std::vector<std::string> &urls,
                        const std::string &baseUrl);

/// Parse a document from in-memory text. If `hint` is Unknown the encoding is
/// resolved by content sniffing. After the document is built (and range
/// warnings collected) any captured PROTO/EXTERNPROTO instances are expanded in
/// place via `resolver`, with relative EXTERN urls resolved against `baseUrl`
/// (the directory of the source file when called through parseFile). Throws
/// std::runtime_error when the encoding cannot be determined; PROTO expansion itself is lenient (diagnostics land in
/// doc.protoWarnings). `inlineResolver` mirrors the proto resolver seam: an
/// embedder can supply a custom Inline loader (network fetch, virtual FS,
/// etc.); the default falls back to the file-local resolver. Recursive custom
/// loaders must pass both intended callbacks on every nested parse; use
/// AssetDocumentResolvers.hpp's paired assetResolversFrom for one asset policy
/// across both kinds of load, without an implicit local-file fallback.
runtime::X3DDocument parseDocument(
    const std::string &text, Encoding hint = Encoding::Unknown,
    const std::string &baseUrl = "",
    const ProtoDeclarationResolver &resolver = localFileProtoResolver,
    const runtime::InlineResolver &inlineResolver = localFileInlineResolver,
    const std::string &confineRoot = "",
    const ParseLimits &limits = {});

/// Scene text created at run time, parsed into a document. A fragment is
/// accepted: XML without an <X3D> element is wrapped in one, and ClassicVRML
/// without a header line receives a header. Fragments inherit `containing`'s
/// declarations, and with them content must fit those declarations. PROTOs
/// declared in the text are expanded; Inline and EXTERNPROTO urls are not
/// fetched. Throws std::runtime_error when the text yields no nodes,
/// std::invalid_argument for content beyond `containing`, and whatever
/// parseDocument throws (OperationCancelled once `limits.budget` stops).
runtime::X3DDocument parseSceneText(const std::string &text, const ParseLimits &limits,
                                    runtime::ModelCapabilities containing = {});

/// A parser for the SAI Browser.createX3DFromString / createVrmlFromString
/// services (pass it to ScriptSystem::setSceneFactory): parseSceneText with the
/// calling Script's deadline, returning the root nodes. The text's ROUTEs,
/// IMPORT/EXPORT and Script author fields are not carried over
/// (RuntimeSession::createNodes keeps them).
runtime::SceneTextFactory::Simple makeStringSceneFactory();

/// The world SAI Browser.replaceWorld names (ISO/IEC 19777-1 clause 6):
/// `roots` written as an XML document and read back, so the result shares no
/// node with the scene they came from. `authorFields` is the store that holds
/// the nodes' author-declared fields (their scene's Scene::authorFields), so
/// Script and PROTO interface values carry over. ROUTEs do not: a node list
/// carries none. Inline and EXTERNPROTO urls in the copy load through the
/// given resolvers against `baseUrl`. An empty list (null entries are
/// skipped) gives an empty scene. Throws whatever parseDocument throws.
runtime::X3DDocument documentFromNodes(
    const std::vector<std::shared_ptr<x3d::nodes::X3DNode>> &roots,
    std::shared_ptr<runtime::DynamicFieldStore> authorFields,
    const std::string &baseUrl, const ProtoDeclarationResolver &protoResolver,
    const runtime::InlineResolver &inlineResolver, const ParseLimits &limits = {});

/// The file named to parseFile could not be opened or read. Nested Inline and
/// EXTERNPROTO reads report through their own warnings instead.
class FileReadError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

/// Read a file, sniff its encoding from path + content (content wins when
/// confident), and parse it. gzip-compressed input (gzip magic 0x1f 0x8b) is
/// inflated in memory before sniffing, so a `.wrl.gz` / `.x3d.gz` / `.x3dv.gz`
/// payload parses transparently. Throws std::runtime_error if the file cannot
/// be opened, the gzip stream is corrupt, or its encoding cannot be determined.
///
/// `confineRoot` bounds where the default Inline/EXTERNPROTO resolvers may read
/// (ADR-0038). Empty (the default) confines includes to this file's own
/// directory — a tight, secure default that blocks `../` cross-directory reads.
/// A tool parsing a trusted content tree passes the tree root so that `../`
/// references which stay within it resolve; absolute paths and escapes above
/// the root are rejected either way. Only the outermost parseFile establishes
/// the root; nested re-parses driven by the resolvers inherit it.
runtime::X3DDocument parseFile(const std::string &path,
                             const std::string &confineRoot = "",
                             const ParseLimits &limits = {});

/// The same with the PROTO and Inline loaders the document's EXTERNPROTO,
/// Inline and InlineGeometry urls go to (the overload above passes
/// localFileProtoResolver and localFileInlineResolver). Each loader decides
/// what its nested documents use.
runtime::X3DDocument parseFile(const std::string &path, const std::string &confineRoot,
                               const ParseLimits &limits,
                               const ProtoDeclarationResolver &resolver,
                               const runtime::InlineResolver &inlineResolver);

/**
 * @brief The outcome of loading a document without exceptions.
 * @details `status` says which stage failed: the file read (IoError), the
 *          readers (ParseError), a ParseLimits limit (LimitExceeded), or the
 *          limits' Budget cancel flag or deadline (Cancelled).
 *          `message` is the reason; `document` is meaningful only when ok().
 */
struct LoadResult {
  /// Pending: an EXTERNPROTO in the document has bytes still on their way
  /// (Scene::pendingExternProtos, also in the message). The document is the
  /// partial result; load again once the asset resolver has the bytes.
  enum class Status : std::uint8_t { Ok, IoError, ParseError, LimitExceeded, Cancelled,
                                     Pending };
  Status status = Status::Ok;
  std::string message;
  runtime::X3DDocument document;
  bool ok() const { return status == Status::Ok; }
  explicit operator bool() const { return ok(); }
};

/// "ok", "io-error", "parse-error", "limit-exceeded", "cancelled" or "pending".
const char *loadStatusName(LoadResult::Status status);

/// parseFile, reporting failure in the result instead of throwing (except
/// std::bad_alloc).
LoadResult loadFile(const std::string &path, const std::string &confineRoot = "",
                    const ParseLimits &limits = {});

/// parseDocument with the default loaders, reporting failure in the result.
LoadResult loadDocument(const std::string &text, Encoding hint = Encoding::Unknown,
                        const std::string &baseUrl = "", const ParseLimits &limits = {});

/// parseDocument with the given loaders, reporting failure in the result.
LoadResult loadDocument(const std::string &text, Encoding hint, const std::string &baseUrl,
                        const ProtoDeclarationResolver &resolver,
                        const runtime::InlineResolver &inlineResolver,
                        const ParseLimits &limits = {});

} // namespace x3d::codec

#endif // X3D_PARSE_HPP
