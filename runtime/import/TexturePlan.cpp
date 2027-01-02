// TexturePlan.cpp — writes imported textures under <assetsRoot>/assets/.
#include "TexturePlan.hpp"

#include "AssetDocumentResolvers.hpp"
#include "FilePath.hpp"
#include "PathConfine.hpp"
#include "../io/ktx2/Ktx2Input.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

// stb_image_write is encode-only; this file is its single implementation site in
// the import library.
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#pragma GCC diagnostic ignored "-Wdeprecated-declarations" // sprintf on macOS
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace x3d::runtime::importer {

namespace {

namespace fs = std::filesystem;
using x3d::runtime::extract::TexturePixelResult;

std::uint64_t fnv1a64(const std::vector<std::uint8_t> &bytes) {
  std::uint64_t h = 0xcbf29ce484222325ULL;
  for (auto b : bytes) {
    h ^= b;
    h *= 0x100000001b3ULL;
  }
  return h;
}

std::string hexHash(std::uint64_t h) {
  char buf[17];
  std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(h));
  return buf;
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

std::string extensionOf(const std::string &name) {
  const std::string e = pathText(utf8Path(name).extension());
  return e.empty() ? "" : lower(e.substr(1));
}

bool isWebSafe(const std::string &ext) {
  return ext == "png" || ext == "jpg" || ext == "jpeg";
}

/// Sniffs PNG, JPEG and WebP magic so a mislabelled embedded image still passes through.
std::string sniffExtension(const std::vector<std::uint8_t> &b) {
  if (b.size() >= 8 && b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G')
    return "png";
  if (b.size() >= 3 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) return "jpg";
  if (b.size() >= 12 && std::memcmp(b.data(), "RIFF", 4) == 0 && std::memcmp(b.data() + 8, "WEBP", 4) == 0) return "webp";
  return "";
}

bool writeFile(const fs::path &path, const std::vector<std::uint8_t> &bytes) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) return false;
  if (!bytes.empty())
    f.write(reinterpret_cast<const char *>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
  return static_cast<bool>(f);
}

/// Percent-decodes a glTF/URI path ("my%20tex.png" -> "my tex.png").
std::string uriDecode(const std::string &s) {
  std::string out;
  out.reserve(s.size());
  for (std::size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '%' && i + 2 < s.size() && std::isxdigit(static_cast<unsigned char>(s[i + 1])) &&
        std::isxdigit(static_cast<unsigned char>(s[i + 2]))) {
      out += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16));
      i += 2;
    } else {
      out += s[i];
    }
  }
  return out;
}

void collectRefs(const TextureSlots &slots, std::vector<const TextureRef *> &out) {
  for (const auto *f : {&slots.baseColor, &slots.normal, &slots.emissive,
                        &slots.occlusion, &slots.metallicRoughness, &slots.specular,
                        &slots.shininess, &slots.ambient})
    if (f->has_value()) out.push_back(&**f);
}

/// Encodes RGBA8 texels (top row first; bottom row first when `bottomUp`) as
/// PNG. Rows are flipped here, not with stb's process-wide flip flag.
std::vector<std::uint8_t> encodePng(std::uint32_t w, std::uint32_t h,
                                    const std::uint8_t *rgba, bool bottomUp) {
  std::vector<std::uint8_t> out;
  std::vector<std::uint8_t> flipped;
  if (bottomUp) {
    const std::size_t row = static_cast<std::size_t>(w) * 4;
    flipped.resize(row * h);
    for (std::uint32_t y = 0; y < h; ++y)
      std::memcpy(flipped.data() + row * y, rgba + row * (h - 1 - y), row);
    rgba = flipped.data();
  }
  stbi_write_png_to_func(
      [](void *ctx, void *data, int size) {
        auto *v = static_cast<std::vector<std::uint8_t> *>(ctx);
        const auto *p = static_cast<const std::uint8_t *>(data);
        v->insert(v->end(), p, p + size);
      },
      &out, static_cast<int>(w), static_cast<int>(h), 4, rgba, static_cast<int>(w) * 4);
  return out;
}

} // namespace

namespace {

/// The bytes of one image as the model holds them.
struct SourceImage {
  std::vector<std::uint8_t> bytes;
  std::string ext;
  std::optional<fs::path> path; ///< decodable in place
  std::uint32_t rawWidth = 0, rawHeight = 0;
};

/// Eight-bit RGBA, bottom row first.
struct Pixels {
  std::uint32_t width = 0, height = 0;
  std::vector<std::uint8_t> rgba;
};

class Planner {
public:
  Planner(const ImportScene &scene, const TexturePlanOptions &opts, TexturePlanReport &rep)
      : scene_(scene), opts_(opts), rep_(rep) {}

  TexturePlan run() {
    std::vector<const TextureRef *> refs;
    for (const ImportMaterial &mat : scene_.materials) collectRefs(mat.textures, refs);
    if (scene_.background)
      for (const auto &face : scene_.background->faces)
        if (face) refs.push_back(&*face);
    if (refs.empty()) return {};

    assetsDir_ = utf8Path(opts_.assetsRoot.empty() ? "." : opts_.assetsRoot) / "assets";
    std::error_code ec;
    fs::create_directories(assetsDir_, ec);
    if (ec) {
      rep_.failed.push_back("cannot create " + pathText(assetsDir_) + ": " + ec.message());
      return {};
    }
    const auto rel = fs::absolute(assetsDir_).lexically_normal().lexically_relative(
        fs::absolute(utf8Path(opts_.documentDir.empty() ? "." : opts_.documentDir)).lexically_normal());
    if (!rel.empty()) urlPrefix_ = genericPathText(rel);

    for (const TextureRef *ref : refs) {
      const std::string key = textureKey(*ref);
      if (key.empty() || !done_.insert(key).second) continue;
      if (ref->packedIndex)
        packed(*ref->packedIndex, key);
      else
        copy(*ref, key);
    }
    for (auto *list : {&rep_.missing, &rep_.failed}) {
      std::set<std::string> seen;
      std::erase_if(*list, [&](const std::string &item) { return !seen.insert(item).second; });
    }
    return std::move(plan_);
  }

private:
  const ImportScene &scene_;
  const TexturePlanOptions &opts_;
  TexturePlanReport &rep_;
  TexturePlan plan_;
  fs::path assetsDir_;
  std::string urlPrefix_ = "assets";
  std::unordered_map<std::uint64_t, std::string> urlByHash_;
  std::set<std::string> done_;
  /// Texels packed textures may still hold: a file can name one large image in
  /// any number of combinations.
  std::uint64_t packedTexelsLeft_ = std::uint64_t{1} << 30;
#ifdef X3D_CPP_BUILD_KTX2
  const bool decodeKtx2_ = static_cast<bool>(opts_.decoder);
#else
  static constexpr bool decodeKtx2_ = false;
#endif

  std::optional<SourceImage> load(const TextureRef &ref, const std::string &key) {
    SourceImage out;
    if (ref.externalPath) {
      if (ref.externalPath->empty()) return std::nullopt; // the backend has reported it
      // ADR-0038 confinement: relative to the model, inside the texture root.
      const auto confined = x3d::codec::confineLocalIncludePath(
          uriDecode(*ref.externalPath), opts_.modelDir,
          opts_.textureRoot.empty() ? opts_.modelDir : opts_.textureRoot);
      if (!confined) {
        rep_.failed.push_back(*ref.externalPath + ": absolute or outside the texture root");
        return std::nullopt;
      }
      const fs::path p = utf8Path(*confined);
      if (std::error_code ec; !fs::is_regular_file(p, ec)) {
        rep_.missing.push_back(*ref.externalPath);
        return std::nullopt;
      }
      const bool loaded = decodeKtx2_ ? io::ktx2::readTextureFile(*confined, out.bytes)
                                      : io::detail::readFile(*confined, out.bytes);
      if (!loaded) {
        if (decodeKtx2_) rep_.failed.push_back(key + ": could not read texture");
        else rep_.missing.push_back(*ref.externalPath);
        return std::nullopt;
      }
      out.path = p;
      out.ext = extensionOf(*confined);
    } else {
      const int idx = ref.embeddedIndex.value_or(-1);
      if (idx < 0 || static_cast<std::size_t>(idx) >= scene_.embedded.size()) {
        rep_.missing.push_back(key);
        return std::nullopt;
      }
      const EmbeddedTexture &emb = scene_.embedded[static_cast<std::size_t>(idx)];
      if (decodeKtx2_ && emb.bytes.size() > io::ktx2::maxInputBytes && extract::isKtx2(emb.bytes)) {
        rep_.failed.push_back(key + ": KTX2 exceeds the input limit");
        return std::nullopt;
      }
      if (emb.bytes.empty()) {
        rep_.missing.push_back(emb.key.empty() ? key : emb.key);
        return std::nullopt;
      }
      out.bytes = emb.bytes;
      out.rawWidth = emb.width;
      out.rawHeight = emb.height;
      out.ext = lower(emb.hintExt);
      if (out.rawWidth && out.rawHeight &&
          out.bytes.size() / 4 / out.rawWidth < out.rawHeight) {
        rep_.failed.push_back(key + ": raw texture shorter than its size");
        return std::nullopt;
      }
    }
    if (const std::string sniffed = sniffExtension(out.bytes); !sniffed.empty() && !out.rawWidth)
      out.ext = sniffed;
    if (out.ext == "jpeg") out.ext = "jpg";
    return out;
  }

  /// `image` as texels; needs opts_.decoder unless the image is raw.
  std::optional<Pixels> decode(const SourceImage &image, const std::string &key) {
    if (image.rawWidth && image.rawHeight) {
      Pixels out{image.rawWidth, image.rawHeight, {}};
      const std::size_t row = static_cast<std::size_t>(out.width) * 4;
      out.rgba.resize(row * out.height);
      for (std::size_t y = 0; y < out.height; ++y)
        std::memcpy(out.rgba.data() + row * y, image.bytes.data() + row * (out.height - 1 - y), row);
      return out;
    }
    std::error_code ec;
    fs::path decodePath, temp;
    if (image.path) {
      decodePath = *image.path;
    } else {
      temp = assetsDir_ / (".decode_" + hexHash(fnv1a64(image.bytes)) + "." + (image.ext.empty() ? "bin" : image.ext));
      if (!writeFile(temp, image.bytes)) {
        rep_.failed.push_back(key + ": cannot write a temporary file to decode");
        return std::nullopt;
      }
      decodePath = temp;
    }
    // TextureResolver rows are bottom-up (X3D's image origin).
    const TexturePixelResult res = opts_.decoder(pathText(decodePath));
    if (!temp.empty()) fs::remove(temp, ec);
    if (!res.ready() || !res.pixels || res.pixels->width == 0 || res.pixels->height == 0 ||
        res.pixels->rgba.size() < static_cast<std::size_t>(res.pixels->width) *
                                      res.pixels->height * 4) {
      rep_.failed.push_back(key + ": could not decode the image");
      return std::nullopt;
    }
    return Pixels{res.pixels->width, res.pixels->height,
                  {res.pixels->rgba.begin(), res.pixels->rgba.end()}};
  }

  /// Writes `bytes`, named after `hash`, and gives `key` its url.
  void store(const std::string &key, std::uint64_t hash, const std::string &ext,
             const std::vector<std::uint8_t> &bytes) {
    if (bytes.empty()) {
      rep_.failed.push_back(key + ": encoding produced no data");
      return;
    }
    const std::string fileName = hexHash(hash) + "." + ext;
    if (!writeFile(assetsDir_ / fileName, bytes)) {
      rep_.failed.push_back(key + ": cannot write " + pathText(assetsDir_ / fileName));
      return;
    }
    ++rep_.written;
    plan_.urlByKey[key] = urlByHash_[hash] = urlPrefix_ + "/" + fileName;
  }

  bool reuse(const std::string &key, std::uint64_t hash) {
    const auto seen = urlByHash_.find(hash);
    if (seen == urlByHash_.end()) return false;
    plan_.urlByKey[key] = seen->second;
    ++rep_.deduplicated;
    return true;
  }

  void copy(const TextureRef &ref, const std::string &key) {
    const auto image = load(ref, key);
    if (!image) return;
    const std::uint64_t hash = fnv1a64(image->bytes);
    if (reuse(key, hash)) return;
    if (image->rawWidth && image->rawHeight) {
      ++rep_.reencoded;
      store(key, hash, "png", encodePng(image->rawWidth, image->rawHeight, image->bytes.data(), false));
    } else if (isWebSafe(image->ext) && !opts_.recompress) {
      store(key, hash, image->ext, image->bytes);
    } else if (opts_.decoder && image->ext != "webp") { // the C++ decoders do not read WebP, and hosts do
      const auto pixels = decode(*image, key);
      if (!pixels) return;
      ++rep_.reencoded;
      store(key, hash, "png", encodePng(pixels->width, pixels->height, pixels->rgba.data(), true));
    } else {
      rep_.notWebSafe.push_back(key);
      store(key, hash, image->ext.empty() ? "bin" : image->ext, image->bytes);
    }
  }

  void packed(int index, const std::string &key) {
    if (index < 0 || static_cast<std::size_t>(index) >= scene_.packed.size()) return;
    const PackedTexture &pack = scene_.packed[static_cast<std::size_t>(index)];
    if (opts_.decoder && packedTexelsLeft_ && assemble(pack, key)) return;
    rep_.unpacked.push_back(key);
    // Assembly stops at the first image it cannot use: name every missing one.
    for (const PackedChannel &c : pack.channels)
      if (c.image && !c.image->packedIndex) (void)load(*c.image, textureKey(*c.image));
    if (!pack.fallback || pack.fallback->packedIndex) return;
    const std::string other = textureKey(*pack.fallback);
    if (done_.insert(other).second) copy(*pack.fallback, other);
    if (const auto it = plan_.urlByKey.find(other); it != plan_.urlByKey.end()) {
      const std::string url = it->second;
      plan_.urlByKey[key] = url;
    }
  }

  /// Samples every source at the size of the largest one. False when a
  /// source cannot be read.
  bool assemble(const PackedTexture &pack, const std::string &key) {
    std::map<std::string, Pixels> sources;
    std::array<const Pixels *, 4> source{};
    std::uint32_t width = 1, height = 1;
    for (std::size_t c = 0; c < 4; ++c) {
      const auto &ref = pack.channels[c].image;
      if (!ref) continue;
      if (ref->packedIndex) return false;
      const std::string from = textureKey(*ref);
      auto it = sources.find(from);
      if (it == sources.end()) {
        const auto image = load(*ref, from);
        auto pixels = image ? decode(*image, from) : std::nullopt;
        if (!pixels) return false;
        it = sources.emplace(from, std::move(*pixels)).first;
      }
      const Pixels &p = it->second;
      source[c] = &p;
      if (std::uint64_t{p.width} * p.height > std::uint64_t{width} * height) {
        width = p.width;
        height = p.height;
      }
    }

    const std::uint64_t texels = std::uint64_t{width} * height;
    if (texels > packedTexelsLeft_) {
      packedTexelsLeft_ = 0;
      return false;
    }
    packedTexelsLeft_ -= texels;
    std::vector<std::uint8_t> out(static_cast<std::size_t>(texels) * 4);
    for (std::size_t c = 0; c < 4; ++c) {
      const PackedChannel &from = pack.channels[c];
      std::array<std::uint8_t, 256> value;
      for (std::size_t v = 0; v < 256; ++v) {
        const float f = (source[c] ? static_cast<float>(v) / 255.0f : 0.0f) * from.scale + from.bias;
        value[v] = static_cast<std::uint8_t>(std::lround(std::clamp(f, 0.0f, 1.0f) * 255.0f));
      }
      if (!source[c]) {
        for (std::size_t i = c; i < out.size(); i += 4) out[i] = value[0];
        continue;
      }
      const Pixels &p = *source[c];
      std::size_t channel = static_cast<std::size_t>(std::clamp(from.channel, 0, PackedChannel::kCoverage));
      if (from.channel == PackedChannel::kCoverage) {
        channel = 0;
        for (std::size_t i = 3; i < p.rgba.size() && !channel; i += 4)
          if (p.rgba[i] != 255) channel = 3;
      }
      for (std::size_t y = 0; y < height; ++y) {
        const std::size_t row = y * p.height / height * p.width;
        for (std::size_t x = 0; x < width; ++x)
          out[(y * width + x) * 4 + c] = value[p.rgba[(row + x * p.width / width) * 4 + channel]];
      }
    }
    ++rep_.packed;
    const std::uint64_t hash = fnv1a64(out);
    if (!reuse(key, hash)) store(key, hash, "png", encodePng(width, height, out.data(), true));
    return plan_.urlByKey.count(key) != 0;
  }
};

} // namespace

TexturePlan planTextures(const ImportScene &scene, const TexturePlanOptions &opts,
                         TexturePlanReport *report) {
  TexturePlanReport local;
  return Planner(scene, opts, report ? *report : local).run();
}

namespace {

std::string base64(const std::vector<std::uint8_t> &bytes) {
  static constexpr char digits[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve((bytes.size() + 2) / 3 * 4);
  for (std::size_t i = 0; i < bytes.size(); i += 3) {
    const std::uint32_t n = std::uint32_t{bytes[i]} << 16 |
        (i + 1 < bytes.size() ? std::uint32_t{bytes[i + 1]} << 8 : 0u) |
        (i + 2 < bytes.size() ? std::uint32_t{bytes[i + 2]} : 0u);
    out += digits[n >> 18 & 63];
    out += digits[n >> 12 & 63];
    out += i + 1 < bytes.size() ? digits[n >> 6 & 63] : '=';
    out += i + 2 < bytes.size() ? digits[n & 63] : '=';
  }
  return out;
}

std::string mediaType(const std::string &ext) {
  if (ext == "jpg" || ext == "jpeg") return "image/jpeg";
  if (ext == "ktx2") return "image/ktx2";
  if (ext.empty()) return "application/octet-stream";
  return "image/" + ext;
}

} // namespace

TexturePlan planTextureUrls(const ImportScene &scene, const std::string &baseDir,
                            std::size_t maxEmbeddedBytes) {
  TexturePlan plan;
  std::vector<const TextureRef *> refs;
  for (const ImportMaterial &mat : scene.materials) collectRefs(mat.textures, refs);
  if (scene.background)
    for (const auto &face : scene.background->faces)
      if (face) refs.push_back(&*face);
  for (const TextureRef *ref : refs) {
    const std::string key = textureKey(*ref);
    // A packed texture has no url of its own here.
    if (ref->packedIndex && *ref->packedIndex >= 0 &&
        static_cast<std::size_t>(*ref->packedIndex) < scene.packed.size() &&
        scene.packed[static_cast<std::size_t>(*ref->packedIndex)].fallback)
      ref = &*scene.packed[static_cast<std::size_t>(*ref->packedIndex)].fallback;
    if (key.empty() || plan.urlByKey.count(key)) continue;
    if (ref->externalPath) {
      plan.urlByKey.emplace(key, x3d::codec::asset_document_detail::resolveUrl(*ref->externalPath, baseDir));
    } else if (ref->embeddedIndex && *ref->embeddedIndex >= 0 &&
               static_cast<std::size_t>(*ref->embeddedIndex) < scene.embedded.size()) {
      const EmbeddedTexture &e = scene.embedded[static_cast<std::size_t>(*ref->embeddedIndex)];
      if (e.width || e.height || e.bytes.empty() || e.bytes.size() > maxEmbeddedBytes) continue;
      plan.urlByKey.emplace(key, "data:" + mediaType(e.hintExt) + ";base64," + base64(e.bytes));
    }
  }
  return plan;
}

} // namespace x3d::runtime::importer
