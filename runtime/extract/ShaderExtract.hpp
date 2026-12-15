// ShaderExtract.hpp — §31 programmable-shader selection and program assembly.
// namespace x3d::runtime::extract. Header-only and IO-free.
//
// selectShader() walks an Appearance's `shaders` list in order (§31.2.2.3) and
// returns the first candidate the host can run, assembled into the
// ShaderProgramDesc a renderer binds:
//
//   * Supported nodes: ComposedShader (ShaderPart children) and ProgramShader
//     (ShaderProgram children), with language "GLSL" (case-insensitive). Every
//     other node or language is skipped and stays inert, which §31.2.2.3
//     permits: a browser picks the first shader it supports. PackagedShader is
//     not supported.
//   * Source of each part/program, in order: an inline body (`sourceCode`, the
//     XML CDATA) if non-empty, else the first `url` that resolves. A `data:`
//     url (RFC 2397, percent-encoded or ;base64) is decoded here; any other url
//     goes to ShaderOptions::resolver with AssetKind::Shader. load=FALSE skips
//     the url list. A Pending url makes the candidate not-yet-valid
//     (`pending`), so a System can retry it later.
//   * Validity: every part resolved with a known `type`, then
//     ShaderOptions::validator (a host compile/link check). The default
//     validator is structural: one VERTEX and one FRAGMENT stage, and at most
//     one stage of each type. The SDK cannot compile GLSL itself.
//   * Uniforms: the shader's author <field>s (ProgramShader: each program's, in
//     order) with their current values from the DynamicFieldStore. SF scalar,
//     vector, colour and matrix fields map onto X3DFieldValue; SFDouble/SFTime
//     narrow to float, SFRotation becomes (x,y,z,angle) and SFVec*d/SFMatrix*d
//     narrow to float. SFNode/MF fields are listed with an empty value: the
//     descriptor has no texture or array channel.
#ifndef X3D_RUNTIME_EXTRACT_SHADER_EXTRACT_HPP
#define X3D_RUNTIME_EXTRACT_SHADER_EXTRACT_HPP

#include "AssetResolver.hpp"
#include "MaterialSystem.hpp"
#include "DynamicFieldStore.hpp"
#include "RenderItem.hpp"
#include "ShaderOptions.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/ComposedShader.hpp"
#include "x3d/nodes/ProgramShader.hpp"
#include "x3d/nodes/ShaderPart.hpp"
#include "x3d/nodes/ShaderProgram.hpp"
#include "x3d/nodes/X3DShaderNode.hpp"
#include "x3d/nodes/X3DTextureNode.hpp"
#include "x3d/nodes/X3DUrlObject.hpp"

#include <any>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime::extract {


/// One evaluated entry of an Appearance's shaders list.
struct ShaderCandidate {
  const X3DNode *node = nullptr;
  bool supported = false; // node type + language this host runs
  bool languageSupported = false;
  bool valid = false;     // meaningful only when supported
  bool pending = false;   // a url is still loading; retry later
  std::string error;
};

/// selectShader()'s result. `candidates` lists entries in order up to and
/// including the selected one; later entries were not evaluated.
struct ShaderSelection {
  const X3DNode *selected = nullptr;
  std::optional<ShaderProgramDesc> program; // set iff selected
  std::vector<ShaderCandidate> candidates;
};

namespace shader_detail {

inline std::string upperAscii(std::string s) {
  for (char &c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

inline std::optional<ShaderStageDesc::Stage> stageOf(const std::string &type) {
  using S = ShaderStageDesc::Stage;
  const std::string t = upperAscii(type);
  if (t == "VERTEX") return S::Vertex;
  if (t == "FRAGMENT") return S::Fragment;
  if (t == "GEOMETRY") return S::Geometry;
  if (t == "TESS_CONTROL") return S::TessControl;
  if (t == "TESS_EVALUATION") return S::TessEval;
  return std::nullopt;
}

inline int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

inline std::optional<std::string> decodeBase64(const std::string &in) {
  std::string out;
  std::uint32_t acc = 0;
  int bits = 0;
  for (char c : in) {
    int v;
    if (c >= 'A' && c <= 'Z') v = c - 'A';
    else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
    else if (c >= '0' && c <= '9') v = c - '0' + 52;
    else if (c == '+' || c == '-') v = 62;
    else if (c == '/' || c == '_') v = 63;
    else if (c == '=' || std::isspace(static_cast<unsigned char>(c))) continue;
    else return std::nullopt;
    acc = (acc << 6) | static_cast<std::uint32_t>(v);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out.push_back(static_cast<char>((acc >> bits) & 0xFFu));
    }
  }
  return out;
}

/// RFC 2397 `data:[<mediatype>][;base64],<data>`. Nullopt when malformed.
inline std::optional<std::string> decodeDataUrl(const std::string &url) {
  const std::size_t comma = url.find(',');
  if (comma == std::string::npos) return std::nullopt;
  const std::string meta = url.substr(5, comma - 5);
  const std::string payload = url.substr(comma + 1);
  const bool base64 = meta.size() >= 7 &&
                      upperAscii(meta.substr(meta.size() - 7)) == ";BASE64";
  if (base64) return decodeBase64(payload);
  std::string out;
  for (std::size_t i = 0; i < payload.size(); ++i) {
    if (payload[i] == '%' && i + 2 < payload.size()) {
      const int hi = hexValue(payload[i + 1]), lo = hexValue(payload[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out.push_back(static_cast<char>(hi * 16 + lo));
        i += 2;
        continue;
      }
    }
    out.push_back(payload[i]);
  }
  return out;
}

enum class SourceState { Ready, Pending, Failed };

template <class StageNode> bool hasStageSource(const StageNode &part) {
  return !part.getSourceCode().empty() || !part.getUrl().empty();
}

/// Read and, when a stage compiler is supplied, compile candidates in URL
/// order. A pending candidate keeps the cursor so the next tick resumes there.
inline SourceState resolveStageSource(const x3d::nodes::X3DUrlObject &part, const SFString &inlineSource,
                                      const ShaderOptions &opts, ShaderStageDesc &stage,
                                      std::size_t &next, std::string &error) {
  const auto accept = [&](std::string source) {
    stage.source = std::move(source);
    if (opts.compiler) {
      auto result = opts.compiler(stage);
      if (!result.valid) {
        error = result.error.empty() ? "part compilation failed" : std::move(result.error);
        stage.source.clear();
        return false;
      }
    }
    error.clear();
    return true;
  };
  if (!inlineSource.empty())
    return accept(inlineSource) ? SourceState::Ready : SourceState::Failed;
  if (!part.getLoad()) return SourceState::Failed;
  const auto &urls = part.getUrl();
  for (; next < urls.size(); ++next) {
    const auto &url = urls[next];
    if (url.empty()) continue;
    if (url.size() >= 5 && upperAscii(url.substr(0, 5)) == "DATA:") {
      if (auto text = decodeDataUrl(url); text && accept(std::move(*text)))
        return SourceState::Ready;
      continue;
    }
    if (!opts.resolver) continue;
    const auto resource = opts.resolver(url, AssetKind::Shader);
    if (resource.pending()) return SourceState::Pending;
    if (resource.ready() && accept({resource.bytes.begin(), resource.bytes.end()}))
      return SourceState::Ready;
  }
  return SourceState::Failed;
}

inline X3DFieldValue fieldValueOf(X3DFieldType type, const std::any &v) {
  X3DFieldValue out;
  out.type = type;
  if (!v.has_value()) return out;
  using T = X3DFieldType;
  auto as = [&](auto tag) -> const decltype(tag) * {
    return std::any_cast<decltype(tag)>(&v);
  };
  switch (type) {
    case T::SFFloat: if (auto *p = as(SFFloat{})) out.value = *p; break;
    case T::SFDouble: if (auto *p = as(SFDouble{})) out.value = static_cast<float>(*p); break;
    case T::SFTime: if (auto *p = as(SFTime{})) out.value = static_cast<float>(*p); break;
    case T::SFInt32: if (auto *p = as(SFInt32{})) out.value = *p; break;
    case T::SFBool: if (auto *p = as(SFBool{})) out.value = *p; break;
    case T::SFColor: if (auto *p = as(SFColor{})) out.value = *p; break;
    case T::SFColorRGBA: if (auto *p = as(SFColorRGBA{})) out.value = *p; break;
    case T::SFVec2f: if (auto *p = as(SFVec2f{})) out.value = *p; break;
    case T::SFVec3f: if (auto *p = as(SFVec3f{})) out.value = *p; break;
    case T::SFVec4f: if (auto *p = as(SFVec4f{})) out.value = *p; break;
    case T::SFVec2d:
      if (auto *p = as(SFVec2d{}))
        out.value = SFVec2f{static_cast<float>(p->x), static_cast<float>(p->y)};
      break;
    case T::SFVec3d:
      if (auto *p = as(SFVec3d{}))
        out.value = SFVec3f{static_cast<float>(p->x), static_cast<float>(p->y),
                            static_cast<float>(p->z)};
      break;
    case T::SFVec4d:
      if (auto *p = as(SFVec4d{}))
        out.value = SFVec4f{static_cast<float>(p->x), static_cast<float>(p->y),
                            static_cast<float>(p->z), static_cast<float>(p->w)};
      break;
    case T::SFQuaternion:
      if (auto *p = as(SFQuaternion{}))
        out.value = SFVec4f{static_cast<float>(p->x), static_cast<float>(p->y),
                            static_cast<float>(p->z), static_cast<float>(p->w)};
      break;
    case T::SFRotation:
      if (auto *p = as(SFRotation{})) out.value = SFVec4f{p->x, p->y, p->z, p->angle};
      break;
    case T::SFMatrix3f: if (auto *p = as(SFMatrix3f{})) out.value = *p; break;
    case T::SFMatrix4f: if (auto *p = as(SFMatrix4f{})) out.value = *p; break;
    case T::SFMatrix3d:
      if (auto *p = as(SFMatrix3d{})) {
        SFMatrix3f m{};
        for (int r = 0; r < 3; ++r)
          for (int c = 0; c < 3; ++c) m.matrix[r][c] = static_cast<float>(p->matrix[r][c]);
        out.value = m;
      }
      break;
    case T::SFMatrix4d:
      if (auto *p = as(SFMatrix4d{})) {
        SFMatrix4f m{};
        for (int r = 0; r < 4; ++r)
          for (int c = 0; c < 4; ++c) m.matrix[r][c] = static_cast<float>(p->matrix[r][c]);
        out.value = m;
      }
      break;
    case T::SFString: if (auto *p = as(SFString{})) out.value = *p; break;
    default: break; // SFNode, SFImage and MF types: no descriptor channel.
  }
  return out;
}

// An SFImage as the GLSL binding's int[] (ISO/IEC 19775-1 Annex I, Table
// I.3): width, height, component count, then one int per pixel holding its
// components most significant first (0xRRGGBB for three components), as the
// X3D encodings write SFImage pixels.
inline void appendImageInts(const SFImage &image, std::vector<X3DFieldValue> &out) {
  const auto push = [&out](int v) { out.push_back(X3DFieldValue{X3DFieldType::SFInt32, v}); };
  const int comps = image.numComponents;
  push(image.width);
  push(image.height);
  push(comps);
  if (comps < 1 || comps > 4 || image.width <= 0 || image.height <= 0) return;
  const std::size_t pixels = static_cast<std::size_t>(image.width) *
                             static_cast<std::size_t>(image.height);
  if (image.data.size() / static_cast<std::size_t>(comps) < pixels) return;
  out.reserve(out.size() + pixels);
  for (std::size_t i = 0; i < pixels; ++i) {
    std::uint32_t packed = 0;
    for (int c = 0; c < comps; ++c)
      packed = packed << 8 | image.data[i * static_cast<std::size_t>(comps) + c];
    push(static_cast<int>(packed));
  }
}

// The elements of a field with a GLSL array form: an MF field's values, each
// as fieldValueOf reads the matching SF type, or an SFImage/MFImage as int[]
// (MFImage images one after another). Other types give none.
inline std::vector<X3DFieldValue> elementsOf(X3DFieldType type, const std::any &v) {
  std::vector<X3DFieldValue> out;
  using T = X3DFieldType;
  if (type == T::SFImage) {
    if (auto *p = std::any_cast<SFImage>(&v)) appendImageInts(*p, out);
    return out;
  }
  if (type == T::MFImage) {
    if (auto *p = std::any_cast<MFImage>(&v))
      for (const SFImage &image : *p) appendImageInts(image, out);
    return out;
  }
  auto each = [&](auto tag, T sfType) {
    using MF = decltype(tag);
    if (auto *p = std::any_cast<MF>(&v))
      for (const auto &e : *p)
        out.push_back(fieldValueOf(sfType, std::any(typename MF::value_type(e))));
  };
  switch (type) {
    case T::MFFloat: each(MFFloat{}, T::SFFloat); break;
    case T::MFDouble: each(MFDouble{}, T::SFDouble); break;
    case T::MFTime: each(MFTime{}, T::SFTime); break;
    case T::MFInt32: each(MFInt32{}, T::SFInt32); break;
    case T::MFBool: each(MFBool{}, T::SFBool); break;
    case T::MFColor: each(MFColor{}, T::SFColor); break;
    case T::MFColorRGBA: each(MFColorRGBA{}, T::SFColorRGBA); break;
    case T::MFVec2f: each(MFVec2f{}, T::SFVec2f); break;
    case T::MFVec3f: each(MFVec3f{}, T::SFVec3f); break;
    case T::MFVec4f: each(MFVec4f{}, T::SFVec4f); break;
    case T::MFVec2d: each(MFVec2d{}, T::SFVec2d); break;
    case T::MFVec3d: each(MFVec3d{}, T::SFVec3d); break;
    case T::MFVec4d: each(MFVec4d{}, T::SFVec4d); break;
    case T::MFQuaternion: each(MFQuaternion{}, T::SFQuaternion); break;
    case T::MFRotation: each(MFRotation{}, T::SFRotation); break;
    case T::MFMatrix3f: each(MFMatrix3f{}, T::SFMatrix3f); break;
    case T::MFMatrix4f: each(MFMatrix4f{}, T::SFMatrix4f); break;
    case T::MFMatrix3d: each(MFMatrix3d{}, T::SFMatrix3d); break;
    case T::MFMatrix4d: each(MFMatrix4d{}, T::SFMatrix4d); break;
    default: break;
  }
  return out;
}

// The X3DTextureNodes of an SFNode/MFNode field as TextureRefs (unresolved).
inline std::vector<TextureRef> texturesOf(X3DFieldType type, const std::any &v) {
  std::vector<TextureRef> out;
  auto add = [&](const std::shared_ptr<X3DNode> &n) {
    if (dynamic_cast<const x3d::nodes::X3DTextureNode *>(n.get()))
      out.push_back(matsys::refOf(n, TextureRef::Slot::BaseColor));
  };
  if (type == X3DFieldType::SFNode) {
    if (auto *p = std::any_cast<SFNode>(&v)) add(*p);
  } else if (type == X3DFieldType::MFNode) {
    if (auto *p = std::any_cast<MFNode>(&v))
      for (const auto &n : *p) add(n);
  }
  return out;
}

inline void appendFields(const X3DNode &node, const DynamicFieldStore *store,
                         std::vector<ShaderFieldBinding> &out) {
  if (!store) return;
  for (const FieldInfo &f : store->authorFields(node)) {
    ShaderFieldBinding b;
    b.name = f.x3dName;
    b.type = f.type;
    b.access = f.access;
    const std::any v = store->getValue(node, f.x3dName);
    b.value = fieldValueOf(f.type, v);
    b.elements = elementsOf(f.type, v);
    b.textures = texturesOf(f.type, v);
    out.push_back(std::move(b));
  }
}

/// Assemble + validate one supported candidate.
inline void evaluate(const X3DNode &shader, const DynamicFieldStore *store,
                     const ShaderOptions &opts, ShaderCandidate &cand,
                     ShaderProgramDesc &desc) {
  desc.language = "GLSL";
  auto addStage = [&](const auto &part) -> bool {
    if (!hasStageSource(part)) return true;
    const auto stage = stageOf(part.getType());
    if (!stage) {
      cand.error = "unknown part type '" + part.getType() + "'";
      return false;
    }
    ShaderStageDesc s;
    s.stage = *stage;
    std::size_t next = 0;
    switch (resolveStageSource(part, part.getSourceCode(), opts, s, next, cand.error)) {
      case SourceState::Ready: break;
      case SourceState::Pending:
        cand.pending = true;
        cand.error = "part source still loading";
        return false;
      case SourceState::Failed:
        if (cand.error.empty()) cand.error = "part source unavailable";
        return false;
    }
    desc.stages.push_back(std::move(s));
    return true;
  };

  if (auto *cs = dynamic_cast<const x3d::nodes::ComposedShader *>(&shader)) {
    for (const auto &p : cs->getParts()) {
      auto *part = dynamic_cast<const x3d::nodes::ShaderPart *>(p.get());
      if (!part) continue;
      if (!addStage(*part)) return;
    }
    appendFields(shader, store, desc.fields);
  } else if (auto *ps = dynamic_cast<const x3d::nodes::ProgramShader *>(&shader)) {
    for (const auto &p : ps->getPrograms()) {
      auto *prog = dynamic_cast<const x3d::nodes::ShaderProgram *>(p.get());
      if (!prog || !hasStageSource(*prog)) continue;
      if (!addStage(*prog)) return;
      appendFields(*prog, store, desc.fields);
    }
  }
  if (desc.stages.empty()) {
    cand.error = "no parts";
    return;
  }
  const ShaderValidation v =
      opts.validator ? opts.validator(desc) : structuralShaderValidation(desc);
  cand.valid = v.valid;
  cand.error = v.error;
}

} // namespace shader_detail

/// True for the languages this SDK assembles (GLSL).
inline bool isSupportedShaderLanguage(const std::string &language) {
  return shader_detail::upperAscii(language) == "GLSL";
}

/// §31.2.2.3: the first supported, valid shader in `appearance.shaders`.
using ComposedShaderSelection = std::function<bool(const x3d::nodes::ComposedShader &,
                                                    ShaderCandidate &, ShaderProgramDesc &)>;

inline ShaderSelection selectShader(const X3DNode *appearance,
                                    const DynamicFieldStore *authorFields,
                                    const ShaderOptions &opts,
                                    const ComposedShaderSelection &composedSelection = {}) {
  ShaderSelection sel;
  auto *app = dynamic_cast<const x3d::nodes::Appearance *>(appearance);
  if (!app) return sel;
  for (const auto &s : app->getShaders()) {
    auto *shader = dynamic_cast<const x3d::nodes::X3DShaderNode *>(s.get());
    if (!shader) continue;
    ShaderCandidate cand;
    cand.node = s.get();
    cand.languageSupported = isSupportedShaderLanguage(shader->getLanguage());
    cand.supported = cand.languageSupported &&
                     (dynamic_cast<const x3d::nodes::ComposedShader *>(shader) ||
                      dynamic_cast<const x3d::nodes::ProgramShader *>(shader));
    if (!cand.supported) {
      sel.candidates.push_back(std::move(cand));
      continue;
    }
    ShaderProgramDesc desc;
    const auto *composed = dynamic_cast<const x3d::nodes::ComposedShader *>(shader);
    bool chosen;
    if (composed && composedSelection) {
      chosen = composedSelection(*composed, cand, desc);
    } else {
      shader_detail::evaluate(*s, authorFields, opts, cand, desc);
      chosen = cand.valid;
    }
    sel.candidates.push_back(cand);
    if (chosen) {
      sel.selected = s.get();
      sel.program = std::move(desc);
      break;
    }
  }
  return sel;
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_SHADER_EXTRACT_HPP
