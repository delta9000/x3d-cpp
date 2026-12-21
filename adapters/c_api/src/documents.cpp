#include "c_api_internal.hpp"

#include "AssetDocumentResolvers.hpp"
#include "ImportInlineResolver.hpp"
#include "io/file/FileResolver.hpp"

#if defined(X3D_HAVE_EXT)
#include "ExtResolver.hpp"
#endif

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>

using namespace x3d::c_api;

namespace x3d::c_api {

runtime::extract::AssetResolver assetResolverFor(x3d_resource_handler handler, void *user,
                                                 size_t limit) {
  if (!handler) return nullptr;
  return [handler, user, limit](const std::string &url, runtime::extract::AssetKind kind) {
    // A C string would ask the host for a different resource (the prefix).
    if (url.find('\0') != std::string::npos) return runtime::extract::AssetResult::makeFailed();
    using K = runtime::extract::AssetKind;
    x3d_resource_kind k = X3D_RESOURCE_INLINE;
    switch (kind) {
    case K::Inline: k = X3D_RESOURCE_INLINE; break;
    case K::ExternProto: k = X3D_RESOURCE_EXTERNPROTO; break;
    case K::Texture: k = X3D_RESOURCE_TEXTURE; break;
    case K::Movie: k = X3D_RESOURCE_MOVIE; break;
    case K::Audio: k = X3D_RESOURCE_AUDIO; break;
    case K::Shader: k = X3D_RESOURCE_SHADER; break;
    case K::Font: k = X3D_RESOURCE_FONT; break;
    case K::ExternalGeometry: k = X3D_RESOURCE_EXTERNAL_GEOMETRY; break;
    case K::Script: k = X3D_RESOURCE_SCRIPT; break;
    case K::Metadata: k = X3D_RESOURCE_METADATA; break;
    case K::Anchor: return runtime::extract::AssetResult::makeFailed(); // never fetched
    }
    const uint8_t *data = nullptr;
    size_t size = 0;
    switch (handler(user, url.c_str(), k, &data, &size)) {
    case X3D_RESOURCE_READY:
      if ((!data && size) || size > PTRDIFF_MAX)
        return runtime::extract::AssetResult::makeFailed();
      if (size > limit) throw std::runtime_error("resource exceeds the byte limit");
      return runtime::extract::AssetResult::makeReady(
          std::vector<std::uint8_t>(data, data + size));
    case X3D_RESOURCE_PENDING: return runtime::extract::AssetResult::makePending();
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
                                                   x3d::codec::InlineExternProtos mode) {
  // The loaders hand over urls already resolved against the requesting
  // document. Local reads stay under the top document's directory.
  auto local = [root = base](const std::string &url, runtime::extract::AssetKind) {
    const auto relative = std::filesystem::path(url).lexically_relative(root);
    if (relative.empty()) return runtime::extract::AssetResult::makeFailed();
    return runtime::io::file::detail::readLocalAsset(relative.generic_string(), root, root);
  };
  auto assets = handler ? assetResolverFor(handler, user) : runtime::extract::AssetResolver(local);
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

} // namespace x3d::c_api

namespace {

sdk::Encoding parseEncoding(x3d_encoding encoding) {
  switch (encoding) {
  case X3D_ENCODING_AUTO: return sdk::Encoding::Unknown;
  case X3D_ENCODING_XML: return sdk::Encoding::XML;
  case X3D_ENCODING_CLASSIC: return sdk::Encoding::ClassicVRML;
  case X3D_ENCODING_JSON: return sdk::Encoding::JSON;
  default: throw Error{X3D_ERR_ARGUMENT, "unknown input encoding"};
  }
}

std::string serialize(const sdk::X3DDocument &doc, x3d_encoding encoding) {
  switch (encoding) {
  case X3D_ENCODING_XML: return sdk::XmlWriter{}.writeDocument(doc);
  case X3D_ENCODING_CLASSIC: return sdk::VrmlWriter{}.writeDocument(doc);
  case X3D_ENCODING_JSON: return sdk::JsonWriter{}.writeDocument(doc);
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
    auto absolute = std::filesystem::absolute(base_dir, ec);
    return ec ? std::string(text) : absolute.string();
  }
  auto cwd = std::filesystem::current_path(ec);
  return ec ? std::string() : cwd.string();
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
  throw OwnedError{X3D_ERR_PARSE, loaded.message};
}

#define X3D_LOAD_OPTION(opts, member) \
  optionField(opts, offsetof(x3d_load_options, member), (opts)->member)

struct LoadSettings {
  x3d::codec::ParseLimits limits;
  sdk::Encoding encoding = sdk::Encoding::Unknown;
  const char *baseDir = nullptr;
  x3d_resource_handler handler = nullptr;
  void *user = nullptr;
  bool deferExternProtos = false;
  bool extensions = false;
};

LoadSettings loadSettings(const x3d_load_options *opts) {
  LoadSettings settings;
  if (!opts) return settings;
  require(opts->struct_size >= offsetof(x3d_load_options, encoding) + sizeof(x3d_encoding),
          X3D_ERR_ARGUMENT, "x3d_load_options.struct_size is too small");
  settings.encoding = parseEncoding(opts->encoding);
  settings.baseDir = X3D_LOAD_OPTION(opts, base_dir).value_or(nullptr);
  settings.handler = X3D_LOAD_OPTION(opts, resource_handler).value_or(nullptr);
  settings.user = X3D_LOAD_OPTION(opts, resource_user).value_or(nullptr);
  settings.deferExternProtos = X3D_LOAD_OPTION(opts, defer_extern_protos).value_or(0) != 0;
  settings.extensions = X3D_LOAD_OPTION(opts, extensions).value_or(0) != 0;
  extensionDecorator(settings.extensions); // X3D_ERR_UNSUPPORTED without the ext layer
  settings.limits.budget = budgetFor(X3D_LOAD_OPTION(opts, cancel).value_or(nullptr),
                                     X3D_LOAD_OPTION(opts, timeout_seconds).value_or(0.0));
  auto limit = [](std::size_t &target, std::optional<uint64_t> value) {
    if (value && *value)
      target = static_cast<std::size_t>(
          std::min<uint64_t>(*value, std::numeric_limits<std::size_t>::max()));
  };
  limit(settings.limits.maxInputBytes, X3D_LOAD_OPTION(opts, max_input_bytes));
  limit(settings.limits.maxDocumentDepth, X3D_LOAD_OPTION(opts, max_document_depth));
  limit(settings.limits.maxNodes, X3D_LOAD_OPTION(opts, max_nodes));
  limit(settings.limits.maxProtoInstances, X3D_LOAD_OPTION(opts, max_proto_instances));
  limit(settings.limits.maxInlineLoads, X3D_LOAD_OPTION(opts, max_inline_loads));
  limit(settings.limits.maxFieldElements, X3D_LOAD_OPTION(opts, max_field_elements));
  return settings;
}
#undef X3D_LOAD_OPTION

} // namespace

extern "C" {

x3d_status x3d_doc_load_file(const char *path, x3d_doc **out) {
  return x3d_doc_load_file_with_options(path, nullptr, out);
}

x3d_status x3d_doc_load_file_with_options(const char *path, const x3d_load_options *options,
                                          x3d_doc **out) {
  return boundary([&] {
    auto &result = output(out);
    require(path && *path, X3D_ERR_ARGUMENT, "file path is empty");
    const auto settings = loadSettings(options);
    const auto file = std::filesystem::absolute(path);
    auto base = file.parent_path().string();
    sdk::LoadResult loaded;
    if (settings.extensions) {
      // The extension declarations reach Inline documents only through the
      // asset loaders, so the file is read as the memory path reads bytes.
      auto bytes = runtime::io::file::detail::readLocalAsset(file.filename().string(), base, base);
      if (!bytes.ready()) throw OwnedError{X3D_ERR_IO, "cannot read " + file.string()};
      require(bytes.bytes.size() <= settings.limits.maxInputBytes, X3D_ERR_LIMIT,
              "document exceeds the input byte limit");
      auto loaders = documentLoaders(nullptr, nullptr, base, true,
                                     x3d::codec::InlineExternProtos::Wait);
      loaded = sdk::loadDocument(std::string(bytes.bytes.begin(), bytes.bytes.end()),
                                 sdk::Encoding::Unknown, base, loaders.proto, loaders.inlineScene,
                                 settings.limits);
    } else {
      loaded = sdk::loadFile(file.string(), "", settings.limits);
    }
    checkLoad(loaded);
    result = new x3d_doc{std::move(loaded.document), std::move(base)};
    result->extensions = settings.extensions;
  });
}

x3d_status x3d_doc_load_memory(const char *data, size_t size, x3d_encoding encoding,
                               const char *base_dir, x3d_doc **out) {
  return x3d_doc_load_memory_with_resources(data, size, encoding, base_dir, nullptr, nullptr,
                                            out);
}

x3d_status x3d_doc_load_memory_with_resources(const char *data, size_t size,
                                              x3d_encoding encoding, const char *base_dir,
                                              x3d_resource_handler handler, void *user,
                                              x3d_doc **out) {
  x3d_load_options options{};
  options.struct_size = sizeof options;
  options.encoding = encoding;
  options.base_dir = base_dir;
  options.resource_handler = handler;
  options.resource_user = user;
  return x3d_doc_load_memory_with_options(data, size, &options, out);
}

x3d_status x3d_doc_load_memory_with_options(const char *data, size_t size,
                                            const x3d_load_options *options, x3d_doc **out) {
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
                                     mode);
      loaded = sdk::loadDocument(std::string(data, size), settings.encoding, base, loaders.proto,
                                 loaders.inlineScene, settings.limits);
      if (settings.deferExternProtos && loaded.status == sdk::LoadResult::Status::Pending) {
        if (loaded.document.scene.canResumeExternProtos())
          pendingResolver = std::move(loaders.proto);
      }
      if (settings.deferExternProtos) deferredInline = std::move(loaders.inlineScene);
    } else {
      loaded = sdk::loadDocument(std::string(data, size), settings.encoding, base,
                                 settings.limits);
    }
    if (!pendingResolver) checkLoad(loaded);
    result = new x3d_doc{std::move(loaded.document), std::move(base), std::move(pendingResolver),
                         std::move(deferredInline)};
    result->extensions = settings.extensions;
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
    for (auto &d : sdk::validate(doc).diagnostics) {
      using Category = sdk::DiagnosticCategory;
      x3d_diagnostic_category category = X3D_DIAGNOSTIC_READER;
      switch (d.category) {
      case Category::Range: category = X3D_DIAGNOSTIC_RANGE; break;
      case Category::Proto: category = X3D_DIAGNOSTIC_PROTO; break;
      case Category::Inline: category = X3D_DIAGNOSTIC_INLINE; break;
      case Category::UnknownNode:
      case Category::Value:
      case Category::CyclicUse:
      case Category::UnknownField:
      case Category::Syntax:
      case Category::ProfileToken: category = X3D_DIAGNOSTIC_READER; break;
      case Category::Version: category = X3D_DIAGNOSTIC_VERSION; break;
      case Category::Route: category = X3D_DIAGNOSTIC_ROUTE; break;
      case Category::ProfileExceeded: category = X3D_DIAGNOSTIC_PROFILE; break;
      case Category::DuplicateMeta: category = X3D_DIAGNOSTIC_DUPLICATE_META; break;
      case Category::UnusedProto: category = X3D_DIAGNOSTIC_UNUSED_PROTO; break;
      case Category::IfsCoordIndex:
      case Category::IlsCoordIndex: category = X3D_DIAGNOSTIC_COORD_INDEX; break;
      case Category::HAnim: category = X3D_DIAGNOSTIC_HANIM; break;
      case Category::DefName: category = X3D_DIAGNOSTIC_DEF_NAME; break;
      }
      diagnostics->entries.push_back(
          {category,
           static_cast<x3d_diagnostic_severity>(d.severity == sdk::DiagnosticSeverity::Error
                                                    ? X3D_DIAGNOSTIC_ERROR
                                                    : X3D_DIAGNOSTIC_WARNING),
           std::move(d.message)});
    }
    if (const auto engine = makeScriptEngine())
      for (auto &message : runtime::scriptSyntaxErrors(doc.scene, *engine))
        diagnostics->entries.push_back({X3D_DIAGNOSTIC_SCRIPT, X3D_DIAGNOSTIC_ERROR, std::move(message)});
    result = diagnostics.release();
  });
}

x3d_status x3d_doc_meta_count(const x3d_doc *pointer, size_t *out) {
  return boundary([&] {
    auto &count = output(out);
    count = required(pointer).doc().head.meta.size();
  });
}

x3d_status x3d_doc_meta_at(const x3d_doc *pointer, size_t index, x3d_meta_data *out) {
  return boundary([&] {
    auto &result = output(out);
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

x3d_status x3d_diagnostics_get(const x3d_diagnostics *diagnostics, size_t index,
                               x3d_diagnostic *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &entries = required(diagnostics).entries;
    require(index < entries.size(), X3D_ERR_NOT_FOUND, "diagnostic index is out of range");
    const auto &entry = entries[index];
    result = {entry.category, entry.severity, entry.message.c_str()};
  });
}

void x3d_diagnostics_free(x3d_diagnostics *diagnostics) { delete diagnostics; }

} // extern "C"
