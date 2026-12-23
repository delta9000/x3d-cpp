// Binary glTF export of a session's last extraction (x3d_session_write_glb).
#include "c_api_internal.hpp"

#include "AssetDocumentResolvers.hpp"
#include "GltfWriter.hpp"

#include <algorithm>
#include <utility>

using namespace x3d::c_api;

namespace {

runtime::extract::GltfWriteOptions glbOptions(const x3d_session &session, const x3d_glb_options &opts) {
  runtime::extract::GltfWriteOptions options;
  if (auto images = assetResolverFor(opts.image_handler,
                                     opts.image_user)) {
    options.readImage = [&session, images = std::move(images)](const std::string &url,
                                                               const std::string &baseUrl) {
      // The writer walks the extraction, so the handler may not change it.
      struct Restore {
        bool &flag, outer;
        ~Restore() { flag = outer; }
      } restore{session.inHook, std::exchange(session.inHook, true)};
      auto answer = images(x3d::codec::asset_document_detail::resolveUrl(url, baseUrl), runtime::extract::AssetKind::Texture);
      return answer.ready() ? std::string(answer.bytes.begin(), answer.bytes.end()) : std::string();
    };
  }
  options.budget = budgetFor(opts.cancel,
                             opts.timeout_seconds);
  options.maxBytes = static_cast<std::size_t>(std::min<uint64_t>(
      opts.max_bytes, std::numeric_limits<std::size_t>::max()));
  if (opts.generator) options.generator = opts.generator;
  return options;
}

} // namespace

extern "C" {

x3d_status x3d_session_write_glb(const x3d_session *pointer, const x3d_glb_options *options,
                                 x3d_buffer *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    requireIdle(session);
    const auto opts = glbOptions(session, given(options));
    std::vector<runtime::extract::RenderItemId> ids(session.liveItems.begin(), session.liveItems.end());
    std::sort(ids.begin(), ids.end());
    result = ownedBuffer(runtime::extract::writeGlb(session.runtime->extractor(), ids, opts));
  });
}

} // extern "C"
