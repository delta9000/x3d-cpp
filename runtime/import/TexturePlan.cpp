// TexturePlan.cpp — writes imported textures under <assetsRoot>/assets/.
#include "TexturePlan.hpp"

#include "AssetDocumentResolvers.hpp"
#include "PathConfine.hpp"
#include "../io/ktx2/Ktx2Input.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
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
  const std::string e = fs::path(name).extension().string();
  return e.empty() ? "" : lower(e.substr(1));
}

bool isWebSafe(const std::string &ext) {
  return ext == "png" || ext == "jpg" || ext == "jpeg";
}

/// Sniffs PNG/JPEG magic so a mislabelled embedded image still passes through.
std::string sniffExtension(const std::vector<std::uint8_t> &b) {
  if (b.size() >= 8 && b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G')
    return "png";
  if (b.size() >= 3 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) return "jpg";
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

TexturePlan planTextures(const ImportScene &scene, const TexturePlanOptions &opts,
                         TexturePlanReport *report) {
  TexturePlan plan;
  TexturePlanReport local;
  TexturePlanReport &rep = report ? *report : local;
#ifdef X3D_CPP_BUILD_KTX2
  const bool decodeKtx2 = static_cast<bool>(opts.decoder);
#else
  constexpr bool decodeKtx2 = false;
#endif

  std::vector<const TextureRef *> refs;
  for (const ImportMaterial &mat : scene.materials) collectRefs(mat.textures, refs);
  if (scene.background)
    for (const auto &face : scene.background->faces)
      if (face) refs.push_back(&*face);
  if (refs.empty()) return plan;

  const fs::path assetsDir = fs::path(opts.assetsRoot.empty() ? "." : opts.assetsRoot) / "assets";
  std::error_code ec;
  fs::create_directories(assetsDir, ec);
  if (ec) {
    rep.failed.push_back("cannot create " + assetsDir.string() + ": " + ec.message());
    return plan;
  }

  std::string urlPrefix = "assets";
  {
    const auto rel = fs::absolute(assetsDir).lexically_normal().lexically_relative(
        fs::absolute(opts.documentDir.empty() ? "." : opts.documentDir).lexically_normal());
    if (!rel.empty()) urlPrefix = rel.generic_string();
  }

  std::unordered_map<std::uint64_t, std::string> urlByHash;

  for (const TextureRef *refp : refs) {
    const TextureRef &ref = *refp;
    const std::string key = textureKey(ref);
    if (key.empty() || plan.urlByKey.count(key)) continue;

    std::vector<std::uint8_t> bytes;
    std::string ext;
    std::optional<fs::path> sourcePath; // decodable in place
    std::uint32_t rawW = 0, rawH = 0;
    if (ref.externalPath) {
      // ADR-0038 confinement: relative to the model, inside the texture root.
      const auto confined = x3d::codec::confineLocalIncludePath(
          uriDecode(*ref.externalPath), opts.modelDir,
          opts.textureRoot.empty() ? opts.modelDir : opts.textureRoot);
      if (!confined) {
        rep.failed.push_back(*ref.externalPath + ": absolute or outside the texture root");
        continue;
      }
      const fs::path p = *confined;
      if (!fs::is_regular_file(p, ec)) {
        rep.missing.push_back(*ref.externalPath);
        continue;
      }
      const bool loaded = decodeKtx2 ? io::ktx2::readTextureFile(p, bytes)
                                     : io::detail::readFile(p, bytes);
      if (!loaded) {
        if (decodeKtx2) rep.failed.push_back(key + ": could not read texture");
        else rep.missing.push_back(*ref.externalPath);
        continue;
      }
      sourcePath = p;
      ext = extensionOf(p.string());
    } else {
      const int idx = *ref.embeddedIndex;
      if (idx < 0 || static_cast<std::size_t>(idx) >= scene.embedded.size()) {
        rep.missing.push_back(key);
        continue;
      }
      const EmbeddedTexture &emb = scene.embedded[static_cast<std::size_t>(idx)];
      if (decodeKtx2 && emb.bytes.size() > io::ktx2::maxInputBytes && extract::isKtx2(emb.bytes)) {
        rep.failed.push_back(key + ": KTX2 exceeds the input limit");
        continue;
      }
      bytes = emb.bytes;
      rawW = emb.width;
      rawH = emb.height;
      ext = lower(emb.hintExt);
      if (bytes.empty()) {
        rep.missing.push_back(emb.key.empty() ? key : emb.key);
        continue;
      }
    }
    if (const std::string sniffed = sniffExtension(bytes); !sniffed.empty() && !rawW)
      ext = sniffed;
    if (ext == "jpeg") ext = "jpg";

    const std::uint64_t hash = fnv1a64(bytes);
    if (auto seen = urlByHash.find(hash); seen != urlByHash.end()) {
      plan.urlByKey[key] = seen->second;
      ++rep.deduplicated;
      continue;
    }
    const std::string stem = hexHash(hash);

    std::vector<std::uint8_t> out;
    std::string outExt;
    if (rawW && rawH) {
      if (bytes.size() < static_cast<std::size_t>(rawW) * rawH * 4) {
        rep.failed.push_back(key + ": raw texture shorter than its size");
        continue;
      }
      out = encodePng(rawW, rawH, bytes.data(), false);
      outExt = "png";
      ++rep.reencoded;
    } else if (isWebSafe(ext) && !opts.recompress) {
      out = std::move(bytes);
      outExt = ext;
    } else if (opts.decoder) {
      fs::path decodePath;
      fs::path temp;
      if (sourcePath) {
        decodePath = *sourcePath;
      } else {
        temp = assetsDir / (".decode_" + stem + "." + (ext.empty() ? "bin" : ext));
        if (!writeFile(temp, bytes)) {
          rep.failed.push_back(key + ": cannot write a temporary file to decode");
          continue;
        }
        decodePath = temp;
      }
      const TexturePixelResult res = opts.decoder(decodePath.string());
      if (!temp.empty()) fs::remove(temp, ec);
      if (!res.ready() || !res.pixels || res.pixels->width == 0 || res.pixels->height == 0 ||
          res.pixels->rgba.size() < static_cast<std::size_t>(res.pixels->width) *
                                        res.pixels->height * 4) {
        rep.failed.push_back(key + ": could not decode the image");
        continue;
      }
      // TextureResolver rows are bottom-up (X3D's image origin).
      out = encodePng(res.pixels->width, res.pixels->height, res.pixels->rgba.data(), true);
      outExt = "png";
      ++rep.reencoded;
    } else {
      out = std::move(bytes);
      outExt = ext.empty() ? "bin" : ext;
      rep.notWebSafe.push_back(key);
    }
    if (out.empty()) {
      rep.failed.push_back(key + ": encoding produced no data");
      continue;
    }

    const std::string fileName = stem + "." + outExt;
    if (!writeFile(assetsDir / fileName, out)) {
      rep.failed.push_back(key + ": cannot write " + (assetsDir / fileName).string());
      continue;
    }
    ++rep.written;
    const std::string url = urlPrefix + "/" + fileName;
    urlByHash[hash] = url;
    plan.urlByKey[key] = url;
  }
  return plan;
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
