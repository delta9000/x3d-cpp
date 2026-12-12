#include "detail/RendererDetail.hpp"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <type_traits>
#include <variant>

namespace poc::detail {

int gMaxStages = 8;
bool gAmbientShininessUnits = true;
int gMaxCubes = 4;

// Reads a shader source. A line `#include "name"` is replaced by the file
// `name` beside it (one level; the PoC shares multitexture.glsl this way).
// Below eight stages, POC_MAX_STAGES is defined after the #version line.
std::string readTextFile(const std::string &path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    std::fprintf(stderr, "[poc] cannot open %s\n", path.c_str());
    return {};
  }
  const std::string dir = path.substr(0, path.find_last_of('/') + 1);
  std::ostringstream ss;
  for (std::string line; std::getline(in, line);) {
    if (line.compare(0, 8, "#version") == 0 && gMaxStages != 8) {
      ss << line << "\n#define POC_MAX_STAGES " << gMaxStages << '\n';
      continue;
    }
    const std::string directive = "#include \"";
    if (line.compare(0, directive.size(), directive) == 0 && line.back() == '"') {
      std::ifstream part(dir + line.substr(directive.size(),
                                           line.size() - directive.size() - 1),
                         std::ios::binary);
      if (!part) std::fprintf(stderr, "[poc] cannot open include in %s\n", path.c_str());
      ss << part.rdbuf() << '\n';
      continue;
    }
    ss << line << '\n';
  }
  return ss.str();
}

GLuint compileShader(GLenum stage, const std::string &src, const char *label,
                     std::string *error) {
  GLuint sh = glCreateShader(stage);
  const char *c = src.c_str();
  glShaderSource(sh, 1, &c, nullptr);
  glCompileShader(sh);
  GLint ok = GL_FALSE;
  glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[2048] = {};
    glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
    if (error) *error = log;
    else std::fprintf(stderr, "[poc] %s compile failed:\n%s\n", label, log);
    glDeleteShader(sh);
    return 0;
  }
  return sh;
}

namespace {

// GL stage of an author shader part.
GLenum glStageOf(x3d::runtime::extract::ShaderStageDesc::Stage stage) {
  using S = x3d::runtime::extract::ShaderStageDesc::Stage;
  switch (stage) {
    case S::Vertex: return GL_VERTEX_SHADER;
    case S::Fragment: return GL_FRAGMENT_SHADER;
    case S::Geometry: return GL_GEOMETRY_SHADER;
    case S::TessControl: return GL_TESS_CONTROL_SHADER;
    case S::TessEval: return GL_TESS_EVALUATION_SHADER;
  }
  return 0;
}

} // namespace

// Whether a program has a tessellation evaluation stage, so its draws submit
// patches (GL_PATCHES) instead of triangles, lines or points.
bool hasTessellation(const x3d::runtime::extract::ShaderProgramDesc &p) {
  for (const auto &stage : p.stages)
    if (stage.stage == x3d::runtime::extract::ShaderStageDesc::Stage::TessEval) return true;
  return false;
}

// Compile and link every stage of an author program (VERTEX, FRAGMENT and,
// when present, GEOMETRY, TESS_CONTROL and TESS_EVALUATION). Tessellation
// needs GL 4.0 or ARB_tessellation_shader; without it, a program with those
// stages fails here, so selection moves on to the next shader. Returns 0 with
// `error` set on failure.
GLuint linkAuthorProgram(const x3d::runtime::extract::ShaderProgramDesc &p, std::string &error) {
  std::vector<GLuint> shaders;
  auto cleanup = [&] {
    for (GLuint sh : shaders) glDeleteShader(sh);
  };
  for (const auto &stage : p.stages) {
    const GLenum type = glStageOf(stage.stage);
    if (!type) {
      error = "unsupported shader stage";
      cleanup();
      return 0;
    }
    if ((type == GL_TESS_CONTROL_SHADER || type == GL_TESS_EVALUATION_SHADER) &&
        !GLAD_GL_ARB_tessellation_shader) {
      error = "tessellation stages need OpenGL 4.0 or ARB_tessellation_shader";
      cleanup();
      return 0;
    }
    const GLuint sh = compileShader(type, stage.source, "author", &error);
    if (!sh) {
      cleanup();
      return 0;
    }
    shaders.push_back(sh);
  }
  GLuint prog = glCreateProgram();
  for (GLuint sh : shaders) glAttachShader(prog, sh);
  glLinkProgram(prog);
  cleanup();
  GLint ok = GL_FALSE;
  glGetProgramiv(prog, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[2048] = {};
    glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
    error = log;
    glDeleteProgram(prog);
    return 0;
  }
  return prog;
}

// §31.3.2 isValid for this host: every stage compiles and the program links in
// the current GL context. Results are cached by source so selection (extractor
// and ShaderSystem) compiles each distinct program once. Before the context
// exists (the --headless probe) only the structural check runs.
x3d::runtime::extract::ShaderValidator makeGlShaderValidator(std::shared_ptr<bool> glReady) {
  namespace ex = x3d::runtime::extract;
  auto cache = std::make_shared<std::unordered_map<std::string, ex::ShaderValidation>>();
  return [glReady = std::move(glReady), cache](
             const ex::ShaderProgramDesc &p) -> ex::ShaderValidation {
    ex::ShaderValidation v = ex::structuralShaderValidation(p);
    if (!v.valid || !*glReady) return v;
    std::string key;
    for (const auto &stage : p.stages)
      key += std::to_string(static_cast<int>(stage.stage)) + ':' + stage.source + "\n---\n";
    if (auto it = cache->find(key); it != cache->end()) return it->second;
    std::string error;
    if (const GLuint prog = linkAuthorProgram(p, error)) {
      glDeleteProgram(prog);
      v = {true, {}};
    } else {
      v = {false, error.empty() ? "author program failed to link" : error};
      std::fprintf(stderr, "[poc] author shader invalid: %s\n", v.error.c_str());
    }
    (*cache)[key] = v;
    return v;
  };
}

x3d::runtime::extract::ShaderValidation compileAuthorStage(
    const x3d::runtime::extract::ShaderStageDesc &stage) {
  const GLenum type = glStageOf(stage.stage);
  if (!type) return {false, "unsupported shader stage"};
  if ((type == GL_TESS_CONTROL_SHADER || type == GL_TESS_EVALUATION_SHADER) &&
      !GLAD_GL_ARB_tessellation_shader)
    return {false, "tessellation stages need OpenGL 4.0 or ARB_tessellation_shader"};
  std::string error;
  if (const GLuint shader = compileShader(type, stage.source, "author", &error)) {
    glDeleteShader(shader);
    return {true, {}};
  }
  return {false, std::move(error)};
}

GLuint linkProgram(GLuint vs, GLuint fs) {
  GLuint p = glCreateProgram();
  glAttachShader(p, vs);
  glAttachShader(p, fs);
  glLinkProgram(p);
  GLint ok = GL_FALSE;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[2048];
    glGetProgramInfoLog(p, sizeof(log), nullptr, log);
    std::fprintf(stderr, "[poc] program link failed:\n%s\n", log);
    glDeleteProgram(p);
    return 0;
  }
  return p;
}

using namespace x3d::core;

// §31 MF author fields as a uniform array: the elements share
// one type, flattened in the element order the SF uploads use.
void uploadAuthorArray(GLint loc, const std::vector<ex::X3DFieldValue> &elements) {
  std::vector<float> f;
  std::vector<GLint> i;
  for (const auto &e : elements)
    std::visit([&](const auto &x) {
      using T = std::decay_t<decltype(x)>;
      if constexpr (std::is_same_v<T, float>) f.push_back(x);
      else if constexpr (std::is_same_v<T, int>) i.push_back(x);
      else if constexpr (std::is_same_v<T, bool>) i.push_back(x ? 1 : 0);
      else if constexpr (std::is_same_v<T, SFColor>) f.insert(f.end(), {x.r, x.g, x.b});
      else if constexpr (std::is_same_v<T, SFColorRGBA>) f.insert(f.end(), {x.r, x.g, x.b, x.a});
      else if constexpr (std::is_same_v<T, SFVec2f>) f.insert(f.end(), {x.x, x.y});
      else if constexpr (std::is_same_v<T, SFVec3f>) f.insert(f.end(), {x.x, x.y, x.z});
      else if constexpr (std::is_same_v<T, SFVec4f>) f.insert(f.end(), {x.x, x.y, x.z, x.w});
      else if constexpr (std::is_same_v<T, SFMatrix3f> || std::is_same_v<T, SFMatrix4f>)
        f.insert(f.end(), &x.matrix[0][0], &x.matrix[0][0] + sizeof(x.matrix) / sizeof(float));
    }, e.value);
  const auto n = static_cast<GLsizei>(elements.size());
  if (!i.empty()) { glUniform1iv(loc, n, i.data()); return; }
  if (f.empty()) return;
  const auto &first = elements.front().value;
  auto is = [&](auto tag) { return std::holds_alternative<decltype(tag)>(first); };
  if (is(float{})) glUniform1fv(loc, n, f.data());
  else if (is(SFVec2f{})) glUniform2fv(loc, n, f.data());
  else if (is(SFColor{}) || is(SFVec3f{})) glUniform3fv(loc, n, f.data());
  else if (is(SFColorRGBA{}) || is(SFVec4f{})) glUniform4fv(loc, n, f.data());
  // SFMatrix fields are stored row-major (matrix[row][col]); GL expects columns.
  else if (is(SFMatrix3f{})) glUniformMatrix3fv(loc, n, GL_TRUE, f.data());
  else if (is(SFMatrix4f{})) glUniformMatrix4fv(loc, n, GL_TRUE, f.data());
}

} // namespace poc::detail
