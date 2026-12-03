// runtime/io/stbtt/StbttFontLibrary.cpp — see StbttFontLibrary.hpp. Fonts are
// parsed by StbttFontMetrics.cpp (stbttFacesOf) and baked by
// StbttGlyphAtlas.cpp; this unit only tracks which libraries are loaded.
#include "StbttFontLibrary.hpp"
#include "../ReadFile.hpp"

#include <map>
#include <set>
#include <utility>

namespace x3d::runtime::io::stbtt {

using x3d::runtime::extract::AssetKind;
using x3d::runtime::extract::FontKey;
using x3d::runtime::extract::FontLibraryDesc;
using x3d::runtime::extract::FontMetrics;
using x3d::runtime::extract::GlyphResult;
using x3d::runtime::extract::ResourceDiagnostic;
using x3d::runtime::extract::ResourceRequest;

namespace {

enum class LoadState { Loading, Ready, Failed };

struct Library {
  FontLibraryDesc desc;
  LoadState state = LoadState::Loading;
  FontFaces faces; // named by the file, plus copies under the alias
  ResourceDiagnostic diagnostic;
};

}  // namespace

struct StbttFontLibrary::State {
  FontFaces builtin;
  x3d::runtime::extract::ResourceResolver fetch;
  int atlasEmPx = 0;
  std::vector<Library> libraries; // in the order of the last update
  std::set<std::string> loadingAliases;
  FontMetrics current;
  GlyphAtlas atlas;
  std::uint64_t atlasRevision = 0;

  void rebuild() {
    FontFaces all;
    loadingAliases.clear();
    for (const Library &lib : libraries) {
      if (lib.state == LoadState::Ready)
        all.insert(all.end(), lib.faces.begin(), lib.faces.end());
      else if (lib.state == LoadState::Loading && !lib.desc.family.empty())
        loadingAliases.insert(lib.desc.family);
    }
    all.insert(all.end(), builtin.begin(), builtin.end());
    if (atlasEmPx > 0) {
      GlyphAtlasResult baked = makeStbttFaceAtlas(std::move(all), atlasEmPx);
      atlas = std::move(baked.atlas);
      current = std::move(baked.fontMetrics);
      ++atlasRevision;
    } else {
      current = makeStbttFaceMetrics(std::move(all));
    }
  }

  void load(Library &lib) {
    ResourceRequest request;
    request.baseUrl = lib.desc.baseUrl;
    request.kind = AssetKind::Font;
    request.source = lib.desc.node;
    request.field = "url";
    std::size_t chosen = 0;
    const auto result =
        x3d::runtime::extract::resolveCandidates(fetch, lib.desc.urls, request, &chosen);
    if (result.pending()) return;
    ResourceDiagnostic &d = lib.diagnostic;
    d.sourceUrl = lib.desc.baseUrl;
    d.nodeType = "FontLibrary";
    d.nodeDEF = lib.desc.node ? std::string(lib.desc.node->getDEF()) : std::string();
    d.field = "url";
    if (result.failed()) {
      lib.state = LoadState::Failed;
      d.reason = ResourceDiagnostic::Reason::Unresolved;
      return;
    }
    auto bytes = std::make_shared<const std::vector<unsigned char>>(result.bytes.begin(),
                                                                    result.bytes.end());
    FontFaces faces = stbttFacesOf(bytes);
    if (faces.empty()) {
      lib.state = LoadState::Failed;
      d.reason = ResourceDiagnostic::Reason::Malformed;
      d.url = lib.desc.urls[chosen];
      return;
    }
    // The alias names the file's font when the file holds one family (a
    // collection of several families keeps only their own names).
    std::set<std::string> fileFamilies;
    for (const FontFace &f : faces) fileFamilies.insert(f.family);
    if (!lib.desc.family.empty() && fileFamilies.size() == 1) {
      const std::size_t n = faces.size();
      for (std::size_t i = 0; i < n; ++i) {
        FontFace alias = faces[i];
        alias.family = lib.desc.family;
        faces.push_back(std::move(alias));
      }
    }
    lib.faces = std::move(faces);
    lib.state = LoadState::Ready;
  }
};

StbttFontLibrary::StbttFontLibrary(FontFaceMap builtin,
                                   x3d::runtime::extract::ResourceResolver fetch,
                                   int atlasEmPx)
    : state_(std::make_shared<State>()) {
  for (auto &[family, path] : builtin) {
    auto bytes = std::make_shared<std::vector<unsigned char>>();
    if (!::x3d::runtime::io::detail::readFile(path, *bytes) || bytes->empty()) continue;
    FontFace face;
    face.family = family;
    face.bytes = std::move(bytes);
    state_->builtin.push_back(std::move(face));
  }
  state_->fetch = std::move(fetch);
  state_->atlasEmPx = atlasEmPx;
  state_->rebuild();
}

bool StbttFontLibrary::update(const std::vector<FontLibraryDesc> &libraries) {
  State &s = *state_;
  // The list order decides which font wins a family, so any change to it
  // changes the fonts served.
  bool changed = libraries.size() != s.libraries.size();
  for (std::size_t i = 0; !changed && i < libraries.size(); ++i)
    changed = !(s.libraries[i].desc == libraries[i]);
  // Keep each library whose description is unchanged; a changed or new one
  // starts loading again, and one still loading is asked again.
  std::vector<bool> taken(s.libraries.size(), false);
  std::vector<Library> next;
  for (const FontLibraryDesc &desc : libraries) {
    Library lib;
    lib.desc = desc;
    for (std::size_t j = 0; j < s.libraries.size(); ++j)
      if (!taken[j] && s.libraries[j].desc == desc) {
        taken[j] = true;
        lib = std::move(s.libraries[j]);
        break;
      }
    if (lib.state == LoadState::Loading) {
      s.load(lib);
      changed = changed || lib.state != LoadState::Loading;
    }
    next.push_back(std::move(lib));
  }
  s.libraries = std::move(next);
  if (changed) s.rebuild();
  return changed;
}

FontMetrics StbttFontLibrary::metrics() const {
  std::weak_ptr<State> weak = state_;
  return [weak](const FontKey &key) -> GlyphResult {
    const auto s = weak.lock();
    if (!s || !s->current) return GlyphResult::makeFailed();
    GlyphResult r = s->current(key);
    if (r.failed() && s->loadingAliases.count(key.family)) return GlyphResult::makePending();
    return r;
  };
}

const GlyphAtlas &StbttFontLibrary::atlas() const { return state_->atlas; }

std::uint64_t StbttFontLibrary::atlasRevision() const { return state_->atlasRevision; }

std::vector<std::string> StbttFontLibrary::families() const {
  std::set<std::string> names;
  for (const Library &lib : state_->libraries)
    for (const FontFace &f : lib.faces) names.insert(f.family);
  return {names.begin(), names.end()};
}

std::vector<ResourceDiagnostic> StbttFontLibrary::diagnostics() const {
  std::vector<ResourceDiagnostic> out;
  for (const Library &lib : state_->libraries)
    if (lib.state == LoadState::Failed) out.push_back(lib.diagnostic);
  return out;
}

}  // namespace x3d::runtime::io::stbtt
