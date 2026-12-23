// runtime/io/stbtt/StbttFontMetrics.cpp — the one translation unit where
// stb_truetype meets the FontMetrics seam. STB_TRUETYPE_IMPLEMENTATION is
// defined here and nowhere else; stb_truetype.h is included private (see CMake)
// so it never leaks. The factory returns a std::function exchanging only std
// types, so linking x3d_stbtt pulls in no stb headers.
#include "StbttFontMetrics.hpp"
#include "../ReadFile.hpp"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
// The bytes of the font this thread is reading; see detail::FontBytes.
thread_local std::span<const unsigned char> readable;

std::size_t bytesAt(const unsigned char* p) {
  const auto less = std::less<const unsigned char*>();
  const unsigned char* end = readable.data() + readable.size();
  return less(p, readable.data()) || !less(p, end) ? 0 : static_cast<std::size_t>(end - p);
}
}  // namespace

#define STBTT_bytes_at(p) bytesAt(p)
#define STBTT_assert(x) ((void)0)  // a malformed font is not a program error
#define STB_TRUETYPE_IMPLEMENTATION
#include "StbttFace.hpp"

namespace x3d::runtime::io::stbtt {
namespace detail {

FontBytes::FontBytes(std::span<const unsigned char> bytes) : previous_(readable) { readable = bytes; }
FontBytes::~FontBytes() { readable = previous_; }

int unitsPerEm(const stbtt_fontinfo& info) {
  const unsigned char* p = info.data + info.head + 18;
  return (p[0] << 8) | p[1];
}

bool initFace(std::span<const unsigned char> b, int index, stbtt_fontinfo& info) {
  // Check what this file reads directly: the table directory, then the 54-byte
  // 'head' table (unitsPerEm at 18, macStyle at 44). Every table lookup scans
  // the directory, and OpenType registers fewer than 100 tables.
  constexpr std::size_t kMaxTables = 256;
  const std::size_t n = b.size();
  if (n < 12) return false;
  const FontBytes scope(b);
  const int off = stbtt_GetFontOffsetForIndex(b.data(), index);
  if (off < 0 || static_cast<std::size_t>(off) + 12 > n) return false;
  const std::size_t tables = (std::size_t(b[std::size_t(off) + 4]) << 8) | b[std::size_t(off) + 5];
  if (tables > kMaxTables || std::size_t(off) + 12 + 16 * tables > n) return false;
  if (!stbtt_InitFont(&info, b.data(), off)) return false;
  if (info.head <= 0 || static_cast<std::size_t>(info.head) + 54 > n) return false;
  return unitsPerEm(info) >= 16;  // the OpenType minimum
}

}  // namespace detail

namespace {

// One font file: the byte buffer (stbtt_fontinfo points into it, so it must
// outlive the info) + the parsed font info, read on first use.
struct Face {
  std::once_flag loaded;
  std::vector<unsigned char> bytes;
  stbtt_fontinfo info{};
  bool ok = false;
};

// The faces by family and by path. The maps never change after construction, so
// sessions on several threads can share one FontMetrics.
struct State {
  explicit State(FontFaceMap map) : faces(std::move(map)) {
    for (const auto& [family, path] : faces) byPath.try_emplace(path);
  }

  const FontFaceMap faces;
  std::unordered_map<std::string, Face> byPath;

  const Face* faceFor(const std::string& family) {
    const auto it = faces.find(family);
    if (it == faces.end()) return nullptr;
    Face& face = byPath.at(it->second);
    std::call_once(face.loaded, [&] {
      face.ok = ::x3d::runtime::io::detail::readFile(it->second, face.bytes) &&
                detail::initFace(face.bytes, 0, face.info);
    });
    return face.ok ? &face : nullptr;
  }
};

using x3d::runtime::extract::FontKey;
using x3d::runtime::extract::GlyphMetrics;
using x3d::runtime::extract::GlyphResult;

// Unscaled metrics of `codepoint` in `info` over `bytes` (adapter contract,
// FontMetrics.hpp).
GlyphResult glyphMetrics(std::span<const unsigned char> bytes, const stbtt_fontinfo& info,
                         std::uint32_t codepoint) {
  const detail::FontBytes scope(bytes);
  const int glyph = stbtt_FindGlyphIndex(&info, static_cast<int>(codepoint));
  if (glyph == 0) return GlyphResult::makeFailed();  //.notdef → Failed (rule 3)

  int advance = 0, lsb = 0;
  stbtt_GetGlyphHMetrics(&info, glyph, &advance, &lsb);  // unscaled (rule 1)

  const int upm = detail::unitsPerEm(info);              // raw uint16 (rule 2)
  int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  stbtt_GetGlyphBox(&info, glyph, &x0, &y0, &x1, &y1);
  int ascent = 0, descent = 0, lineGap = 0;
  stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
  const float em = static_cast<float>(upm);
  GlyphMetrics metrics;
  metrics.advanceEm = static_cast<float>(advance) / em;
  metrics.bearingX = static_cast<float>(x0) / em;
  metrics.sizeX = static_cast<float>(x1 - x0) / em;
  metrics.sizeY = static_cast<float>(y1 - y0) / em;
  metrics.top = static_cast<float>(y1) / em;
  metrics.ascent = static_cast<float>(ascent) / em;
  metrics.descent = static_cast<float>(descent) / em;
  metrics.hasGlyphBox = true;
  return GlyphResult::makeReady(metrics);
}

// One in-memory face with its parsed info (which points into face.bytes).
struct MemoryFace {
  FontFace face;
  stbtt_fontinfo info{};
};

// The face serving FontStyle.style `style` among one family's faces: the
// first with that style, else the first PLAIN one, else the first.
const MemoryFace* chooseStyle(const std::vector<std::shared_ptr<MemoryFace>>& faces,
                              const std::string& style) {
  const std::string want = style.empty() ? "PLAIN" : style;
  for (const auto& f : faces)
    if (f->face.style == want) return f.get();
  for (const auto& f : faces)
    if (f->face.style == "PLAIN") return f.get();
  return faces.empty() ? nullptr : faces.front().get();
}

bool initFace(const FontFace& face, stbtt_fontinfo& info) {
  return face.bytes && detail::initFace(*face.bytes, face.index, info);
}

// A name-table string (UTF-16BE for Windows/Unicode platforms, single-byte for
// Mac Roman) as UTF-8; empty when the font lacks it.
std::string nameString(std::span<const unsigned char> bytes, const stbtt_fontinfo& info, int nameId) {
  const detail::FontBytes scope(bytes);
  struct Platform { int platform, encoding, language; bool utf16; };
  constexpr Platform kPlatforms[] = {
      {3, 1, 0x409, true}, {0, 3, 0, true}, {0, 4, 0, true}, {1, 0, 0, false}};
  for (const Platform& p : kPlatforms) {
    int len = 0;
    const char* raw = stbtt_GetFontNameString(&info, &len, p.platform, p.encoding,
                                              p.language, nameId);
    if (!raw || len <= 0 ||
        static_cast<std::size_t>(len) > bytesAt(reinterpret_cast<const unsigned char*>(raw)))
      continue;
    std::string out;
    if (!p.utf16) {
      out.assign(raw, static_cast<std::size_t>(len));
      return out;
    }
    for (int i = 0; i + 1 < len; i += 2) {
      std::uint32_t cp = (static_cast<unsigned char>(raw[i]) << 8) |
                         static_cast<unsigned char>(raw[i + 1]);
      if (cp >= 0xD800 && cp < 0xDC00 && i + 3 < len) {  // surrogate pair
        const std::uint32_t lo = (static_cast<unsigned char>(raw[i + 2]) << 8) |
                                 static_cast<unsigned char>(raw[i + 3]);
        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
        i += 2;
      }
      if (cp < 0x80) {
        out += static_cast<char>(cp);
      } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
      } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
      } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
      }
    }
    if (!out.empty()) return out;
  }
  return {};
}

}  // namespace

x3d::runtime::extract::FontMetrics makeStbttFontMetrics(FontFaceMap faces) {
  auto state = std::make_shared<State>(std::move(faces));
  return [state](const FontKey& key) -> GlyphResult {
    if (!key.style.empty() && key.style != "PLAIN") return GlyphResult::makeFailed();

    const Face* face = state->faceFor(key.family);
    if (!face) return GlyphResult::makeFailed();
    return glyphMetrics(face->bytes, face->info, key.codepoint);
  };
}

x3d::runtime::extract::FontMetrics makeStbttFaceMetrics(FontFaces faces) {
  // family -> faces in listed order; the first face per (family, style) wins.
  auto table = std::make_shared<std::map<std::string, std::vector<std::shared_ptr<MemoryFace>>>>();
  for (FontFace& f : faces) {
    auto loaded = std::make_shared<MemoryFace>();
    loaded->face = std::move(f);
    if (!initFace(loaded->face, loaded->info)) continue;
    (*table)[loaded->face.family].push_back(std::move(loaded));
  }
  return [table](const FontKey& key) -> GlyphResult {
    const auto it = table->find(key.family);
    if (it == table->end()) return GlyphResult::makeFailed();
    const MemoryFace* face = chooseStyle(it->second, key.style);
    return face ? glyphMetrics(*face->face.bytes, face->info, key.codepoint)
                : GlyphResult::makeFailed();
  };
}

FontFaces stbttFacesOf(const std::shared_ptr<const std::vector<unsigned char>>& bytes) {
  FontFaces out;
  if (!bytes || bytes->size() < 12) return out;
  // A collection's count comes from the file, and its entries can all name the
  // same font.
  constexpr int kMaxFaces = 1024;
  const int count = [&] {
    const detail::FontBytes scope(*bytes);
    return std::clamp(stbtt_GetNumberOfFonts(bytes->data()), 1, kMaxFaces);
  }();
  for (int i = 0; i < count; ++i) {
    FontFace face;
    face.bytes = bytes;
    face.index = i;
    stbtt_fontinfo info{};
    if (!initFace(face, info)) continue;
    face.family = nameString(*bytes, info, 16);  // typographic family
    if (face.family.empty()) face.family = nameString(*bytes, info, 1);
    if (face.family.empty()) continue;
    const unsigned char* head = info.data + info.head;
    const int macStyle = (head[44] << 8) | head[45];
    const bool bold = macStyle & 1, italic = macStyle & 2;
    face.style = bold && italic ? "BOLDITALIC" : bold ? "BOLD" : italic ? "ITALIC" : "PLAIN";
    out.push_back(std::move(face));
  }
  return out;
}

}  // namespace x3d::runtime::io::stbtt
