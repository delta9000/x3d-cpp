#include "c_api_internal.hpp"

#include "ShaderUniformData.hpp"

#include <iterator>
#include <type_traits>
#include <variant>

using namespace x3d::c_api;

namespace {

// A shader field's wire tag: that of its GLSL uniform form, 0 without one.
x3d_field_type uniformTag(x3d::core::X3DFieldType type) {
  const auto uniform = runtime::extract::uniformFieldType(type);
  return uniform ? typeTag(*uniform) : 0;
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

std::unique_ptr<x3d_shader_translation> translated(const runtime::extract::ShaderProgramDesc &program,
                                                   const runtime::extract::MaterialDesc *material) {
  auto result = std::make_unique<x3d_shader_translation>();
  result->text = runtime::extract::translateShader(program);
  if (!result->text.error.empty()) throw OwnedError{X3D_ERR_UNSUPPORTED, result->text.error};
  for (const auto &texture : result->text.textures) {
    const auto *ref = runtime::extract::shaderTexture(texture, program, material);
    result->textures.push_back(ref ? std::optional(copyTexture(*ref)) : std::nullopt);
  }
  return result;
}

} // namespace

namespace x3d::c_api {

runtime::extract::ShaderValidation shaderVerdict(uint8_t verdict, const char *error) {
  if (verdict == X3D_SHADER_CHECK_PENDING) return {false, {}, true};
  if (verdict != X3D_SHADER_CHECK_INVALID) return {true, {}};
  return {false, error ? error : "rejected by the host"};
}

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
              X3D_SHADER_STAGE_TESS_EVALUATION);

x3d_shader_stage_data shaderStageView(const runtime::extract::ShaderStageDesc &stage) {
  return {static_cast<x3d_shader_stage>(stage.stage) + 1,
          {stage.source.data(), stage.source.size()}, stage.entryPoint.c_str()};
}

} // namespace x3d::c_api

extern "C" {

x3d_status x3d_session_item_shader(const x3d_session *pointer, uint32_t id, x3d_shader **out) {
  return boundary([&]() -> x3d_status {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    if (!item.shaderProgram) return fail(X3D_ERR_NOT_FOUND, "render item has no shader program");
    auto shader = copyShader(*item.shaderProgram);
    shader->material.textures = item.material.textures;
    result = shader.release();
    return X3D_OK;
  });
}

x3d_status x3d_shader_view(const x3d_shader *pointer, x3d_shader_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &shader = required(pointer);
    result.language = shader.desc.language.c_str();
    result.stage_count = shader.desc.stages.size();
    result.field_count = shader.fields.size();
  });
}

x3d_status x3d_shader_stage_at(const x3d_shader *pointer, size_t index,
                                x3d_shader_stage_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &shader = required(pointer);
    require(index < shader.desc.stages.size(), X3D_ERR_NOT_FOUND, "no such shader stage");
    result = shaderStageView(shader.desc.stages[index]);
  });
}

x3d_status x3d_shader_field_at(const x3d_shader *pointer, size_t index, x3d_shader_field_data *out,
                               size_t size) {
  return fill(out, size, [&](auto &result) {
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

x3d_status x3d_shader_field_texture_at(const x3d_shader *pointer, size_t field, size_t texture,
                                    x3d_texture_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &shader = required(pointer);
    require(field < shader.fields.size(), X3D_ERR_NOT_FOUND, "no such shader field");
    const auto &textures = shader.fields[field].textures;
    require(texture < textures.size(), X3D_ERR_NOT_FOUND, "no such texture");
    result = textureView(textures[texture]);
  });
}

x3d_status x3d_shader_field_texture_stage_at(const x3d_shader *pointer, size_t field,
                                          size_t texture, size_t stage, x3d_texture_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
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

x3d_status x3d_shader_translate(const x3d_shader *pointer, x3d_shader_translation **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &shader = required(pointer);
    result = translated(shader.desc, &shader.material).release();
  });
}

x3d_status x3d_shader_stage_translate(const x3d_shader_stage_data *pointer,
                                      x3d_shader_translation **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &stage = required(pointer);
    require(stage.stage >= X3D_SHADER_STAGE_VERTEX && stage.stage <= X3D_SHADER_STAGE_TESS_EVALUATION,
            X3D_ERR_ARGUMENT, "no such shader stage");
    require(stage.source.data || !stage.source.size, X3D_ERR_ARGUMENT, "required pointer is null");
    runtime::extract::ShaderProgramDesc program;
    program.stages.push_back({static_cast<runtime::extract::ShaderStageDesc::Stage>(stage.stage - 1),
                              std::string(stage.source.data ? stage.source.data : "", stage.source.size)});
    result = translated(program, nullptr).release();
  });
}

x3d_status x3d_shader_translation_view(const x3d_shader_translation *pointer,
                                       x3d_shader_translation_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &text = required(pointer).text;
    result.vertex = viewOf(text.vertex);
    result.fragment = viewOf(text.fragment);
    result.point_vertex = viewOf(text.pointVertex);
    result.glyph_vertex = viewOf(text.glyphVertex);
    result.glyph_fragment = viewOf(text.glyphFragment);
    result.glyph_location = text.glyphLocation;
    result.uniform_bytes = text.uniformBytes;
    result.attribute_count = text.attributes.size();
    result.sampler_count = text.textures.size();
  });
}

x3d_status x3d_shader_translation_attribute_at(const x3d_shader_translation *pointer, size_t index,
                                               x3d_shader_attribute_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &attributes = required(pointer).text.attributes;
    require(index < attributes.size(), X3D_ERR_NOT_FOUND, "no such shader attribute");
    const auto &a = attributes[index];
    result.name = a.name.c_str();
    result.location = a.location;
    result.scalar = static_cast<x3d_shader_scalar>(a.scalar) + 1;
    result.columns = a.columns;
    result.rows = a.rows;
    result.stream = static_cast<x3d_shader_stream>(a.stream);
    result.texcoord_set = a.set;
  });
}

x3d_status x3d_shader_translation_sampler_at(const x3d_shader_translation *pointer, size_t index,
                                             x3d_shader_sampler_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &translation = required(pointer);
    require(index < translation.textures.size(), X3D_ERR_NOT_FOUND, "no such shader sampler");
    const auto &t = translation.text.textures[index];
    result.name = t.name.c_str();
    result.kind = static_cast<x3d_shader_sampler_kind>(t.dimension) + 1;
    result.has_texture = translation.textures[index].has_value();
    result.from_field = !t.field.empty();
  });
}

x3d_status x3d_shader_translation_texture(const x3d_shader_translation *pointer, size_t index,
                                          x3d_texture_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &textures = required(pointer).textures;
    require(index < textures.size(), X3D_ERR_NOT_FOUND, "no such shader sampler");
    require(textures[index].has_value(), X3D_ERR_NOT_FOUND, "the sampler has no texture");
    result = textureView(*textures[index]);
  });
}

x3d_status x3d_shader_translation_texture_stage(const x3d_shader_translation *pointer, size_t index,
                                                size_t stage, x3d_texture_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &textures = required(pointer).textures;
    require(index < textures.size(), X3D_ERR_NOT_FOUND, "no such shader sampler");
    require(textures[index].has_value(), X3D_ERR_NOT_FOUND, "the sampler has no texture");
    const auto &stages = textures[index]->stages;
    require(stage < stages.size(), X3D_ERR_NOT_FOUND, "no such texture stage");
    result = textureView(stages[stage]);
  });
}

void x3d_shader_translation_free(x3d_shader_translation *translation) { delete translation; }

x3d_status x3d_session_shader_uniforms(const x3d_session *pointer, uint32_t id,
                                       const x3d_shader_translation *translation,
                                       const x3d_shader_frame *frame, void *out, size_t capacity) {
  return boundary([&] {
    const auto &session = checkedSession(pointer);
    const auto &item = checkedItem(session, id);
    const auto &text = required(translation).text;
    const x3d_shader_frame in = given(&required(frame));
    require(out, X3D_ERR_ARGUMENT, "required pointer is null");
    require(capacity >= text.uniformBytes, X3D_ERR_ARGUMENT, "the uniform buffer is too small");
    const auto &extractor = session.runtime->extractor();
    runtime::extract::ShaderFrame view;
    std::copy_n(in.view, 16, view.view.m.begin());
    std::copy_n(in.projection, 16, view.projection.m.begin());
    if (in.depth_scale != 0) view.depth = {in.depth_scale, in.depth_offset};
    else view.depth = {-0.5f, 0.5f};
    std::copy_n(in.viewport, 4, view.viewport.begin());
    view.targetHeight = in.target_height;
    view.nearPlane = in.near_plane;
    view.farPlane = in.far_plane;
    view.time = session.lastTick.value_or(0);
    view.headlight = in.headlight != 0;
    using runtime::extract::FogDesc;
    const auto &localFogs = extractor.snapshotLocalFogs();
    if (item.localFog >= 0 && static_cast<std::size_t>(item.localFog) < localFogs.size()) {
      const auto &fog = localFogs[static_cast<std::size_t>(item.localFog)];
      view.fog.color = fog.color;
      view.fog.fogType = fog.fogType;
      view.fog.visibilityRange = fog.visibilityRange;
      view.fog.worldToFogDistance = fog.worldToFogDistance;
    } else {
      view.fog.color = {in.fog_color[0], in.fog_color[1], in.fog_color[2]};
      view.fog.fogType = in.fog_type == X3D_FOG_EXPONENTIAL ? FogDesc::Type::Exponential
                                                           : FogDesc::Type::Linear;
      view.fog.visibilityRange = in.fog_visibility_range;
    }
    runtime::Mat4 model;
    std::copy_n(in.model, 16, model.m.begin());
    fillShaderUniforms(text, {item, model, extractor.snapshotLights(), extractor.lightsOf(id)}, view,
                       {static_cast<std::byte *>(out), text.uniformBytes});
  });
}

x3d_status x3d_session_revalidate_shaders(x3d_session *pointer) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireIdle(session);
    session.runtime->revalidateShaders();
  });
}

} // extern "C"
