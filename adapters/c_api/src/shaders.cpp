#include "c_api_internal.hpp"

#include <iterator>
#include <type_traits>
#include <variant>

using namespace x3d::c_api;

namespace {

// The GLSL uniform form of a shader field (Annex I Table I.3), as the
// x3d_shader_field_data comment lists it; 0 for a type without one.
x3d_field_type uniformTag(x3d::core::X3DFieldType type) {
  using T = x3d::core::X3DFieldType;
  switch (type) {
  case T::SFFloat: case T::SFDouble: case T::SFTime: return X3D_SFFLOAT;
  case T::MFFloat: case T::MFDouble: case T::MFTime: return X3D_MFFLOAT;
  case T::SFInt32: return X3D_SFINT32;
  case T::MFInt32: case T::SFImage: case T::MFImage: return X3D_MFINT32;
  case T::SFBool: return X3D_SFBOOL;
  case T::MFBool: return X3D_MFBOOL;
  case T::SFString: return X3D_SFSTRING;
  case T::SFVec2f: case T::SFVec2d: return X3D_SFVEC2F;
  case T::MFVec2f: case T::MFVec2d: return X3D_MFVEC2F;
  case T::SFVec3f: case T::SFVec3d: return X3D_SFVEC3F;
  case T::MFVec3f: case T::MFVec3d: return X3D_MFVEC3F;
  case T::SFVec4f: case T::SFVec4d: case T::SFRotation: case T::SFQuaternion: return X3D_SFVEC4F;
  case T::MFVec4f: case T::MFVec4d: case T::MFRotation: case T::MFQuaternion: return X3D_MFVEC4F;
  case T::SFColor: return X3D_SFCOLOR;
  case T::MFColor: return X3D_MFCOLOR;
  case T::SFColorRGBA: return X3D_SFCOLORRGBA;
  case T::MFColorRGBA: return X3D_MFCOLORRGBA;
  case T::SFMatrix3f: case T::SFMatrix3d: return X3D_SFMATRIX3F;
  case T::MFMatrix3f: case T::MFMatrix3d: return X3D_MFMATRIX3F;
  case T::SFMatrix4f: case T::SFMatrix4d: return X3D_SFMATRIX4F;
  case T::MFMatrix4f: case T::MFMatrix4d: return X3D_MFMATRIX4F;
  default: return 0;
  }
}

x3d_field_value uniformValue(const runtime::extract::ShaderFieldBinding &binding) {
  using runtime::extract::X3DFieldValue;
  const auto none = [] { return x3d_field_value{0, 0, std::vector<uint8_t>{}}; };
  const x3d_field_type tag = uniformTag(binding.type);
  if (!tag) return none();
  const bool multi = tag % 2 == 0; // MF tags are even
  if (!multi && std::holds_alternative<std::monostate>(binding.value.value)) return none();
  const std::vector<X3DFieldValue> single = multi ? std::vector<X3DFieldValue>{}
                                                  : std::vector<X3DFieldValue>{binding.value};
  const auto &values = multi ? binding.elements : single;
  const auto collect = [&]<class Wire, class Native>(auto &&wire) {
    std::vector<Wire> out;
    std::size_t count = 0;
    for (const auto &v : values)
      if (const auto *p = std::get_if<Native>(&v.value)) {
        out.push_back(wire(*p));
        ++count;
      }
    return x3d_field_value{tag, count, std::move(out)};
  };
  switch (tag) {
  case X3D_SFBOOL: case X3D_MFBOOL:
    return collect.template operator()<uint8_t, bool>([](bool b) { return uint8_t(b); });
  case X3D_SFINT32: case X3D_MFINT32:
    return collect.template operator()<int32_t, int>([](int i) { return int32_t(i); });
  case X3D_SFSTRING: {
    std::vector<std::string> text;
    for (const auto &v : values)
      if (const auto *p = std::get_if<std::string>(&v.value)) text.push_back(*p);
    if (text.empty()) return none();
    return x3d_field_value{tag, 1, x3d_field_value::Strings(std::move(text))};
  }
  default: break;
  }
  std::vector<float> out;
  std::size_t count = 0;
  for (const auto &v : values) {
    const std::size_t before = out.size();
    std::visit([&](const auto &x) {
      using V = std::decay_t<decltype(x)>;
      using namespace x3d::core;
      if constexpr (std::is_same_v<V, float>) out.push_back(x);
      else if constexpr (std::is_same_v<V, SFColor>) out.insert(out.end(), {x.r, x.g, x.b});
      else if constexpr (std::is_same_v<V, SFColorRGBA>) out.insert(out.end(), {x.r, x.g, x.b, x.a});
      else if constexpr (std::is_same_v<V, SFVec2f>) out.insert(out.end(), {x.x, x.y});
      else if constexpr (std::is_same_v<V, SFVec3f>) out.insert(out.end(), {x.x, x.y, x.z});
      else if constexpr (std::is_same_v<V, SFVec4f>) out.insert(out.end(), {x.x, x.y, x.z, x.w});
      else if constexpr (std::is_same_v<V, SFMatrix3f> || std::is_same_v<V, SFMatrix4f>)
        for (const auto &row : x.matrix) out.insert(out.end(), std::begin(row), std::end(row));
    }, v.value);
    if (out.size() != before) ++count;
  }
  if (!multi && count != 1) return none();
  return x3d_field_value{tag, count, std::move(out)};
}

} // namespace

namespace x3d::c_api {

std::unique_ptr<x3d_shader> copyShader(const runtime::extract::ShaderProgramDesc &desc) {
  auto shader = std::make_unique<x3d_shader>();
  shader->desc = desc;
  shader->fields.reserve(desc.fields.size());
  for (const auto &binding : desc.fields) {
    x3d_shader::Field field{uniformValue(binding), {}};
    for (const auto &ref : binding.textures) field.textures.push_back(copyTexture(ref));
    shader->fields.push_back(std::move(field));
  }
  return shader;
}

// x3d_shader_stage numbers the SDK stages in order, from 1.
static_assert(int(runtime::extract::ShaderStageDesc::Stage::TessEval) + 1 ==
              X3D_SHADER_TESS_EVALUATION);

x3d_shader_stage_data shaderStageView(const runtime::extract::ShaderStageDesc &stage) {
  return {static_cast<x3d_shader_stage>(stage.stage) + 1,
          {stage.source.data(), stage.source.size()}, stage.entryPoint.c_str()};
}

} // namespace x3d::c_api

extern "C" {

x3d_status x3d_session_item_shader(const x3d_session *pointer, uint32_t id, x3d_shader **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    require(item.shaderProgram.has_value(), X3D_ERR_NOT_FOUND, "render item has no shader program");
    result = copyShader(*item.shaderProgram).release();
  });
}

x3d_status x3d_shader_view(const x3d_shader *pointer, x3d_shader_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &shader = required(pointer);
    result.language = shader.desc.language.c_str();
    result.stage_count = shader.desc.stages.size();
    result.field_count = shader.fields.size();
  });
}

x3d_status x3d_shader_stage_get(const x3d_shader *pointer, size_t index,
                                x3d_shader_stage_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &shader = required(pointer);
    require(index < shader.desc.stages.size(), X3D_ERR_NOT_FOUND, "no such shader stage");
    result = shaderStageView(shader.desc.stages[index]);
  });
}

x3d_status x3d_shader_field(const x3d_shader *pointer, size_t index, x3d_shader_field_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &shader = required(pointer);
    require(index < shader.fields.size(), X3D_ERR_NOT_FOUND, "no such shader field");
    const auto &binding = shader.desc.fields[index];
    const auto &field = shader.fields[index];
    result.name = binding.name.c_str();
    result.type = x3d::c_api::typeTag(binding.type);
    result.access = accessOf(binding.access);
    result.value = field.value.view();
    result.texture_count = field.textures.size();
  });
}

x3d_status x3d_shader_field_texture(const x3d_shader *pointer, size_t field, size_t texture,
                                    x3d_texture_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &shader = required(pointer);
    require(field < shader.fields.size(), X3D_ERR_NOT_FOUND, "no such shader field");
    const auto &textures = shader.fields[field].textures;
    require(texture < textures.size(), X3D_ERR_NOT_FOUND, "no such texture");
    result = textureView(textures[texture]);
  });
}

x3d_status x3d_shader_field_texture_stage(const x3d_shader *pointer, size_t field,
                                          size_t texture, size_t stage, x3d_texture_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &shader = required(pointer);
    require(field < shader.fields.size(), X3D_ERR_NOT_FOUND, "no such shader field");
    const auto &textures = shader.fields[field].textures;
    require(texture < textures.size(), X3D_ERR_NOT_FOUND, "no such texture");
    const auto &stages = textures[texture].stages;
    require(stage < stages.size(), X3D_ERR_NOT_FOUND, "no such texture stage");
    result = textureView(stages[stage]);
  });
}

void x3d_shader_free(x3d_shader *shader) { delete shader; }

} // extern "C"
