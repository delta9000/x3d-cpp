// UsdFiles.cpp — see UsdFiles.hpp.
#include "UsdFiles.hpp"

#include "FilePath.hpp"
#include "SidecarFile.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <regex>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

namespace x3d::runtime::importer {

namespace {

namespace fs = std::filesystem;

/// "a.usdz[b/c.usda]" as {"a.usdz", "b/c.usda"}; a plain path as {path, ""}.
std::pair<std::string, std::string> split(const std::string &key) {
  const auto open = key.rfind(".usdz[");
  if (open == std::string::npos || key.back() != ']') return {key, {}};
  return {key.substr(0, open + 5), key.substr(open + 6, key.size() - open - 7)};
}

/// `name` beside `base` (a file), without "." and "..".
std::string beside(const std::string &base, const std::string &name) {
  return genericPathText((utf8Path(base).parent_path() / utf8Path(name)).lexically_normal());
}

bool isLayerExtension(const std::string &ext) { return ext == "usd" || ext == "usda" || ext == "usdc"; }

} // namespace

std::string usdKeyExtension(const std::string &key) {
  const auto [file, member] = split(key);
  std::string ext = pathText(utf8Path(member.empty() ? file : member).extension());
  if (!ext.empty()) ext.erase(0, 1);
  std::transform(ext.begin(), ext.end(), ext.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return ext;
}

std::string usdMessage(const std::string &text) {
  constexpr std::size_t kMaxLength = 240;
  static const std::regex kLocation(R"(\[(error|warn)\]\S+?:.*?\(\):\d+ |err_stack\[\d+\] )");
  std::string out;
  std::istringstream lines(text);
  for (std::string line; std::getline(lines, line) && out.size() < kMaxLength;) {
    line.resize(std::min(line.size(), 4 * kMaxLength)); // std::regex recurses per character
    line = std::regex_replace(line, kLocation, "");
    if (line.empty()) continue;
    if (!out.empty()) out += "; ";
    out += line;
  }
  if (out.size() > kMaxLength) out = out.substr(0, kMaxLength) + "...";
  return out;
}

UsdFiles::UsdFiles(std::string model, std::size_t limit)
    : model_(std::move(model)), root_(sidecarRoot(model_)), left_(limit) {}

std::optional<std::string> UsdFiles::path(const std::string &key) const {
  if (key == model_) return key;
  return sidecarFile(utf8Path(key), root_);
}

std::optional<UsdFiles::Bytes> UsdFiles::readDisk(const std::string &key) {
  const auto file = path(key);
  if (!file) return std::nullopt;
  std::error_code ec;
  const std::uintmax_t size = fs::file_size(utf8Path(*file), ec);
  const bool model = key == model_;
  if (ec || size > (model ? std::numeric_limits<std::size_t>::max() : left_)) return std::nullopt;
  auto data = std::make_shared<std::vector<std::uint8_t>>(static_cast<std::size_t>(size));
  std::ifstream in(utf8Path(*file), std::ios::binary);
  in.read(reinterpret_cast<char *>(data->data()), static_cast<std::streamsize>(size));
  if (!in.is_open() || in.bad()) return std::nullopt;
  data->resize(static_cast<std::size_t>(in.gcount()));
  if (!model) left_ -= data->size();
  return Bytes{data, data->data(), data->size()};
}

const UsdFiles::Archive *UsdFiles::archive(const std::string &key) {
  const auto [it, added] = archives_.try_emplace(key);
  if (!added) return it->second.get();
  auto bytes = readDisk(key);
  tinyusdz::USDZAsset info;
  std::string warn, err;
  if (!bytes || !tinyusdz::ReadUSDZAssetInfoFromMemory(bytes->data, bytes->size, /*asset_on_memory=*/true, &info,
                                                       &warn, &err))
    return nullptr;
  auto a = std::make_unique<Archive>();
  a->bytes = *bytes;
  std::size_t first = std::numeric_limits<std::size_t>::max();
  for (const auto &[name, range] : info.asset_map) {
    if (range.first > range.second || range.second > bytes->size) continue;
    a->members.emplace(name, range);
    if (range.first < first && isLayerExtension(usdKeyExtension(name))) {
      first = range.first;
      a->firstLayer = name;
    }
  }
  it->second = std::move(a);
  return it->second.get();
}

std::string UsdFiles::layerKey(const std::string &key) {
  const auto [file, member] = split(key);
  if (!member.empty()) return exists(key) ? key : std::string();
  // The model may be an archive under another name.
  const bool usdz = usdKeyExtension(file) == "usdz" || (key == model_ && tinyusdz::IsUSDZ(key));
  if (!usdz) return path(key) ? key : std::string();
  const Archive *a = archive(file);
  return a && !a->firstLayer.empty() ? file + "[" + a->firstLayer + "]" : std::string();
}

std::string UsdFiles::anchor(const std::string &layer, const std::string &name) {
  if (name.empty()) return name;
  const auto [file, member] = split(layer);
  if (member.empty()) {
    const std::string near = beside(file, name);
    if (exists(near)) return near;
    const std::string far = beside(model_, name);
    return exists(far) ? far : near;
  }
  const std::string near = file + "[" + beside(member, name) + "]";
  if (exists(near)) return near;
  const std::string far = file + "[" + genericPathText(utf8Path(name).lexically_normal()) + "]";
  return exists(far) ? far : near;
}

bool UsdFiles::exists(const std::string &key) {
  const auto [file, member] = split(key);
  if (member.empty()) return path(file).has_value();
  const Archive *a = archive(file);
  return a && a->members.count(member) != 0;
}

std::optional<UsdFiles::Bytes> UsdFiles::read(const std::string &key) {
  const auto [file, member] = split(key);
  if (member.empty()) return readDisk(file);
  const Archive *a = archive(file);
  if (!a) return std::nullopt;
  const auto it = a->members.find(member);
  if (it == a->members.end()) return std::nullopt;
  return Bytes{a->bytes.storage, a->bytes.data + it->second.first, it->second.second - it->second.first};
}

void UsdFiles::attach(tinyusdz::AssetResolutionResolver &r) {
  tinyusdz::AssetResolutionHandler h;
  h.resolve_fun = [](const char *name, const std::vector<std::string> &, std::string *out, std::string *,
                     void *self) {
    auto &me = *static_cast<UsdFiles *>(self);
    if (!me.exists(name)) {
      const std::string_view key(name), dir(me.root_);
      const std::size_t cut = dir.size() + (!dir.empty() && dir.back() != '/');
      const bool inside = !dir.empty() && key.starts_with(dir) && key.size() > cut && key[cut - 1] == '/';
      me.unresolved_.emplace(inside ? key.substr(cut) : key);
      return -1;
    }
    *out = name;
    return 0;
  };
  h.size_fun = [](const char *key, std::uint64_t *bytes, std::string *err, void *self) {
    auto &me = *static_cast<UsdFiles *>(self);
    const auto [file, member] = split(key);
    if (member.empty()) {
      std::error_code ec;
      const auto p = me.path(file);
      if (p) *bytes = fs::file_size(utf8Path(*p), ec);
      if (p && !ec && *bytes <= me.left_) return 0;
    } else if (const auto b = me.read(key)) {
      *bytes = b->size;
      return 0;
    }
    *err += std::string("could not read '") + key + "' within the model's size limit\n";
    return -1;
  };
  h.read_fun = [](const char *key, std::uint64_t capacity, std::uint8_t *data, std::uint64_t *bytes, std::string *,
                  void *self) {
    const auto b = static_cast<UsdFiles *>(self)->read(key);
    if (!b || b->size > capacity) return -1;
    if (b->size) std::memcpy(data, b->data, b->size);
    *bytes = b->size;
    return 0;
  };
  h.userdata = this;
  r.register_wildcard_asset_resolution_handler(h);
}

} // namespace x3d::runtime::importer
