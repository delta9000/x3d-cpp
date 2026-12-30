// Encoding detection and dispatch for X3D documents and files.
#ifndef X3D_PARSE_HPP
#define X3D_PARSE_HPP

#include "../InlineResolver.hpp"
#include "Encoding.hpp"
#include "ParseLimits.hpp"
#include "X3DDocument.hpp"
#include "X3DProtoResolver.hpp"
#include "X3DReader.hpp"
#include "../SceneTextFactory.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace x3d::codec {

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
/// Throws std::runtime_error when `doc`, read from `source`, is not X3D: no root
/// element, root object or file header, and no X3D node or PROTO after it. An
/// HTML error page reads as such a document. Every Inline loader calls this, so
/// that the next url is tried (ISO/IEC 19775-1 §9.3.2).
void requireX3D(const runtime::X3DDocument &doc, const std::string &source);
/// Moves the warnings of a document that an Inline loads from `path` to its scene's
/// pendingInlineWarnings, for the document around it: authored errors, profile and
/// interface mismatches, and urls that gave nothing. Every loader of local files
/// calls this before it hands the scene on.
void keepChildWarnings(runtime::X3DDocument &child, const std::string &path);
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

/// Called with each file that gave an EXTERNPROTO its prototype: the document
/// with its warnings. Every instance loads its declaration, so a file is seen
/// more than once.
using ProtoFileObserver =
    std::function<void(const std::string &path, const runtime::X3DDocument &document)>;

/// localFileProtoResolver with an observer of what each loaded file warned about.
ProtoDeclarationResolver makeLocalFileProtoResolver(ProtoFileObserver observer);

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
/// declared in the text are expanded, and EXTERNPROTOs load through
/// `references`; those still pending wait in Scene::pendingExternInstances.
/// Inline urls are not fetched. Throws std::runtime_error when the text yields no nodes,
/// std::invalid_argument for content beyond `containing`, and whatever
/// parseDocument throws (OperationCancelled once `limits.budget` stops).
runtime::X3DDocument parseSceneText(const std::string &text, const ParseLimits &limits,
                                    runtime::ModelCapabilities containing = {},
                                    const runtime::SceneTextFactory::References &references = {});

/// What the lenient readers dropped or replaced in a text that is not legal X3D:
/// an unknown node or field, a value of the wrong form, a USE of an unknown
/// name, a ProtoInstance with no declaration.
std::vector<runtime::SceneTextProblem> sceneTextProblems(const runtime::X3DDocument &doc);

/// A parser for the SAI Browser.createX3DFromString / createVrmlFromString
/// services (pass it to ScriptSystem::setSceneFactory): parseSceneText with the
/// calling Script's deadline. SceneTextFactory::content gives the whole scene of
/// the text; the plain call gives its root nodes alone.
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
  /// For ParseError, the line where the reader stopped, from 1; 0 when unknown.
  std::uint32_t line = 0;
  bool ok() const { return status == Status::Ok; }
  explicit operator bool() const { return ok(); }
};

/// "ok", "io-error", "parse-error", "limit-exceeded", "cancelled" or "pending".
const char *loadStatusName(LoadResult::Status status);

/// parseFile, reporting failure in the result instead of throwing (except
/// std::bad_alloc).
LoadResult loadFile(const std::string &path, const std::string &confineRoot = "",
                    const ParseLimits &limits = {});

/// parseFile with the given loaders, reporting failure in the result.
LoadResult loadFile(const std::string &path, const std::string &confineRoot,
                    const ParseLimits &limits, const ProtoDeclarationResolver &resolver,
                    const runtime::InlineResolver &inlineResolver);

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
