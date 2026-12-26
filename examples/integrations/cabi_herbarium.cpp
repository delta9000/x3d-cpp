// Print a specimen card in the visitor's language with a Latin fallback.
#include "x3d/x3d_c.h"
#include <iostream>
#include <memory>
#include <string>
#include <string_view>

int main() {
  constexpr char xml[] = R"(<X3D profile="Core" version="4.0"><head>
    <meta name="species" content="Acer campestre"/>
    <meta name="label" lang="de" content="Feldahorn"/>
    <meta name="label" lang="fr" content="Érable champêtre"/>
    <meta name="label" lang="en" content="Field maple"/>
    </head><Scene/></X3D>)";
  x3d_doc *doc = nullptr;
  if (x3d_doc_load_memory(reinterpret_cast<const uint8_t *>(xml),
                          sizeof xml - 1, nullptr, &doc) != X3D_OK)
    return 1;
  std::unique_ptr<x3d_doc, decltype(&x3d_doc_free)> owner(doc, x3d_doc_free);
  size_t count{};
  if (x3d_doc_meta_count(doc, &count) != X3D_OK)
    return 1;
  std::string latin;
  std::string french;
  // An older display reads only name and content, so it cannot filter labels.
  size_t matches = 0;
  for (size_t i = 0; i < count; ++i) {
    x3d_meta_data item{};
    if (x3d_doc_meta_at(doc, i, &item, offsetof(x3d_meta_data, dir)) !=
            X3D_OK ||
        item.lang.size != 0)
      return 1;
    auto name = std::string_view(item.name.data, item.name.size);
    if (name == "species")
      latin.assign(item.content.data, item.content.size);
    if (name != "label")
      continue;
    ++matches;
    if (x3d_doc_meta_at(doc, i, &item, sizeof item) != X3D_OK)
      return 1;
    if (std::string_view(item.lang.data, item.lang.size) == "fr")
      french.assign(item.content.data, item.content.size);
  }
  owner.reset();
  // Reserve the final byte of each fixed-size card slot for a terminator.
  const auto label = [&](size_t capacity) -> std::string_view {
    if (!french.empty() && french.size() < capacity)
      return french;
    return latin.size() < capacity ? std::string_view(latin)
                                   : std::string_view{};
  };
  std::cout << matches << " translations, " << label(19) << " needs "
            << label(19).size() << " UTF-8 bytes, compact card uses "
            << label(18) << '\n';
  return !(matches == 3 && label(19) == "Érable champêtre" &&
           label(18) == "Acer campestre" && label(14).empty());
}
