// ShaderExtract.hpp — §31 programmable-shader selection and program assembly.
// namespace x3d::runtime::extract. IO-free.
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

#include "RenderItem.hpp"
#include "ShaderOptions.hpp"

#include <any>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::nodes {
class ComposedShader;
class X3DUrlObject;
}
namespace x3d::runtime { class DynamicFieldStore; }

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

std::optional<ShaderStageDesc::Stage> stageOf(const std::string &type);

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
SourceState resolveStageSource(const x3d::nodes::X3DUrlObject &part, const SFString &inlineSource,
                               const ShaderOptions &opts, ShaderStageDesc &stage,
                               std::size_t &next, std::string &error);

X3DFieldValue fieldValueOf(X3DFieldType type, const std::any &v);

// An SFImage as the GLSL binding's int[] (ISO/IEC 19775-1 Annex I, Table
// I.3): width, height, component count, then one int per pixel holding its
// components most significant first (0xRRGGBB for three components), as the
// X3D encodings write SFImage pixels.
void appendImageInts(const SFImage &image, std::vector<X3DFieldValue> &out);

// The elements of a field with a GLSL array form: an MF field's values, each
// as fieldValueOf reads the matching SF type, or an SFImage/MFImage as int[]
// (MFImage images one after another). Other types give none.
std::vector<X3DFieldValue> elementsOf(X3DFieldType type, const std::any &v);

// The X3DTextureNodes of an SFNode/MFNode field as TextureRefs (unresolved).
std::vector<TextureRef> texturesOf(X3DFieldType type, const std::any &v);

void appendFields(const X3DNode &node, const DynamicFieldStore *store,
                  std::vector<ShaderFieldBinding> &out);

/// Assemble + validate one supported candidate.
void evaluate(const X3DNode &shader, const DynamicFieldStore *store,
              const ShaderOptions &opts, ShaderCandidate &cand,
              ShaderProgramDesc &desc);

} // namespace shader_detail

/// True for the languages this SDK assembles (GLSL).
bool isSupportedShaderLanguage(const std::string &language);

/// §31.2.2.3: the first supported, valid shader in `appearance.shaders`.
using ComposedShaderSelection = std::function<bool(const x3d::nodes::ComposedShader &,
                                                    ShaderCandidate &, ShaderProgramDesc &)>;

ShaderSelection selectShader(const X3DNode *appearance,
                             const DynamicFieldStore *authorFields,
                             const ShaderOptions &opts,
                             const ComposedShaderSelection &composedSelection = {});

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_SHADER_EXTRACT_HPP
