// Translate arbitrary GLSL (ShaderTranslate.hpp). The first byte selects a
// vertex stage, a fragment stage, or both, split at the first NUL. Refused text
// is expected. The interface of accepted text must stay within the limits that
// hosts rely on.

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>

#include "ShaderTranslate.hpp"

namespace {

namespace ex = x3d::runtime::extract;

void require(bool condition) {
  if (!condition) std::abort();
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  if (size == 0) return 0;
  std::string text(reinterpret_cast<const char *>(data + 1), size - 1);
  ex::ShaderProgramDesc program;
  const auto add = [&](ex::ShaderStageDesc::Stage stage, std::string source) {
    program.stages.emplace_back();
    program.stages.back().stage = stage;
    program.stages.back().source = std::move(source);
  };
  using Stage = ex::ShaderStageDesc::Stage;
  if (const auto split = text.find('\0'); data[0] % 3 == 2 && split != std::string::npos) {
    add(Stage::Vertex, text.substr(0, split));
    add(Stage::Fragment, text.substr(split + 1));
  } else {
    add(data[0] % 3 == 0 ? Stage::Vertex : Stage::Fragment, std::move(text));
  }

  const auto out = ex::translateShader(program);
  if (!out.error.empty()) return 0;
  require(out.uniformBytes <= ex::kMaxShaderUniformBytes);
  require(out.textures.size() <= ex::kMaxShaderTextures);
  for (const auto &u : out.uniforms) require(u.offset < out.uniformBytes);
  for (const auto &a : out.attributes) require(a.location + a.columns <= ex::kMaxShaderAttributes);
  return 0;
}
