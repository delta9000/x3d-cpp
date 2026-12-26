// Prepare a campsite guide for devices that have only a local map and photo.
#include "x3d/x3d_c.h"
#include <iostream>
#include <memory>
#include <string_view>

struct Inventory {
  size_t lists = 0, available = 0, fallbacks = 0;
  static void check(void *user, const x3d_string *urls, size_t count) {
    auto &cache = *static_cast<Inventory *>(user);
    ++cache.lists;
    for (size_t i = 0; i < count; ++i) {
      auto path = std::string_view(urls[i].data, urls[i].size);
      if (path == "pack/map.x3d" || path == "pack/north.png") {
        ++cache.available;
        cache.fallbacks += i > 0;
        break;
      }
    }
  }
};

int main() {
  if (x3d_abi_minor() < 22)
    return 1;
  constexpr char xml[] = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Viewpoint DEF="North"/>
    <Anchor url='"#North"'><Inline load="false" url='"map-high.x3d" "pack/map.x3d"'/></Anchor>
    <Shape><Appearance><ImageTexture url='"north.png"'/></Appearance><Box/></Shape>
    </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  if (x3d_doc_load_memory(reinterpret_cast<const uint8_t *>(xml),
                          sizeof xml - 1, nullptr, &doc))
    return 1;
  std::unique_ptr<x3d_doc, decltype(&x3d_doc_free)> source(doc, x3d_doc_free);
  Inventory before, after;
  if (x3d_doc_resource_urls(doc, Inventory::check, &before))
    return 1;
  x3d_write_options settings{};
  settings.struct_size = sizeof settings;
  settings.encoding = X3D_ENCODING_XML;
  // The writer also sees the viewpoint link. Only rename the missing resource.
  settings.url_handler = [](void *, const char *url) -> const char * {
    return std::string_view(url) == "north.png" ? "pack/north.png" : nullptr;
  };
  x3d_buffer text{};
  if (x3d_doc_write_with(doc, &settings, &text, nullptr))
    return 1;
  const auto packed =
      std::string_view(reinterpret_cast<const char *>(text.data), text.size);
  bool keepsLink = packed.find("#North") != std::string_view::npos;
  x3d_doc *copy = nullptr;
  auto status = x3d_doc_load_memory(text.data, text.size, nullptr, &copy);
  x3d_buffer_free(&text);
  std::unique_ptr<x3d_doc, decltype(&x3d_doc_free)> bundle(copy, x3d_doc_free);
  if (status || x3d_doc_resource_urls(copy, Inventory::check, &after))
    return 1;
  std::cout << "Cached " << before.available << " then " << after.available
            << " of " << after.lists << " resources, " << after.fallbacks
            << " via fallback\n";
  return !(keepsLink && before.lists == 2 && before.available == 1 &&
           after.lists == 2 && after.available == 2 && after.fallbacks == 1);
}
