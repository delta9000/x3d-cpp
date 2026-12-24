// ShaderExtract.hpp — §31 programmable-shader selection and program assembly.
// Selection is I/O-free. The host resolves external sources.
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
//     narrow to float. Array elements and texture references are carried
//     separately on ShaderFieldBinding.
#ifndef X3D_RUNTIME_EXTRACT_SHADER_EXTRACT_HPP
#define X3D_RUNTIME_EXTRACT_SHADER_EXTRACT_HPP

#include "CoreTypes.hpp"
#include "RenderItem.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace x3d::nodes {
class ComposedShader;
class X3DUrlObject;
}

namespace x3d::runtime { class DynamicFieldStore; }

namespace x3d::runtime::extract {

struct ShaderOptions;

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

std::string upperAscii(std::string s);

std::optional<ShaderStageDesc::Stage> stageOf(const std::string &type);

std::optional<std::string> decodeBase64(const std::string &in);

/// RFC 2397 `data:[<mediatype>][;base64],<data>`. Nullopt when malformed.
std::optional<std::string> decodeDataUrl(const std::string &url);

enum class SourceState { Ready, Pending, Failed };

template <class StageNode> bool hasStageSource(const StageNode &part) {
  return !part.getSourceCode().empty() || !part.getUrl().empty();
}

/// Read and, when a stage compiler is supplied, compile candidates in URL
/// order. A pending candidate keeps the cursor so the next tick resumes there.
SourceState resolveStageSource(const x3d::nodes::X3DUrlObject &part, const SFString &inlineSource,
                               const ShaderOptions &opts, ShaderStageDesc &stage,
                               std::size_t &next, std::string &error);

void appendFields(const X3DNode &node, const DynamicFieldStore *store,
                  std::vector<ShaderFieldBinding> &out);

} // namespace shader_detail

/// True for the languages this SDK assembles (GLSL).
bool isSupportedShaderLanguage(const std::string &language);

using ComposedShaderSelection = std::function<bool(const x3d::nodes::ComposedShader &,
                                                    ShaderCandidate &, ShaderProgramDesc &)>;

/// §31.2.2.3: the first supported, valid shader in `appearance.shaders`.
/// `refreshOf` gives the refresh a ProgramShader part is fetched for (RefreshScope).
ShaderSelection selectShader(const X3DNode *appearance,
                             const DynamicFieldStore *authorFields,
                             const ShaderOptions &opts,
                             const ComposedShaderSelection &composedSelection = {},
                             const std::function<std::uint64_t(const X3DNode &)> &refreshOf = {});

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_SHADER_EXTRACT_HPP
