// stb_truetype FontMetrics adapter. Font library headers stay private.
// See ADR-0025.
#ifndef X3D_RUNTIME_IO_STBTT_STBTT_FONT_METRICS_HPP
#define X3D_RUNTIME_IO_STBTT_STBTT_FONT_METRICS_HPP

#include "FontMetrics.hpp"  // x3d::runtime::extract::FontMetrics

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace x3d::runtime::io::stbtt {

/// family -> TTF/OTF file path. Supports PLAIN style only.
using FontFaceMap = std::map<std::string, std::string>;

/// Returns a FontMetrics that reads glyph advances via stb_truetype.
///
/// On call with FontKey{family, style, codepoint}: looks up `family` in `faces`;
/// returns Failed if the family is unmapped, the style is not PLAIN, the file
/// cannot be read, or the codepoint maps to glyph 0 (.notdef). On success
/// returns Ready with advanceEm = rawAdvance / rawUnitsPerEm (unscaled), and
/// hasAtlasUv = false. See the adapter contract in FontMetrics.hpp. Each file is
/// read once, on first use; several threads may call the result at once.
x3d::runtime::extract::FontMetrics makeStbttFontMetrics(FontFaceMap faces);

/// One in-memory face: the font file's bytes (shared; the metrics built from it
/// keep them alive), its index in a font collection, and the X3D family and
/// FontStyle.style ("PLAIN", "BOLD", "ITALIC", "BOLDITALIC") it serves.
struct FontFace {
  std::string family;
  std::string style = "PLAIN";
  std::shared_ptr<const std::vector<unsigned char>> bytes;
  int index = 0;
};
using FontFaces = std::vector<FontFace>;

/// FontMetrics over in-memory faces, by the same rules as the file-path
/// variant. A key's family selects its faces; the first face with the key's
/// style serves it, else the family's first PLAIN face, else its first face
/// (style substitution). Faces stb_truetype cannot read are dropped.
x3d::runtime::extract::FontMetrics makeStbttFaceMetrics(FontFaces faces);

/// The faces in a font file, one per font (a collection holds several), each
/// named by its typographic family (name ID 16, else ID 1) with the style its
/// head.macStyle bits give. Empty when stb_truetype cannot read the bytes.
FontFaces stbttFacesOf(const std::shared_ptr<const std::vector<unsigned char>>& bytes);

}  // namespace x3d::runtime::io::stbtt

#endif  // X3D_RUNTIME_IO_STBTT_STBTT_FONT_METRICS_HPP
