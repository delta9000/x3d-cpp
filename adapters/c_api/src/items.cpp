#include "c_api_internal.hpp"

using namespace x3d::c_api;

// Arrays the runtime holds in the C layout are borrowed from `source`.
struct x3d_mesh {
  runtime::extract::MeshRef source;
  const float *normals = nullptr, *colors = nullptr, *tangents = nullptr;
  const float *texcoords = nullptr; // set 0, or the glyph atlas coordinates
  struct TexcoordSet {
    const float *uv, *str, *weights;
  };
  std::vector<TexcoordSet> texcoordSets;
  const float *primaryStr = nullptr;
  struct Attribute {
    const char *name;
    uint32_t components;
    const float *values;
  };
  // §31.4.2 streams with one value per vertex. A matrix is turned column by
  // column into `columns`.
  std::vector<Attribute> attributes;
  std::vector<std::vector<float>> columns;
};

struct x3d_delta {
  sdk::RenderDelta changes;
};

struct x3d_particles {
  runtime::extract::ParticleFrame frame;
};

struct x3d_skin {
  runtime::extract::SceneExtractor::SkinStream stream;
  std::vector<uint32_t> joints;
  std::vector<float> weights;
};

struct x3d_skin_pose {
  runtime::extract::SceneExtractor::SkinFrame frame;
};

struct x3d_splats {
  runtime::extract::MeshRef mesh;
  std::shared_ptr<SplatTree> tree;
  bool parents = false; // views the merged splats of `tree` in place of `mesh`
};

namespace x3d::c_api {

const sdk::RenderItem &checkedItem(const x3d_session &session, uint32_t id) {
  require(session.liveItems.contains(id), X3D_ERR_NOT_FOUND, "render item is not live");
  return session.runtime->extractor().item(id);
}

} // namespace x3d::c_api

namespace {

x3d_status extract(x3d_session *pointer, uint32_t view_index, x3d_delta **out, bool snapshot) {
  return sessionBoundary(pointer, [&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    requireIdle(session);
    const auto view = drawView(session, view_index);
    require(snapshot || !session.needsSnapshot, X3D_ERR_CANCELLED,
            "an extraction was cancelled: call x3d_session_snapshot");
    auto delta = std::make_unique<x3d_delta>();
    SessionOperation operation(session);
    session.renderedTextureUrls.clear();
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
    std::erase_if(session.splatTrees, [](const auto &entry) { return entry.first.expired(); });
    if (snapshot) session.liveItems.clear();
    for (const auto id : delta->changes.removed) session.liveItems.erase(id);
    session.liveItems.insert(delta->changes.added.begin(), delta->changes.added.end());
    result = delta.release();
    operation.complete();
  });
}

std::unique_ptr<x3d_mesh> viewMesh(runtime::extract::MeshRef source) {
  const auto &m = *source;
  auto mesh = std::make_unique<x3d_mesh>();
  const std::size_t n = m.positions.size();
  const auto perVertex = [n](const auto &values) {
    return values.size() == n ? floatsOf(values) : nullptr;
  };
  if (m.hasNormals) mesh->normals = perVertex(m.normals);
  if (m.hasColors) mesh->colors = perVertex(m.colors);
  if (m.hasTangents) mesh->tangents = perVertex(m.tangents);
  mesh->primaryStr = perVertex(m.texcoords3);
  for (std::size_t i = 0; i < m.texcoordSets.size(); ++i) {
    if (m.texcoordSets[i].size() != n) continue;
    const auto *str = m.texcoordSets3.empty()
        ? mesh->primaryStr
        : perVertex(m.texcoordSets3[std::min(i, m.texcoordSets3.size() - 1)]);
    mesh->texcoordSets.push_back({floatsOf(m.texcoordSets[i]), str,
                                  i < m.texcoordSetWeights.size() ? perVertex(m.texcoordSetWeights[i])
                                                                  : nullptr});
  }
  const float *primary = perVertex(m.texcoords);
  if (m.texcoordSets.empty() && !m.isGlyphMesh && primary)
    mesh->texcoordSets.push_back({primary, mesh->primaryStr, perVertex(m.texcoordWeights)});
  mesh->texcoords = m.isGlyphMesh ? primary
                    : mesh->texcoordSets.empty() ? nullptr : mesh->texcoordSets.front().uv;
  for (const auto &attribute : m.vertexAttributes) {
    const std::size_t k = attribute.components;
    if (!k || attribute.values.size() / k != n || attribute.values.size() % k != 0) continue;
    const float *values = attribute.values.data();
    if (k == 9 || k == 16) { // the runtime keeps X3D's row order
      const std::size_t side = k == 9 ? 3 : 4;
      auto &columns = mesh->columns.emplace_back(attribute.values.size());
      for (std::size_t at = 0; at < columns.size(); at += k)
        for (std::size_t row = 0; row < side; ++row)
          for (std::size_t c = 0; c < side; ++c)
            columns[at + c * side + row] = values[at + row * side + c];
      values = columns.data();
    }
    mesh->attributes.push_back({attribute.name.c_str(), attribute.components, values});
  }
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
  case sdk::Topology::Triangles: return X3D_TOPOLOGY_TRIANGLES;
  case sdk::Topology::Lines: return X3D_TOPOLOGY_LINES;
  case sdk::Topology::Points: return X3D_TOPOLOGY_POINTS;
  }
  throw Error{X3D_ERR_INTERNAL, "unknown mesh topology"};
}

using ReplacementReason = x3d::runtime::extract::ReplacementReason;
static_assert(X3D_REPLACEMENT_VIEW_CHANGE == static_cast<int>(ReplacementReason::ViewChange) + 1);
static_assert(X3D_REPLACEMENT_VISIBILITY_HINT == static_cast<int>(ReplacementReason::VisibilityHint) + 1);
static_assert(X3D_REPLACEMENT_VISIBILITY_HINT == x3d::runtime::extract::kReplacementReasonCount);

x3d_replacement_reason replacementOf(std::optional<ReplacementReason> reason) {
  return reason ? fromOne<x3d_replacement_reason>(*reason) : X3D_REPLACEMENT_NONE;
}

runtime::extract::SplatLodView lodView(const x3d_splat_lod *lod) {
  require(lod, X3D_ERR_ARGUMENT, "splat LOD is missing");
  const auto options = given(lod);
  require(options.budget && options.pixels > 0 && std::isfinite(options.pixels) && options.width &&
              options.height,
          X3D_ERR_ARGUMENT, "splat LOD needs a budget, a finite pixel threshold and a viewport");
  runtime::extract::SplatLodView view;
  std::copy_n(options.view, 16, view.view.m.begin());
  std::copy_n(options.projection, 16, view.projection.m.begin());
  view.width = options.width;
  view.height = options.height;
  view.pixels = options.pixels;
  view.budget = options.budget;
  return view;
}

} // namespace

extern "C" {

x3d_status x3d_session_snapshot(x3d_session *session, uint32_t view, x3d_delta **out) {
  return extract(session, view, out, true);
}

x3d_status x3d_session_delta(x3d_session *session, uint32_t view, x3d_delta **out) {
  return extract(session, view, out, false);
}

x3d_status x3d_delta_view(const x3d_delta *delta, x3d_render_changes *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &d = required(delta).changes;
    auto ids = [](const auto &v) -> x3d_item_ids { return {v.data(), v.size()}; };
    result = {ids(d.added), ids(d.removed), ids(d.updatedTransform), ids(d.updatedGeometry),
              ids(d.updatedSkinPose), ids(d.updatedMaterial),
              d.cameraChanged, d.backgroundChanged, d.fogChanged, d.lightsChanged, d.truncated,
              replacementOf(d.replacement)};
  });
}

void x3d_delta_free(x3d_delta *delta) { delete delta; }

x3d_status x3d_session_item_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = checkedSession(pointer).liveItems.size();
  });
}

x3d_status x3d_session_item_order(const x3d_session *pointer, uint32_t *ids, size_t capacity,
                                  size_t *count) {
  return boundary([&] {
    auto &total = output(count);
    const auto &session = checkedSession(pointer);
    require(ids || capacity == 0, X3D_ERR_ARGUMENT, "ids is null");
    total = session.liveItems.size();
    if (total == 0) return;
    const auto &order = session.runtime->extractor().placementOrder();
    std::copy_n(order.begin(), std::min(capacity, order.size()), ids);
  });
}

x3d_status x3d_session_item_transform(const x3d_session *pointer, uint32_t id, float world[16]) {
  return boundary([&] {
    require(world, X3D_ERR_ARGUMENT, "transform buffer is null");
    const auto &item = checkedItem(checkedSession(pointer), id);
    std::copy(item.worldTransform.m.begin(), item.worldTransform.m.end(), world);
  });
}

x3d_status x3d_session_item_normal_frames(const x3d_session *pointer,
                                          uint32_t id, const float **out,
                                          size_t *count) {
  return boundary([&] {
    auto &result = output(out);
    auto &total = output(count);
    const auto &session = checkedSession(pointer);
    checkedItem(session, id);
    const auto frames = session.runtime->extractor().normalFrameStream(id);
    total = frames.count;
    result = frames.cached ? floatsOf(*frames.cached) : nullptr;
  });
}

x3d_status x3d_session_item_normal_frame_key(const x3d_session *pointer, uint32_t id,
                                             uint64_t *key) {
  return boundary([&] {
    const auto &session = checkedSession(pointer);
    checkedItem(session, id);
    output(key) = session.runtime->extractor().normalFrameStream(id).key;
  });
}

x3d_status x3d_session_item_normal_frame_range(const x3d_session *pointer,
                                               uint32_t id, size_t first,
                                               size_t count, float *out) {
  return boundary([&] {
    const auto &session = checkedSession(pointer);
    checkedItem(session, id);
    const auto frames = session.runtime->extractor().normalFrameStream(id);
    require(first <= frames.count && count <= frames.count - first && (!count || out),
            X3D_ERR_ARGUMENT, "invalid normal frame range");
    for (size_t i = 0; i < count; ++i) {
      const auto f = frames[first + i];
      *out++ = f.x;
      *out++ = f.y;
      *out++ = f.z;
      *out++ = 0;
    }
  });
}

x3d_status x3d_session_item_mesh(const x3d_session *pointer, uint32_t id,
                                 x3d_mesh **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    require(bool(item.mesh), X3D_ERR_NOT_FOUND, "render item has no mesh");
    result = viewMesh(itemMesh(item)).release();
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
      result = viewMesh(itemMesh(item)).release();
      return;
    }
    auto deformed = std::make_shared<const sdk::MeshData>(session.runtime->extractor().deformedMesh(id));
    result = viewMesh(std::move(deformed)).release();
  });
}

x3d_status x3d_session_item_skin(const x3d_session *pointer, uint32_t id, x3d_skin **out) {
  return boundary([&]() -> x3d_status {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto &item = checkedItem(session, id);
    if (!item.skin || !item.mesh) return fail(X3D_ERR_ARGUMENT, "not a skin item");
    auto stream = session.runtime->extractor().skinStream(id);
    require(bool(stream.binding), X3D_ERR_ARGUMENT, "the skin has no bind positions");
    auto skin = std::make_unique<x3d_skin>();
    const auto &influences = stream.binding->influences;
    skin->joints.reserve(influences.size());
    skin->weights.reserve(influences.size());
    for (const auto &influence : influences) {
      skin->joints.push_back(influence.joint);
      skin->weights.push_back(influence.weight);
    }
    skin->stream = std::move(stream);
    result = skin.release();
    return X3D_OK;
  });
}

x3d_status x3d_skin_view(const x3d_skin *pointer, x3d_skin_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &skin = required(pointer);
    const auto &stream = skin.stream;
    const auto &binding = *stream.binding;
    result.vertex_count = stream.cornerSource.size();
    result.corner_sources = stream.cornerSource.empty() ? nullptr : stream.cornerSource.data();
    result.corner_normals = floatsOf(stream.cornerNormal);
    result.source_count = binding.bindPositions.size();
    result.bind_positions = floatsOf(binding.bindPositions);
    result.influence_offsets = binding.influenceOffset.data();
    result.influence_count = skin.joints.size();
    result.influence_joints = skin.joints.empty() ? nullptr : skin.joints.data();
    result.influence_weights = floatsOf(skin.weights);
    result.joint_count = binding.paletteSize();
    result.has_displacers = !binding.displacers.empty();
  });
}

void x3d_skin_free(x3d_skin *skin) { delete skin; }

x3d_status x3d_session_item_skin_pose(const x3d_session *pointer, uint32_t id, x3d_skin_pose **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto &item = checkedItem(session, id);
    require(item.skin.has_value() && item.mesh, X3D_ERR_ARGUMENT, "not a skin item");
    result = new x3d_skin_pose{session.runtime->extractor().skinFrame(id)};
  });
}

x3d_status x3d_skin_pose_view(const x3d_skin_pose *pointer, x3d_skin_pose_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &pose = required(pointer).frame;
    result.joint_count = pose.palette.size();
    result.palette = floatsOf(pose.palette);
    result.normal_palette = floatsOf(pose.normalPalette);
    result.source_count = pose.posedPositions.size();
    result.pre_offsets = floatsOf(pose.preOffset);
    result.post_offsets = floatsOf(pose.postOffset);
    result.posed_positions = floatsOf(pose.posedPositions);
  });
}

void x3d_skin_pose_free(x3d_skin_pose *pose) { delete pose; }

x3d_status x3d_mesh_view(const x3d_mesh *pointer, x3d_mesh_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &mesh = required(pointer);
    const auto &source = *mesh.source;
    result.positions = floatsOf(source.positions);
    result.normals = mesh.normals;
    result.indices = source.indices.data();
    result.vertex_count = source.positions.size();
    result.index_count = source.indices.size();
    result.topology = topology(source.topology);
    result.ccw = source.ccw;
    result.solid = source.solid;
    result.texcoords = mesh.texcoords;
    result.texcoord_set_count = mesh.texcoordSets.size();
    result.colors = mesh.colors;
    result.tangents = mesh.tangents;
    result.glyph_mesh = source.isGlyphMesh;
    result.color_alpha = mesh.colors && source.colorsHaveAlpha;
    result.vertex_attribute_count = mesh.attributes.size();
    result.fog_depths =
        source.fogDepths.size() == source.positions.size() ? floatsOf(source.fogDepths) : nullptr;
    if (source.isGlyphMesh && source.atlas) {
      result.has_glyph_atlas = 1;
      result.glyph_atlas = *source.atlas;
      result.glyph_atlas_revision = source.atlasRevision;
    }
  });
}

x3d_status x3d_mesh_vertex_attribute_at(const x3d_mesh *pointer, size_t index,
                                     x3d_vertex_attribute_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &mesh = required(pointer);
    require(index < mesh.attributes.size(), X3D_ERR_NOT_FOUND, "no such vertex attribute");
    const auto &attribute = mesh.attributes[index];
    result = {attribute.name, attribute.components, attribute.values};
  });
}

x3d_status x3d_mesh_texcoord_set_at(const x3d_mesh *pointer, size_t set, const float **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &mesh = required(pointer);
    require(set < mesh.texcoordSets.size(), X3D_ERR_NOT_FOUND, "no such texture coordinate set");
    result = mesh.texcoordSets[set].uv;
  });
}

x3d_status x3d_mesh_texcoord_set3_at(const x3d_mesh *pointer, size_t set, const float **out) {
  return boundary([&]() -> x3d_status {
    auto &result = output(out);
    const auto &mesh = required(pointer);
    const auto *str = set < mesh.texcoordSets.size() ? mesh.texcoordSets[set].str : nullptr;
    if (!str && set == 0) str = mesh.primaryStr;
    if (!str) return fail(X3D_ERR_NOT_FOUND, "no authored 3D coordinates for this set");
    result = str;
    return X3D_OK;
  });
}

x3d_status x3d_mesh_texcoord_weights_at(const x3d_mesh *pointer, size_t set, const float **out) {
  return boundary([&]() -> x3d_status {
    auto &result = output(out);
    const auto &mesh = required(pointer);
    const auto *weights = set < mesh.texcoordSets.size() ? mesh.texcoordSets[set].weights : nullptr;
    if (!weights) return fail(X3D_ERR_NOT_FOUND, "every weight of this set is 1");
    result = weights;
    return X3D_OK;
  });
}

void x3d_mesh_free(x3d_mesh *mesh) { delete mesh; }

static_assert(X3D_MAX_CLIP_PLANES * 4 == sizeof(x3d_item_info::clip_planes) / sizeof(float));
static_assert(X3D_MAX_CLIP_PLANES == runtime::extract::ClipPlaneList::kMaxClipPlanes);

x3d_status x3d_session_item_info(const x3d_session *pointer, uint32_t id, x3d_item_info *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &session = checkedSession(pointer);
    const auto &item = checkedItem(session, id);
    result.kind = item.particles ? X3D_ITEM_KIND_PARTICLES
                  : item.volume  ? X3D_ITEM_KIND_VOLUME
                  : item.mesh && item.mesh->splats ? X3D_ITEM_KIND_SPLATS
                                                   : X3D_ITEM_KIND_MESH;
    result.role = item.role == sdk::RenderItem::Role::CollisionProxy ? X3D_ITEM_ROLE_COLLISION_PROXY
                                                                    : X3D_ITEM_ROLE_VISUAL;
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
    copyViewport(result.clip, item.clip);
    result.render_target = reinterpret_cast<std::uintptr_t>(item.renderedTexture);
    result.mesh_source = reinterpret_cast<std::uintptr_t>(item.geometry.node);
    result.mesh_version = item.geometry.contentVersion;
    copyBounds(result.bounds, session.runtime->extractor().localBounds(id));
  });
}

static const std::vector<runtime::extract::BoundingBoxDisplayDesc> &boxesOf(const x3d_session &session) {
  // A callback of a running operation sees the scene change without a call.
  if (!session.boxes || session.busy)
    session.boxes = session.runtime->extractor().boundingBoxDisplays();
  return *session.boxes;
}

x3d_status x3d_session_bbox_display_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = boxesOf(checkedSession(pointer)).size();
  });
}

x3d_status x3d_session_bbox_display_at(const x3d_session *pointer, size_t index,
                                    x3d_bbox_display_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    auto &session = checkedSession(pointer);
    const auto &boxes = boxesOf(session);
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

x3d_status x3d_session_pdu_visual_at(const x3d_session *pointer, size_t index,
                                  x3d_pdu_visual_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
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
    auto &copy = particles->frame;
    if (const auto *frame = session.runtime->extractor().particleFrame(id)) {
      copy = *frame;
      const std::size_t n = copy.size();
      require(copy.velocities.size() == n && copy.sizes.size() == n && copy.ages.size() == n &&
                  copy.lifetimes.size() == n,
              X3D_ERR_INTERNAL, "particle arrays disagree in length");
      if (copy.colors.size() != n) copy.colors.clear();
      if (copy.texCoords.size() != n) copy.texCoords.clear();
    }
    copy.type = item.particles->type;
    result = particles.release();
  });
}

x3d_status x3d_particles_view(const x3d_particles *pointer, x3d_particle_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &p = required(pointer).frame;
    using G = runtime::extract::ParticleGeometry;
    switch (p.type) {
    case G::Line: result.type = X3D_PARTICLE_LINE; break;
    case G::Point: result.type = X3D_PARTICLE_POINT; break;
    case G::Quad: result.type = X3D_PARTICLE_QUAD; break;
    case G::Sprite: result.type = X3D_PARTICLE_SPRITE; break;
    case G::Triangle: result.type = X3D_PARTICLE_TRIANGLE; break;
    case G::Geometry: result.type = X3D_PARTICLE_GEOMETRY; break;
    }
    result.count = p.size();
    result.positions = floatsOf(p.positions);
    result.velocities = floatsOf(p.velocities);
    result.sizes = floatsOf(p.sizes);
    result.ages = floatsOf(p.ages);
    result.lifetimes = floatsOf(p.lifetimes);
    result.colors = floatsOf(p.colors);
    result.texcoords = floatsOf(p.texCoords);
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
    result = viewMesh(std::move(mesh)).release();
  });
}

x3d_status x3d_session_item_splats(const x3d_session *pointer, uint32_t id, x3d_splats **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto &item = checkedItem(session, id);
    require(item.mesh && item.mesh->splats.has_value(), X3D_ERR_ARGUMENT, "not a splat item");
    const auto &s = *item.mesh->splats;
    const std::size_t n = s.count();
    require(s.scales.size() == n && s.rotations.size() == n &&
                s.sh.size() == n * s.coefficientsPerSplat(),
            X3D_ERR_INTERNAL, "splat arrays disagree in length");
    auto &tree = session.splatTrees[item.mesh];
    if (!tree) tree = std::make_shared<SplatTree>();
    result = new x3d_splats{item.mesh, tree};
  });
}

x3d_status x3d_splats_view(const x3d_splats *pointer, x3d_splat_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &splats = required(pointer);
    const auto *hierarchy = splats.parents ? &splats.tree->of(*splats.mesh) : nullptr;
    const auto &s = hierarchy ? hierarchy->parents() : *splats.mesh->splats;
    result.count = s.count();
    result.scales = floatsOf(s.scales);
    result.rotations = floatsOf(s.rotations);
    result.opacities = floatsOf(s.opacities);
    result.sh_degree = s.shDegree;
    result.sh = floatsOf(s.sh);
    result.linear_color = s.linearColor;
    result.positions = floatsOf(hierarchy ? hierarchy->centres() : splats.mesh->positions);
    if (!hierarchy) return;
    result.extents = hierarchy->extents().data();
    result.reaches = hierarchy->reaches().data();
    result.leaves = hierarchy->leaves().data();
  });
}

x3d_status x3d_splats_parents(const x3d_splats *pointer, x3d_splats **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &source = required(pointer);
    require(!source.parents, X3D_ERR_ARGUMENT, "merged splats have no hierarchy");
    source.tree->of(*source.mesh);
    result = new x3d_splats{source.mesh, source.tree, true};
  });
}

x3d_status x3d_splats_lod_rows(const x3d_splat_lod *lod, const float *world, float out[24]) {
  return boundary([&] {
    require(out, X3D_ERR_ARGUMENT, "the output array is missing");
    const auto view = lodView(lod);
    x3d::runtime::Mat4 matrix = x3d::runtime::Mat4::identity();
    if (world) std::copy_n(world, 16, matrix.m.begin());
    const auto rows = runtime::extract::splatLodRows(matrix, view);
    out = std::copy(rows.depth.begin(), rows.depth.end(), out);
    for (const auto &side : rows.sides) out = std::copy(side.begin(), side.end(), out);
  });
}

x3d_status x3d_splats_cut(const x3d_splats *const *splats, const float *worlds, size_t count,
                          const x3d_splat_lod *lod, x3d_splats **out) {
  if (out && count <= PTRDIFF_MAX / sizeof *out) std::fill_n(out, count, nullptr);
  return boundary([&] {
    require(count <= UINT32_MAX && (!count || (splats && out)), X3D_ERR_ARGUMENT,
            "splats, their count or the output array is missing");
    const auto view = lodView(lod);
    std::vector<runtime::extract::SplatLodPlacement> placements(count);
    for (std::size_t i = 0; i < count; ++i) {
      const auto &source = required(splats[i]);
      require(!source.parents, X3D_ERR_ARGUMENT, "merged splats have no hierarchy");
      placements[i].mesh = source.mesh.get();
      placements[i].hierarchy = &source.tree->of(*source.mesh);
      if (worlds) std::copy_n(worlds + 16 * i, 16, placements[i].world.m.begin());
    }
    auto cut = runtime::extract::selectSplats(placements, view);
    std::vector<std::unique_ptr<x3d_splats>> results(count);
    for (std::size_t i = 0; i < count; ++i)
      results[i].reset(new x3d_splats{std::move(cut[i]), std::make_shared<SplatTree>()});
    for (std::size_t i = 0; i < count; ++i) out[i] = results[i].release();
  });
}

void x3d_splats_free(x3d_splats *splats) { delete splats; }

} // extern "C"
