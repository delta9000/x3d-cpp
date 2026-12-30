#include "c_api_internal.hpp"

#include "AssetDocumentResolvers.hpp"
#include "FilePath.hpp"
#include "ImportInlineResolver.hpp"
#include "UrlLists.hpp"
#include "io/file/FileResolver.hpp"

#if defined(X3D_HAVE_EXT)
#include "ExtResolver.hpp"
#endif

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>

using namespace x3d::c_api;

// One handler call's answer.
struct x3d_resource_reply {
  std::size_t limit;
  std::vector<uint8_t> bytes = {};
  std::string finalUrl = {};
  // Why the answer cannot be used, whatever the handler then returns.
  bool overLimit = false, outOfMemory = false;
  const std::uint64_t refresh = runtime::extract::RefreshScope::current();
};

namespace x3d::c_api {

namespace {
struct ResourceTooLarge : std::runtime_error {
  ResourceTooLarge() : std::runtime_error("resource exceeds the byte limit") {}
};
} // namespace

runtime::extract::AssetResolver assetResolverFor(x3d_resource_handler handler, void *user,
                                                 size_t limit) {
  if (!handler) return nullptr;
  return [handler, user, limit](const std::string &url, runtime::extract::AssetKind kind) {
    // A C string would ask the host for a different resource (the prefix).
    if (url.find('\0') != std::string::npos) return runtime::extract::AssetResult::makeFailed();
    using K = runtime::extract::AssetKind;
    x3d_resource_kind k = X3D_RESOURCE_KIND_INLINE;
    switch (kind) {
    case K::Inline: k = X3D_RESOURCE_KIND_INLINE; break;
    case K::ExternProto: k = X3D_RESOURCE_KIND_EXTERNPROTO; break;
    case K::Texture: k = X3D_RESOURCE_KIND_TEXTURE; break;
    case K::Movie: k = X3D_RESOURCE_KIND_MOVIE; break;
    case K::Audio: k = X3D_RESOURCE_KIND_AUDIO; break;
    case K::Shader: k = X3D_RESOURCE_KIND_SHADER; break;
    case K::Font: k = X3D_RESOURCE_KIND_FONT; break;
    case K::ExternalGeometry: k = X3D_RESOURCE_KIND_EXTERNAL_GEOMETRY; break;
    case K::Script: k = X3D_RESOURCE_KIND_SCRIPT; break;
    case K::Metadata: k = X3D_RESOURCE_KIND_METADATA; break;
    case K::Anchor: return runtime::extract::AssetResult::makeFailed(); // never fetched
    }
    x3d_resource_reply reply{std::min<std::size_t>(limit, PTRDIFF_MAX)};
    const auto status = handler(user, url.c_str(), k, &reply);
    if (reply.outOfMemory) throw std::bad_alloc();
    if (reply.overLimit) throw ResourceTooLarge();
    switch (status) {
    case X3D_RESOURCE_STATUS_READY:
      return runtime::extract::AssetResult::makeReady(std::move(reply.bytes),
                                                      std::move(reply.finalUrl));
    case X3D_RESOURCE_STATUS_PENDING: return runtime::extract::AssetResult::makePending();
    default: return runtime::extract::AssetResult::makeFailed();
    }
  };
}

x3d::codec::ProtoResolverDecorator extensionDecorator(bool extensions) {
  if (!extensions) return {};
#if defined(X3D_HAVE_EXT)
  return [](x3d::codec::ProtoDeclarationResolver base) {
    return runtime::ext::install(std::move(base));
  };
#else
  throw Error{X3D_ERR_UNSUPPORTED, "this library was built without the SDK extensions"};
#endif
}

x3d::codec::AssetDocumentResolvers documentLoaders(x3d_resource_handler handler, void *user,
                                                   const std::string &base, bool extensions,
                                                   x3d::codec::InlineExternProtos mode,
                                                   size_t limit) {
  // The loaders hand over urls already resolved against the requesting
  // document. Local reads stay under the top document's directory.
  runtime::extract::AssetResolver assets = runtime::io::file::makeFileDocumentResolver(base);
  if (handler) {
    // A document over the load's byte limit stops the load, like any other work limit.
    assets = [fetch = assetResolverFor(handler, user, limit)](const std::string &url,
                                                             runtime::extract::AssetKind kind) {
      try {
        return fetch(url, kind);
      } catch (const ResourceTooLarge &e) {
        throw x3d::ParseResourceLimitError(e.what());
      }
    };
  }
  return runtime::importer::assetResolversWithGltf(std::move(assets), sdk::Encoding::Unknown,
                                                   extensionDecorator(extensions), mode);
}

x3d::Budget budgetFor(const x3d_cancel *cancel, double timeout) {
  x3d::Budget budget;
  if (cancel) budget.cancel = &cancel->requested;
  require(!std::isnan(timeout), X3D_ERR_ARGUMENT, "timeout_seconds is NaN");
  if (timeout > 0) {
    const auto now = std::chrono::steady_clock::now();
    const auto room = std::chrono::duration<double>(
        std::chrono::steady_clock::time_point::max() - now).count();
    if (timeout < room)
      budget.deadline = now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                  std::chrono::duration<double>(timeout));
  }
  return budget;
}

sdk::Encoding parseEncoding(x3d_encoding encoding) {
  switch (encoding) {
  case X3D_ENCODING_AUTO: return sdk::Encoding::Unknown;
  case X3D_ENCODING_XML: return sdk::Encoding::XML;
  case X3D_ENCODING_CLASSIC: return sdk::Encoding::ClassicVRML;
  case X3D_ENCODING_JSON: return sdk::Encoding::JSON;
  default: throw Error{X3D_ERR_ARGUMENT, "unknown input encoding"};
  }
}

} // namespace x3d::c_api

namespace {

std::string serialize(const sdk::X3DDocument &doc, x3d_encoding encoding,
                      const sdk::WriterOptions &options = {}) {
  switch (encoding) {
  case X3D_ENCODING_XML: return sdk::XmlWriter{options}.writeDocument(doc);
  case X3D_ENCODING_CLASSIC: return sdk::VrmlWriter{options}.writeDocument(doc);
  case X3D_ENCODING_JSON: return sdk::JsonWriter{options}.writeDocument(doc);
  default: throw Error{X3D_ERR_ARGUMENT, "output requires XML, ClassicVRML, or JSON"};
  }
}

// A base given as a URL (a page in a browser) is kept as written; a filesystem base is made
// absolute. Hosts without a working directory (wasm without a filesystem) get an empty base.
std::string baseDirectory(const char *base_dir) {
  std::error_code ec;
  if (base_dir && *base_dir) {
    const std::string_view text(base_dir);
    if (text.find("://") != std::string_view::npos) return std::string(text);
    auto absolute = std::filesystem::absolute(runtime::utf8Path(base_dir), ec);
    return ec ? std::string(text) : runtime::pathText(absolute);
  }
  auto cwd = std::filesystem::current_path(ec);
  return ec ? std::string() : runtime::pathText(cwd);
}

void checkLoad(const sdk::LoadResult &loaded) {
  using Status = sdk::LoadResult::Status;
  switch (loaded.status) {
  case Status::Ok: return;
  case Status::IoError: throw OwnedError{X3D_ERR_IO, loaded.message};
  case Status::LimitExceeded: throw OwnedError{X3D_ERR_LIMIT, loaded.message};
  case Status::Cancelled: throw OwnedError{X3D_ERR_CANCELLED, loaded.message};
  case Status::Pending: throw OwnedError{X3D_PENDING, loaded.message};
  case Status::ParseError: break;
  }
  throw OwnedError{X3D_ERR_PARSE, loaded.message, loaded.line};
}

struct LoadSettings {
  x3d::codec::ParseLimits limits;
  sdk::Encoding encoding = sdk::Encoding::Unknown;
  const char *baseDir = nullptr;
  x3d_resource_handler handler = nullptr;
  void *user = nullptr;
  bool deferExternProtos = false;
  bool extensions = false;
};

LoadSettings loadSettings(const x3d_load_options *options) {
  const auto opts = given(options);
  LoadSettings settings;
  settings.encoding = parseEncoding(opts.encoding);
  settings.baseDir = opts.base_dir;
  settings.handler = opts.resource_handler;
  settings.user = opts.resource_user;
  settings.deferExternProtos = opts.defer_extern_protos != 0;
  settings.extensions = opts.extensions != 0;
  extensionDecorator(settings.extensions); // X3D_ERR_UNSUPPORTED without the ext layer
  settings.limits.budget = budgetFor(opts.cancel, opts.timeout_seconds);
  limit(settings.limits.maxInputBytes, opts.max_input_bytes);
  limit(settings.limits.maxDocumentDepth, opts.max_document_depth);
  limit(settings.limits.maxNodes, opts.max_nodes);
  limit(settings.limits.maxProtoInstances, opts.max_proto_instances);
  limit(settings.limits.maxInlineLoads, opts.max_inline_loads);
  limit(settings.limits.maxFieldElements, opts.max_field_elements);
  limit(settings.limits.maxClonedFieldBytes, opts.max_cloned_field_bytes);
  return settings;
}

} // namespace

extern "C" {

x3d_status x3d_doc_load_file(const char *path, const x3d_load_options *options, x3d_doc **out) {
  return boundary([&] {
    auto &result = output(out);
    require(path && *path, X3D_ERR_ARGUMENT, "file path is empty");
    const auto settings = loadSettings(options);
    const auto file = std::filesystem::absolute(runtime::utf8Path(path));
    auto base = runtime::pathText(file.parent_path());
    sdk::LoadResult loaded;
    if (settings.extensions) {
      // The extension declarations reach Inline documents only through the
      // asset loaders.
      auto loaders = documentLoaders(nullptr, nullptr, base, true,
                                     x3d::codec::InlineExternProtos::Wait);
      loaded = sdk::loadFile(runtime::pathText(file), "", settings.limits, loaders.proto, loaders.inlineScene);
    } else {
      loaded = sdk::loadFile(runtime::pathText(file), "", settings.limits);
    }
    checkLoad(loaded);
    result = new x3d_doc{std::move(loaded.document), std::move(base)};
    result->extensions = settings.extensions;
    result->limits = settings.limits;
  });
}

x3d_status x3d_doc_load_memory(const uint8_t *data, size_t size, const x3d_load_options *options,
                               x3d_doc **out) {
  return boundary([&] {
    auto &result = output(out);
    require(data && size, X3D_ERR_ARGUMENT, "document bytes are empty");
    const auto settings = loadSettings(options);
    require(size <= settings.limits.maxInputBytes, X3D_ERR_LIMIT,
            "document exceeds the input byte limit");
    auto base = baseDirectory(settings.baseDir);
    sdk::LoadResult loaded;
    x3d::codec::ProtoDeclarationResolver pendingResolver;
    runtime::InlineResolver deferredInline;
    if (settings.handler || settings.extensions) {
      const auto mode = settings.deferExternProtos ? x3d::codec::InlineExternProtos::Defer
                                                  : x3d::codec::InlineExternProtos::Wait;
      auto loaders = documentLoaders(settings.handler, settings.user, base, settings.extensions,
                                     mode, settings.limits.maxInputBytes);
      loaded = sdk::loadDocument(std::string(reinterpret_cast<const char *>(data), size), settings.encoding, base, loaders.proto,
                                 loaders.inlineScene, settings.limits);
      if (settings.deferExternProtos && loaded.status == sdk::LoadResult::Status::Pending) {
        if (loaded.document.scene.canResumeExternProtos())
          pendingResolver = std::move(loaders.proto);
      }
      if (settings.deferExternProtos) deferredInline = std::move(loaders.inlineScene);
    } else {
      loaded = sdk::loadDocument(std::string(reinterpret_cast<const char *>(data), size), settings.encoding, base,
                                 settings.limits);
    }
    if (!pendingResolver) checkLoad(loaded);
    result = new x3d_doc{std::move(loaded.document), std::move(base), std::move(pendingResolver),
                         std::move(deferredInline)};
    result->extensions = settings.extensions;
    result->limits = settings.limits;
  });
}

x3d_status x3d_resource_reply_data(x3d_resource_reply *pointer, const uint8_t *data, size_t size) {
  return boundary([&] {
    auto &reply = required(pointer);
    require(data || !size, X3D_ERR_ARGUMENT, "resource bytes are null");
    reply.bytes.clear();
    reply.overLimit = size > reply.limit;
    require(!reply.overLimit, X3D_ERR_LIMIT, "resource exceeds the byte limit");
    try {
      reply.bytes.assign(data, data + size);
    } catch (const std::bad_alloc &) {
      reply.outOfMemory = true;
      throw;
    }
  });
}

x3d_status x3d_resource_reply_refresh(const x3d_resource_reply *pointer, uint64_t *out) {
  return boundary([&] { output(out) = required(pointer).refresh; });
}

x3d_status x3d_resource_reply_url(x3d_resource_reply *pointer, const char *final_url) {
  return boundary([&] {
    auto &reply = required(pointer);
    require(final_url && *final_url, X3D_ERR_ARGUMENT, "the final URL is empty");
    try {
      reply.finalUrl = final_url;
    } catch (const std::bad_alloc &) {
      reply.outOfMemory = true;
      throw;
    }
  });
}

void x3d_doc_free(x3d_doc *doc) { delete doc; }

x3d_status x3d_doc_write(const x3d_doc *doc, x3d_encoding encoding, x3d_buffer *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto text = serialize(required(doc).doc(), encoding);
    result = ownedBuffer(text);
  });
}

x3d_status x3d_doc_write_with(const x3d_doc *doc, const x3d_write_options *options_in, x3d_buffer *out,
                              x3d_diagnostics **omitted) {
  if (omitted) *omitted = nullptr;
  return boundary([&] {
    auto &result = output(out);
    auto list = std::make_unique<x3d_diagnostics>();
    const auto &document = required(doc).doc();
    const auto opts = given(options_in);
    require(opts.significant_digits <= 17, X3D_ERR_ARGUMENT, "significant_digits is over 17");
    sdk::WriterOptions options;
    if (opts.significant_digits) options.significantDigits = static_cast<int>(opts.significant_digits);
    if (opts.url_handler)
      options.mapUrl = [&opts](const std::string &url) -> std::optional<std::string> {
        // A C string would show the host only the start.
        if (url.find('\0') != std::string::npos) return std::nullopt;
        const char *mapped = opts.url_handler(opts.url_user, url.c_str());
        return mapped ? std::optional<std::string>(mapped) : std::nullopt;
      };
    if (opts.encoding != X3D_ENCODING_VRML97) {
      result = ownedBuffer(serialize(document, opts.encoding, options));
    } else {
      sdk::Vrml97Writer writer{options};
      const auto text = writer.writeDocument(document);
      for (const auto &warning : writer.warnings())
        list->entries.push_back({X3D_DIAGNOSTIC_CATEGORY_OMITTED, X3D_DIAGNOSTIC_SEVERITY_WARNING, warning.message});
      result = ownedBuffer(text);
    }
    if (omitted) *omitted = list.release();
  });
}

x3d_status x3d_doc_resource_urls(const x3d_doc *doc, x3d_url_list_handler handler, void *user) {
  return boundary([&] {
    require(handler, X3D_ERR_ARGUMENT, "a handler is required");
    std::vector<x3d_string> views;
    for (const auto &urls : x3d::codec::resourceUrls(required(doc).doc())) {
      views.clear();
      for (const auto &url : urls) views.push_back(viewOf(url));
      handler(user, views.data(), views.size());
    }
  });
}

void x3d_buffer_free(x3d_buffer *buffer) {
  if (!buffer) return;
  std::free(buffer->data);
  *buffer = {};
}

x3d_status x3d_doc_validate(const x3d_doc *pointer, x3d_diagnostics **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &doc = required(pointer).doc();
    auto diagnostics = std::make_unique<x3d_diagnostics>();
    for (auto &d : sdk::validate(doc, {.fits = false}).diagnostics) {
      using Category = sdk::DiagnosticCategory;
      x3d_diagnostic_category category = X3D_DIAGNOSTIC_CATEGORY_READER;
      switch (d.category) {
      case Category::Range: category = X3D_DIAGNOSTIC_CATEGORY_RANGE; break;
      case Category::Proto: category = X3D_DIAGNOSTIC_CATEGORY_PROTO; break;
      case Category::Inline: category = X3D_DIAGNOSTIC_CATEGORY_INLINE; break;
      case Category::UnknownNode:
      case Category::Value:
      case Category::CyclicUse:
      case Category::UnknownField:
      case Category::Syntax:
      case Category::Asset: // the C ABI does not set assetFiles
      case Category::ProfileToken: category = X3D_DIAGNOSTIC_CATEGORY_READER; break;
      case Category::Version: category = X3D_DIAGNOSTIC_CATEGORY_VERSION; break;
      case Category::Route: category = X3D_DIAGNOSTIC_CATEGORY_ROUTE; break;
      case Category::ProfileLimit: // the one warning of this category without assets
      case Category::ProfileExceeded: category = X3D_DIAGNOSTIC_CATEGORY_PROFILE; break;
      case Category::DuplicateMeta: category = X3D_DIAGNOSTIC_CATEGORY_DUPLICATE_META; break;
      case Category::UnusedProto: category = X3D_DIAGNOSTIC_CATEGORY_UNUSED_PROTO; break;
      case Category::IfsCoordIndex:
      case Category::IlsCoordIndex: category = X3D_DIAGNOSTIC_CATEGORY_COORD_INDEX; break;
      case Category::HAnim: category = X3D_DIAGNOSTIC_CATEGORY_HANIM; break;
      case Category::DefName: category = X3D_DIAGNOSTIC_CATEGORY_DEF_NAME; break;
      case Category::Hint: break; // sceneHints only
      }
      diagnostics->entries.push_back(
          {category,
           static_cast<x3d_diagnostic_severity>(d.severity == sdk::DiagnosticSeverity::Error
                                                    ? X3D_DIAGNOSTIC_SEVERITY_ERROR
                                                    : X3D_DIAGNOSTIC_SEVERITY_WARNING),
           std::move(d.message), d.line});
    }
    if (const auto engine = makeScriptEngine())
      for (auto &error : runtime::scriptSyntaxErrors(doc.scene, *engine))
        diagnostics->entries.push_back({X3D_DIAGNOSTIC_CATEGORY_SCRIPT, X3D_DIAGNOSTIC_SEVERITY_ERROR, std::move(error.message), error.line});
    result = diagnostics.release();
  });
}

x3d_status x3d_doc_meta_count(const x3d_doc *pointer, size_t *out) {
  return boundary([&] {
    auto &count = output(out);
    count = required(pointer).doc().head.meta.size();
  });
}

x3d_status x3d_doc_meta_at(const x3d_doc *pointer, size_t index, x3d_meta_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &meta = required(pointer).doc().head.meta;
    require(index < meta.size(), X3D_ERR_NOT_FOUND, "meta index is out of range");
    const auto &m = meta[index];
    result = {viewOf(m.name),      viewOf(m.content), viewOf(m.dir),
              viewOf(m.httpEquiv), viewOf(m.lang),    viewOf(m.scheme)};
  });
}

x3d_status x3d_diagnostics_count(const x3d_diagnostics *diagnostics, size_t *out) {
  return boundary([&] {
    auto &count = output(out);
    count = required(diagnostics).entries.size();
  });
}

x3d_status x3d_diagnostics_at(const x3d_diagnostics *diagnostics, size_t index,
                               x3d_diagnostic *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &entries = required(diagnostics).entries;
    require(index < entries.size(), X3D_ERR_NOT_FOUND, "diagnostic index is out of range");
    const auto &entry = entries[index];
    result = {entry.category, entry.severity, entry.message.c_str(), entry.line};
  });
}

void x3d_diagnostics_free(x3d_diagnostics *diagnostics) { delete diagnostics; }

} // extern "C"
