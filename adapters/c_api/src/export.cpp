// Binary glTF export of a session's last extraction (x3d_session_write_glb).
#include "c_api_internal.hpp"

#include "AssetDocumentResolvers.hpp"
#include "GltfWriter.hpp"

#include <algorithm>

using namespace x3d::c_api;

namespace {

#define X3D_GLB_OPTION(opts, field) optionField(opts, offsetof(x3d_glb_options, field), (opts)->field)

runtime::extract::GltfWriteOptions glbOptions(const x3d_glb_options *opts) {
  runtime::extract::GltfWriteOptions options;
  if (!opts) return options;
  require(opts->struct_size >= offsetof(x3d_glb_options, image_handler) + sizeof(x3d_resource_handler),
          X3D_ERR_ARGUMENT, "x3d_glb_options.struct_size is too small");
  if (auto images = assetResolverFor(X3D_GLB_OPTION(opts, image_handler).value_or(nullptr),
                                     X3D_GLB_OPTION(opts, image_user).value_or(nullptr))) {
    options.readImage = [images = std::move(images)](const std::string &url,
                                                     const std::string &baseUrl) {
      auto answer = images(x3d::codec::asset_document_detail::resolveUrl(url, baseUrl), runtime::extract::AssetKind::Texture);
      return answer.ready() ? std::string(answer.bytes.begin(), answer.bytes.end()) : std::string();
    };
  }
  options.budget = budgetFor(X3D_GLB_OPTION(opts, cancel).value_or(nullptr),
                             X3D_GLB_OPTION(opts, timeout_seconds).value_or(0.0));
  options.maxBytes = static_cast<std::size_t>(std::min<uint64_t>(
      X3D_GLB_OPTION(opts, max_bytes).value_or(0), std::numeric_limits<std::size_t>::max()));
  if (const char *generator = X3D_GLB_OPTION(opts, generator).value_or(nullptr))
    options.generator = generator;
  return options;
}
#undef X3D_GLB_OPTION

} // namespace

extern "C" {

x3d_status x3d_session_write_glb(const x3d_session *pointer, const x3d_glb_options *options,
                                 x3d_buffer *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    requireIdle(session);
    const auto opts = glbOptions(options);
    std::vector<runtime::extract::RenderItemId> ids(session.liveItems.begin(), session.liveItems.end());
    std::sort(ids.begin(), ids.end());
    result = ownedBuffer(runtime::extract::writeGlb(session.runtime->extractor(), ids, opts));
  });
}

} // extern "C"
