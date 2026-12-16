#include "c_api_internal.hpp"

using namespace x3d::c_api;

struct x3d_mesh {
  runtime::extract::MeshRef source;
  std::vector<float> positions;
  std::vector<float> normals;
  std::vector<std::vector<float>> texcoordSets;
  std::vector<float> glyphTexcoords;
  std::vector<float> colors;
  std::vector<float> tangents;
  std::vector<float> texcoords3;
  std::vector<std::vector<float>> texcoordSets3;
  // §31.4.2 streams with one value per vertex, pointing into `source`.
  std::vector<const runtime::extract::MeshData::VertexAttribute *> attributes;
};

struct x3d_delta {
  sdk::RenderDelta changes;
};

struct x3d_particles {
  x3d_particle_type type = X3D_PARTICLE_QUAD;
  std::size_t count = 0;
  std::vector<float> positions, velocities, sizes, ages, lifetimes, colors, texcoords;
};

struct x3d_skin {
  // Holds the binding the arrays below borrow from.
  std::shared_ptr<const x3d::runtime::hanim::SkinBinding> binding;
  std::vector<uint32_t> cornerSources;
  std::vector<float> cornerNormals, bindPositions, weights;
  std::vector<uint32_t> joints;
  bool hasDisplacers = false;
};

struct x3d_skin_pose {
  std::size_t jointCount = 0, sourceCount = 0;
  std::vector<float> palette, normalPalette, preOffsets, postOffsets, posedPositions;
};

struct x3d_splats {
  std::size_t count = 0;
  std::vector<float> scales, rotations, opacities, sh;
  int32_t shDegree = 0;
  bool linearColor = false;
};

namespace x3d::c_api {

const sdk::RenderItem &checkedItem(const x3d_session &session, uint32_t id) {
  require(session.liveItems.contains(id), X3D_ERR_NOT_FOUND, "render item is not live");
  return session.runtime->extractor().item(id);
}

} // namespace x3d::c_api

namespace {

x3d_status extract(x3d_session *pointer, x3d_delta **out, bool snapshot,
                   std::optional<std::size_t> view = std::nullopt) {
  return sessionBoundary(pointer, [&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    requireIdle(session);
    require(!view || session.runtime->context().drawViewEye(*view), X3D_ERR_ARGUMENT, "view has no eye");
    require(snapshot || !session.needsSnapshot, X3D_ERR_CANCELLED,
            "an extraction was cancelled: call x3d_session_snapshot");
    auto delta = std::make_unique<x3d_delta>();
    SessionOperation operation(session);
    try {
      delta->changes = snapshot ? session.runtime->fullSnapshot(view) : session.runtime->delta(view);
    } catch (const x3d::OperationCancelled &) {
      // The extractor re-baselines on the next full snapshot; until then its
      // item table may be half rebuilt, so no item is live.
      session.needsSnapshot = true;
      session.liveItems.clear();
      operation.complete();
      throw;
    }
    session.needsSnapshot = false;
    if (snapshot) session.liveItems.clear();
    for (const auto id : delta->changes.removed) session.liveItems.erase(id);
    session.liveItems.insert(delta->changes.added.begin(), delta->changes.added.end());
    result = delta.release();
    operation.complete();
  });
}

std::vector<float> flatten(const std::vector<x3d::core::SFVec3f> &source) {
  std::vector<float> result;
  require(source.size() <= result.max_size() / 3, X3D_ERR_LIMIT, "mesh exceeds the array size limit");
  result.reserve(source.size() * 3);
  for (const auto &vertex : source) result.insert(result.end(), {vertex.x, vertex.y, vertex.z});
  return result;
}

template <class V, std::size_t N>
std::vector<float> flattenN(const std::vector<V> &source, float (*get)(const V &, std::size_t)) {
  std::vector<float> result;
  require(source.size() <= result.max_size() / N, X3D_ERR_LIMIT, "mesh exceeds the array size limit");
  result.reserve(source.size() * N);
  for (const auto &v : source)
    for (std::size_t i = 0; i < N; ++i) result.push_back(get(v, i));
  return result;
}

std::unique_ptr<x3d_mesh> copyMesh(runtime::extract::MeshRef source) {
  using namespace x3d::core;
  const auto &m = *source;
  auto mesh = std::make_unique<x3d_mesh>();
  const std::size_t n = m.positions.size();
  mesh->positions = flatten(m.positions);
  if (m.hasNormals && m.normals.size() == n) mesh->normals = flatten(m.normals);
  const auto uv = [](const SFVec2f &v, std::size_t i) { return i == 0 ? v.x : v.y; };
  const auto str = [](const SFVec3f &v, std::size_t i) {
    return i == 0 ? v.x : i == 1 ? v.y : v.z;
  };
  if (m.isGlyphMesh && m.texcoords.size() == n && n)
    mesh->glyphTexcoords = flattenN<SFVec2f, 2>(m.texcoords, uv);
  if (!m.texcoordSets.empty()) {
    for (std::size_t i = 0; i < m.texcoordSets.size(); ++i) {
      const auto &set = m.texcoordSets[i];
      if (set.size() != n) continue;
      mesh->texcoordSets.push_back(flattenN<SFVec2f, 2>(set, uv));
      if (!m.texcoordSets3.empty()) {
        const auto &set3 = m.texcoordSets3[std::min(i, m.texcoordSets3.size() - 1)];
        auto &dest = mesh->texcoordSets3.emplace_back();
        if (set3.size() == n && n) dest = flattenN<SFVec3f, 3>(set3, str);
      }
    }
  } else if (!m.isGlyphMesh && m.texcoords.size() == n && n) {
    mesh->texcoordSets.push_back(flattenN<SFVec2f, 2>(m.texcoords, uv));
  }
  if (m.hasColors && m.colors.size() == n)
    mesh->colors = flattenN<SFColorRGBA, 4>(m.colors, [](const SFColorRGBA &c, std::size_t i) {
      return i == 0 ? c.r : i == 1 ? c.g : i == 2 ? c.b : c.a;
    });
  if (m.hasTangents && m.tangents.size() == n)
    mesh->tangents = flattenN<SFVec4f, 4>(m.tangents, [](const SFVec4f &t, std::size_t i) {
      return i == 0 ? t.x : i == 1 ? t.y : i == 2 ? t.z : t.w;
    });
  if (m.texcoords3.size() == n && n)
    mesh->texcoords3 = flattenN<SFVec3f, 3>(m.texcoords3, str);
  for (const auto &attribute : m.vertexAttributes)
    if (attribute.components && attribute.values.size() / attribute.components == n &&
        attribute.values.size() % attribute.components == 0)
      mesh->attributes.push_back(&attribute);
  mesh->source = std::move(source);
  return mesh;
}

// The placement's geometry as MeshData. A packed external mesh carries an
// empty placeholder in item.mesh, so its slabs are unpacked here.
runtime::extract::MeshRef itemMesh(const runtime::extract::RenderItem &item) {
  if (item.geometry_ext.is_packed() && item.geometry_ext.packed)
    return std::make_shared<const sdk::MeshData>(
        runtime::extract::unpackMesh(*item.geometry_ext.packed));
  return item.mesh;
}

x3d_topology topology(sdk::Topology value) {
  switch (value) {
  case sdk::Topology::Triangles: return X3D_TRIANGLES;
  case sdk::Topology::Lines: return X3D_LINES;
  case sdk::Topology::Points: return X3D_POINTS;
  }
  throw Error{X3D_ERR_INTERNAL, "unknown mesh topology"};
}

} // namespace

extern "C" {

x3d_status x3d_session_snapshot(x3d_session *session, x3d_delta **out) {
  return extract(session, out, true);
}

x3d_status x3d_session_delta(x3d_session *session, x3d_delta **out) {
  return extract(session, out, false);
}

x3d_status x3d_session_snapshot_view(x3d_session *session, uint32_t view, x3d_delta **out) {
  return extract(session, out, true, view);
}

x3d_status x3d_session_delta_view(x3d_session *session, uint32_t view, x3d_delta **out) {
  return extract(session, out, false, view);
}

x3d_status x3d_delta_view(const x3d_delta *delta, x3d_render_changes *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &d = required(delta).changes;
    auto ids = [](const auto &v) -> x3d_item_ids { return {v.data(), v.size()}; };
    result = {ids(d.added), ids(d.removed), ids(d.updatedTransform), ids(d.updatedGeometry),
              ids(d.updatedSkinPose), ids(d.updatedMaterial),
              d.cameraChanged, d.backgroundChanged, d.fogChanged, d.lightsChanged};
  });
}

x3d_status x3d_delta_truncated(const x3d_delta *delta, uint8_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(delta).changes.truncated ? 1 : 0;
  });
}

void x3d_delta_free(x3d_delta *delta) { delete delta; }

x3d_status x3d_session_item_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = checkedSession(pointer).liveItems.size();
  });
}

x3d_status x3d_session_item_transform(const x3d_session *pointer, uint32_t id, float world[16]) {
  return boundary([&] {
    require(world, X3D_ERR_ARGUMENT, "transform buffer is null");
    const auto &item = checkedItem(checkedSession(pointer), id);
    std::copy(item.worldTransform.m.begin(), item.worldTransform.m.end(), world);
  });
}

x3d_status x3d_session_item_mesh(const x3d_session *pointer, uint32_t id, x3d_mesh **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    require(bool(item.mesh), X3D_ERR_NOT_FOUND, "render item has no mesh");
    result = copyMesh(itemMesh(item)).release();
  });
}

x3d_status x3d_session_item_mesh_key(const x3d_session *pointer, uint32_t id, uint64_t *source,
                                     uint32_t *version) {
  return boundary([&] {
    auto &key = output(source);
    auto &ver = output(version);
    const auto &item = checkedItem(checkedSession(pointer), id);
    key = static_cast<uint64_t>(reinterpret_cast<std::uintptr_t>(item.geometry.node));
    ver = item.geometry.contentVersion;
  });
}

x3d_status x3d_session_item_deformed_mesh(const x3d_session *pointer, uint32_t id,
                                          x3d_mesh **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto &item = checkedItem(session, id);
    require(bool(item.mesh), X3D_ERR_NOT_FOUND, "render item has no mesh");
    if (!item.skin) {
      result = copyMesh(itemMesh(item)).release();
      return;
    }
    auto deformed = std::make_shared<const sdk::MeshData>(session.runtime->extractor().deformedMesh(id));
    result = copyMesh(std::move(deformed)).release();
  });
}

namespace {

void appendMatrices(std::vector<float> &out, const std::vector<runtime::Mat4> &matrices) {
  out.reserve(matrices.size() * 16);
  for (const auto &matrix : matrices) out.insert(out.end(), matrix.m.begin(), matrix.m.end());
}

} // namespace

x3d_status x3d_session_item_skin(const x3d_session *pointer, uint32_t id, x3d_skin **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto &item = checkedItem(session, id);
    require(item.skin.has_value() && item.mesh, X3D_ERR_ARGUMENT, "not a skin item");
    auto stream = session.runtime->extractor().skinStream(id);
    require(bool(stream.binding), X3D_ERR_ARGUMENT, "the skin has no bind positions");
    auto skin = std::make_unique<x3d_skin>();
    const auto &binding = *stream.binding;
    skin->cornerSources = std::move(stream.cornerSource);
    skin->cornerNormals = flatten(stream.cornerNormal);
    skin->bindPositions = flatten(binding.bindPositions);
    skin->joints.reserve(binding.influences.size());
    skin->weights.reserve(binding.influences.size());
    for (const auto &influence : binding.influences) {
      skin->joints.push_back(influence.joint);
      skin->weights.push_back(influence.weight);
    }
    skin->hasDisplacers = !binding.displacers.empty();
    skin->binding = std::move(stream.binding);
    result = skin.release();
  });
}

x3d_status x3d_skin_view(const x3d_skin *pointer, x3d_skin_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &skin = required(pointer);
    const auto &binding = *skin.binding;
    result.vertex_count = skin.cornerSources.size();
    result.corner_sources = skin.cornerSources.empty() ? nullptr : skin.cornerSources.data();
    result.corner_normals = skin.cornerNormals.empty() ? nullptr : skin.cornerNormals.data();
    result.source_count = binding.bindPositions.size();
    result.bind_positions = skin.bindPositions.data();
    result.influence_offsets = binding.influenceOffset.data();
    result.influence_count = skin.joints.size();
    result.influence_joints = skin.joints.empty() ? nullptr : skin.joints.data();
    result.influence_weights = skin.weights.empty() ? nullptr : skin.weights.data();
    result.joint_count = binding.joints.size();
    result.has_displacers = skin.hasDisplacers ? 1 : 0;
  });
}

void x3d_skin_free(x3d_skin *skin) { delete skin; }

x3d_status x3d_session_item_skin_pose(const x3d_session *pointer, uint32_t id, x3d_skin_pose **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto &item = checkedItem(session, id);
    require(item.skin.has_value() && item.mesh, X3D_ERR_ARGUMENT, "not a skin item");
    auto frame = session.runtime->extractor().skinFrame(id);
    auto pose = std::make_unique<x3d_skin_pose>();
    pose->jointCount = frame.palette.size();
    pose->sourceCount = frame.posedPositions.size();
    appendMatrices(pose->palette, frame.palette);
    appendMatrices(pose->normalPalette, frame.normalPalette);
    pose->preOffsets = flatten(frame.preOffset);
    pose->postOffsets = flatten(frame.postOffset);
    pose->posedPositions = flatten(frame.posedPositions);
    result = pose.release();
  });
}

x3d_status x3d_skin_pose_view(const x3d_skin_pose *pointer, x3d_skin_pose_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &pose = required(pointer);
    const auto data = [](const std::vector<float> &v) { return v.empty() ? nullptr : v.data(); };
    result.joint_count = pose.jointCount;
    result.palette = data(pose.palette);
    result.normal_palette = data(pose.normalPalette);
    result.source_count = pose.sourceCount;
    result.pre_offsets = data(pose.preOffsets);
    result.post_offsets = data(pose.postOffsets);
    result.posed_positions = data(pose.posedPositions);
  });
}

void x3d_skin_pose_free(x3d_skin_pose *pose) { delete pose; }

x3d_status x3d_session_item_render_target(const x3d_session *pointer, uint32_t id, uint64_t *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    result = reinterpret_cast<std::uintptr_t>(item.renderedTexture);
  });
}

x3d_status x3d_mesh_view(const x3d_mesh *pointer, x3d_mesh_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &mesh = required(pointer);
    const auto &source = *mesh.source;
    result.positions = mesh.positions.data();
    result.normals = mesh.normals.empty() ? nullptr : mesh.normals.data();
    result.indices = source.indices.data();
    result.vertex_count = source.positions.size();
    result.index_count = source.indices.size();
    result.topology = topology(source.topology);
    result.ccw = source.ccw;
    result.solid = source.solid;
    const auto *primary = source.isGlyphMesh ? &mesh.glyphTexcoords
                        : mesh.texcoordSets.empty() ? nullptr : &mesh.texcoordSets.front();
    result.texcoords = primary && !primary->empty() ? primary->data() : nullptr;
    result.texcoord_set_count = mesh.texcoordSets.size();
    result.colors = mesh.colors.empty() ? nullptr : mesh.colors.data();
    result.tangents = mesh.tangents.empty() ? nullptr : mesh.tangents.data();
    result.glyph_mesh = source.isGlyphMesh;
    result.color_alpha = !mesh.colors.empty() && source.colorsHaveAlpha;
    result.vertex_attribute_count = mesh.attributes.size();
    result.fog_depths = source.fogDepths.size() == source.positions.size() && !source.fogDepths.empty()
                            ? source.fogDepths.data() : nullptr;
  });
}

x3d_status x3d_mesh_vertex_attribute(const x3d_mesh *pointer, size_t index,
                                     x3d_vertex_attribute_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &mesh = required(pointer);
    require(index < mesh.attributes.size(), X3D_ERR_NOT_FOUND, "no such vertex attribute");
    const auto &attribute = *mesh.attributes[index];
    result.name = attribute.name.c_str();
    result.components = attribute.components;
    result.values = attribute.values.data();
  });
}

x3d_status x3d_mesh_texcoord_set(const x3d_mesh *pointer, size_t set, const float **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &mesh = required(pointer);
    require(set < mesh.texcoordSets.size(), X3D_ERR_NOT_FOUND, "no such texture coordinate set");
    result = mesh.texcoordSets[set].data();
  });
}

x3d_status x3d_mesh_glyph_atlas(const x3d_mesh *pointer, uint64_t *atlas, uint64_t *revision) {
  return boundary([&] {
    auto &id = output(atlas);
    auto &rev = output(revision);
    const auto &source = *required(pointer).source;
    require(source.isGlyphMesh && source.atlas.has_value(), X3D_ERR_NOT_FOUND,
            "mesh has no glyph atlas");
    id = *source.atlas;
    rev = source.atlasRevision;
  });
}

x3d_status x3d_mesh_texcoords3(const x3d_mesh *pointer, const float **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &mesh = required(pointer);
    require(!mesh.texcoords3.empty(), X3D_ERR_NOT_FOUND, "no 3D texture coordinates");
    result = mesh.texcoords3.data();
  });
}

x3d_status x3d_mesh_texcoord_set3(const x3d_mesh *pointer, size_t set, const float **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &mesh = required(pointer);
    require(set < mesh.texcoordSets.size(), X3D_ERR_NOT_FOUND, "no such texture coordinate set");
    const auto &coords = mesh.texcoordSets3.empty() ? mesh.texcoords3 : mesh.texcoordSets3[set];
    require(!coords.empty(), X3D_ERR_NOT_FOUND, "no authored 3D coordinates for this set");
    result = coords.data();
  });
}

void x3d_mesh_free(x3d_mesh *mesh) { delete mesh; }

static_assert(X3D_MAX_CLIP_PLANES * 4 == sizeof(x3d_item_info::clip_planes) / sizeof(float));
static_assert(X3D_MAX_CLIP_PLANES == runtime::extract::ClipPlaneList::kMaxClipPlanes);

x3d_status x3d_session_item_clip(const x3d_session *pointer, uint32_t id, float out[4]) {
  return boundary([&] {
    require(out, X3D_ERR_ARGUMENT, "clip buffer is null");
    const auto &item = checkedItem(checkedSession(pointer), id);
    copyViewport(out, item.clip);
  });
}

x3d_status x3d_session_item_info(const x3d_session *pointer, uint32_t id, x3d_item_info *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    result = x3d_item_info{};
    result.kind = item.particles ? X3D_ITEM_PARTICLES
                  : item.volume  ? X3D_ITEM_VOLUME
                  : item.mesh && item.mesh->splats ? X3D_ITEM_SPLATS
                                                   : X3D_ITEM_MESH;
    result.role = item.role == sdk::RenderItem::Role::CollisionProxy ? X3D_ITEM_COLLISION_PROXY
                                                                    : X3D_ITEM_VISUAL;
    result.layer = item.layer;
    copyViewport(result.viewport, item.viewport);
    result.cast_shadow = item.castShadow;
    result.beyond_visibility_limit = item.beyondVisibilityLimit;
    result.local_fog = item.localFog;
    for (const auto &plane : item.clipPlanes) {
      const auto &p = plane.planeWorld;
      float *q = result.clip_planes + 4 * result.clip_plane_count++;
      q[0] = p.x;
      q[1] = p.y;
      q[2] = p.z;
      q[3] = p.w;
    }
  });
}

x3d_status x3d_session_bbox_display_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = checkedSession(pointer).runtime->extractor().boundingBoxDisplays().size();
  });
}

x3d_status x3d_session_bbox_display(const x3d_session *pointer, size_t index,
                                    x3d_bbox_display_data *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto boxes = session.runtime->extractor().boundingBoxDisplays();
    require(index < boxes.size(), X3D_ERR_NOT_FOUND, "no such bounding box display");
    const auto &box = boxes[index];
    result.node = handleFor(session, box.node);
    copyMatrix(result.world, box.world);
    copy3(result.center, box.center);
    copy3(result.size, box.size);
    result.authored = box.authored;
    result.layer = box.layer;
    result.target = reinterpret_cast<std::uintptr_t>(box.renderedTexture);
  });
}

x3d_status x3d_session_pdu_visual_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = checkedSession(pointer).runtime->extractor().disPduVisuals().size();
  });
}

x3d_status x3d_session_pdu_visual(const x3d_session *pointer, size_t index,
                                  x3d_pdu_visual_data *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto visuals = session.runtime->extractor().disPduVisuals();
    require(index < visuals.size(), X3D_ERR_NOT_FOUND, "no such PDU visual");
    const auto &v = visuals[index];
    result.node = handleFor(session, v.node);
    copyMatrix(result.world, v.world);
    result.which_geometry = v.whichGeometry;
    copy3(result.bbox_center, v.bboxCenter);
    copy3(result.bbox_size, v.bboxSize);
  });
}

x3d_status x3d_session_item_particles(const x3d_session *pointer, uint32_t id,
                                      x3d_particles **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto &item = checkedItem(session, id);
    require(item.particles.has_value(), X3D_ERR_ARGUMENT, "not a particle item");
    auto particles = std::make_unique<x3d_particles>();
    using G = runtime::extract::ParticleGeometry;
    switch (item.particles->type) {
    case G::Line: particles->type = X3D_PARTICLE_LINE; break;
    case G::Point: particles->type = X3D_PARTICLE_POINT; break;
    case G::Quad: particles->type = X3D_PARTICLE_QUAD; break;
    case G::Sprite: particles->type = X3D_PARTICLE_SPRITE; break;
    case G::Triangle: particles->type = X3D_PARTICLE_TRIANGLE; break;
    case G::Geometry: particles->type = X3D_PARTICLE_GEOMETRY; break;
    }
    if (const auto *frame = session.runtime->extractor().particleFrame(id)) {
      const std::size_t n = frame->size();
      particles->count = n;
      particles->positions = flatten(frame->positions);
      if (frame->velocities.size() == n) particles->velocities = flatten(frame->velocities);
      for (const auto &s : frame->sizes) particles->sizes.insert(particles->sizes.end(), {s.x, s.y});
      particles->ages = frame->ages;
      particles->lifetimes = frame->lifetimes;
      if (frame->colors.size() == n)
        for (const auto &c : frame->colors)
          particles->colors.insert(particles->colors.end(), {c.r, c.g, c.b, c.a});
      if (frame->texCoords.size() == n)
        for (const auto &corners : frame->texCoords)
          for (const auto &uv : corners) particles->texcoords.insert(particles->texcoords.end(), {uv.x, uv.y});
      require(particles->sizes.size() == 2 * n && particles->ages.size() == n &&
                  particles->lifetimes.size() == n && particles->velocities.size() == 3 * n,
              X3D_ERR_INTERNAL, "particle arrays disagree in length");
    }
    result = particles.release();
  });
}

x3d_status x3d_particles_view(const x3d_particles *pointer, x3d_particle_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &p = required(pointer);
    const auto data = [](const std::vector<float> &v) { return v.empty() ? nullptr : v.data(); };
    result.type = p.type;
    result.count = p.count;
    result.positions = data(p.positions);
    result.velocities = data(p.velocities);
    result.sizes = data(p.sizes);
    result.ages = data(p.ages);
    result.lifetimes = data(p.lifetimes);
    result.colors = data(p.colors);
    result.texcoords = data(p.texcoords);
  });
}

void x3d_particles_free(x3d_particles *particles) { delete particles; }

x3d_status x3d_session_item_particle_mesh(const x3d_session *pointer, uint32_t id,
                                          const float camera_right[3], const float camera_up[3],
                                          x3d_mesh **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto &item = checkedItem(session, id);
    require(item.particles.has_value(), X3D_ERR_ARGUMENT, "not a particle item");
    const x3d::core::SFVec3f right = camera_right
        ? x3d::core::SFVec3f{camera_right[0], camera_right[1], camera_right[2]}
        : x3d::core::SFVec3f{1, 0, 0};
    const x3d::core::SFVec3f up = camera_up
        ? x3d::core::SFVec3f{camera_up[0], camera_up[1], camera_up[2]}
        : x3d::core::SFVec3f{0, 1, 0};
    auto mesh = std::make_shared<const runtime::extract::MeshData>(
        session.runtime->extractor().particleMesh(id, right, up));
    result = copyMesh(std::move(mesh)).release();
  });
}

x3d_status x3d_session_item_splats(const x3d_session *pointer, uint32_t id, x3d_splats **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    require(item.mesh && item.mesh->splats.has_value(), X3D_ERR_ARGUMENT, "not a splat item");
    const auto &s = *item.mesh->splats;
    auto splats = std::make_unique<x3d_splats>();
    const std::size_t n = s.count();
    require(s.scales.size() == n && s.rotations.size() == n &&
                s.sh.size() == n * s.coefficientsPerSplat(),
            X3D_ERR_INTERNAL, "splat arrays disagree in length");
    splats->count = n;
    splats->scales = flatten(s.scales);
    for (const auto &q : s.rotations) splats->rotations.insert(splats->rotations.end(), {q.x, q.y, q.z, q.w});
    splats->opacities = s.opacities;
    splats->sh = flatten(s.sh);
    splats->shDegree = s.shDegree;
    splats->linearColor = s.linearColor;
    result = splats.release();
  });
}

x3d_status x3d_splats_view(const x3d_splats *pointer, x3d_splat_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &s = required(pointer);
    const auto data = [](const std::vector<float> &v) { return v.empty() ? nullptr : v.data(); };
    result.count = s.count;
    result.scales = data(s.scales);
    result.rotations = data(s.rotations);
    result.opacities = data(s.opacities);
    result.sh_degree = s.shDegree;
    result.sh = data(s.sh);
    result.linear_color = s.linearColor;
  });
}

void x3d_splats_free(x3d_splats *splats) { delete splats; }

} // extern "C"
