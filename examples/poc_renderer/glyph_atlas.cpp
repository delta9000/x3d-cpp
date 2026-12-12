#include "detail/FrameDetail.hpp"

#include "StbttFontLibrary.hpp"
#include "StbttGlyphAtlas.hpp"

#include <cstdio>

namespace poc::detail {

void GlyphAtlas::upload(const x3d::runtime::io::stbtt::StbttFontLibrary &fonts) {
  // upload the baked glyph coverage atlas as an R8 texture (rows already
  // bottom-up, so no flip). Bound on unit 0 only for glyph-mesh draws.
  glyphAtlasRevision = fonts.atlasRevision();
  const auto &atlas = fonts.atlas();
  if (!atlas.ok) return;
  if (!glyphAtlasTex) glGenTextures(1, &glyphAtlasTex);
  glBindTexture(GL_TEXTURE_2D, glyphAtlasTex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, atlas.width, atlas.height, 0, GL_RED,
               GL_UNSIGNED_BYTE, atlas.coverage.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glBindTexture(GL_TEXTURE_2D, 0);
  std::fprintf(stderr, "[poc] glyph atlas %dx%d uploaded\n", atlas.width, atlas.height);
}

void GlyphAtlas::refresh(x3d::runtime::io::stbtt::StbttFontLibrary &fonts,
                         ex::SceneExtractor &extractor) {
  // FontLibrary fonts that arrived (or changed) re-lay Text on the next
  // delta and rebake the atlas, whose glyph UVs that layout uses.
  if (loadFonts(fonts, extractor) && fonts.atlasRevision() != glyphAtlasRevision) upload(fonts);
}

} // namespace poc::detail
