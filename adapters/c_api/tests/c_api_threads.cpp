// The threading rules of docs/wiki/reference/c-api/calling-rules.md, exercised for
// ThreadSanitizer (the `tsan` preset). Without it this is a crash and deadlock check.
//
//   x3d_c_api_threads MODE THREADS PATH...
//
// PATH is a file or a directory searched for scenes (.x3d) or, in tiles mode,
// models (.gltf, .glb).
//
//   sessions  every thread runs its own session of each file, in the same order,
//             so that first uses of shared state meet
//   results   session threads hand owned results to threads that read and free them
//   roam      sessions move between threads, one call group at a time
//   busy      threads call into a session that ticks: X3D_ERR_BUSY or a clean answer
//   tiles     a tileset ticks while its selected documents run on other threads
//   race      breaks the rule for documents on purpose; ThreadSanitizer must report it

#include "x3d/x3d_c.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

std::atomic<std::uint64_t> checksum{0}; // keeps the reads below from being optimized out
std::atomic<unsigned> sessions{0}, ticks{0}, results{0}, busy{0}, failures{0};

void check(x3d_status status, const char *call) {
  if (status == X3D_OK) return;
  ++failures;
  std::fprintf(stderr, "%s: status %d: %s\n", call, int(status), x3d_last_error());
}

// Reads one byte in eight, which touches every word.
void readBytes(const void *data, std::size_t size) {
  if (!data) return;
  const auto *bytes = static_cast<const unsigned char *>(data);
  std::uint64_t sum = 0;
  for (std::size_t i = 0; i < size; i += 8) sum += bytes[i];
  checksum.fetch_add(sum, std::memory_order_relaxed);
}

template <class T> void readArray(const T *data, std::size_t count) { readBytes(data, count * sizeof(T)); }

std::string readFile(const fs::path &path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

const std::uint8_t *asBytes(const std::string &text) { return reinterpret_cast<const std::uint8_t *>(text.data()); }

// Runs jobs on its own threads. The destructor finishes what is queued.
class Pool {
public:
  explicit Pool(int threads) {
    for (int i = 0; i < threads; ++i) threads_.emplace_back([this] { run(); });
  }
  ~Pool() {
    {
      const std::lock_guard lock(mutex_);
      done_ = true;
    }
    wake_.notify_all();
    for (auto &thread : threads_) thread.join();
  }
  void add(std::function<void()> job) {
    {
      std::unique_lock lock(mutex_);
      room_.wait(lock, [this] { return jobs_.size() < 4000; });
      jobs_.push_back(std::move(job));
    }
    wake_.notify_one();
  }

private:
  void run() {
    for (;;) {
      std::function<void()> job;
      {
        std::unique_lock lock(mutex_);
        wake_.wait(lock, [this] { return done_ || !jobs_.empty(); });
        if (jobs_.empty()) return;
        job = std::move(jobs_.front());
        jobs_.pop_front();
      }
      room_.notify_one();
      job();
      ++results;
    }
  }

  std::mutex mutex_;
  std::condition_variable wake_, room_;
  std::deque<std::function<void()>> jobs_;
  bool done_ = false;
  std::vector<std::thread> threads_;
};

// ---- Owned results: read everything, then free.

void readTexture(const x3d_texture_data &texture) {
  for (std::size_t i = 0; i < texture.url_count; ++i) readBytes(texture.urls[i].data, texture.urls[i].size);
  if (texture.rgba)
    readBytes(texture.rgba, std::size_t(texture.width) * texture.height * 4 * std::max<std::size_t>(texture.depth, 1));
  if (texture.base_url) readBytes(texture.base_url, std::strlen(texture.base_url));
}

void consume(x3d_mesh *mesh) {
  x3d_mesh_data data{};
  if (x3d_mesh_view(mesh, &data, sizeof data) == X3D_OK) {
    const std::size_t n = data.vertex_count;
    readBytes(data.positions, n * 12);
    readBytes(data.normals, n * 12);
    readBytes(data.texcoords, n * 8);
    readBytes(data.colors, n * 16);
    readBytes(data.tangents, n * 16);
    readArray(data.indices, data.index_count);
    for (std::size_t set = 0; set < data.texcoord_set_count; ++set) {
      const float *texcoords = nullptr;
      if (x3d_mesh_texcoord_set_at(mesh, set, &texcoords) == X3D_OK) readBytes(texcoords, n * 8);
    }
  }
  x3d_mesh_free(mesh);
}

void consume(x3d_material *material) {
  x3d_material_data data{};
  if (x3d_material_view(material, &data, sizeof data) == X3D_OK) {
    x3d_texture_data texture{};
    for (std::size_t i = 0; x3d_material_texture_at(material, i, &texture, sizeof texture) == X3D_OK; ++i)
      readTexture(texture);
  }
  x3d_material_free(material);
}

void consume(x3d_particles *particles) {
  x3d_particle_data data{};
  if (x3d_particles_view(particles, &data, sizeof data) == X3D_OK) {
    readBytes(data.positions, data.count * 12);
    readBytes(data.velocities, data.count * 12);
    readBytes(data.ages, data.count * 4);
    readBytes(data.colors, data.count * 16);
  }
  x3d_particles_free(particles);
}

void consume(x3d_volume *volume) {
  x3d_volume_data data{};
  if (x3d_volume_view(volume, &data, sizeof data) == X3D_OK) {
    for (std::size_t i = 0; i < data.texture_count; ++i) {
      x3d_texture_data texture{};
      if (x3d_volume_texture_at(volume, i, &texture, sizeof texture) == X3D_OK) readTexture(texture);
    }
  }
  x3d_volume_free(volume);
}

void readSplats(const x3d_splats *splats, x3d_splat_data &data) {
  if (x3d_splats_view(splats, &data, sizeof data) != X3D_OK) return;
  readBytes(data.positions, data.count * 12);
  readBytes(data.scales, data.count * 12);
  readBytes(data.rotations, data.count * 16);
  readBytes(data.opacities, data.count * 4);
}

// The first cut of a payload builds the hierarchy that every handle then shares.
void consume(x3d_splats *splats) {
  x3d_splat_data data{};
  readSplats(splats, data);
  if (data.count) {
    x3d_splat_lod lod{};
    lod.struct_size = sizeof lod;
    lod.budget = 1000;
    lod.pixels = 2;
    lod.width = lod.height = 256;
    for (int i = 0; i < 4; ++i) lod.view[i * 5] = 1;
    lod.view[14] = -5;
    lod.projection[0] = lod.projection[5] = 1;
    lod.projection[10] = lod.projection[11] = -1;
    lod.projection[14] = -0.2f;
    const x3d_splats *in[] = {splats, splats};
    x3d_splats *cut[2]{};
    if (x3d_splats_cut(in, nullptr, 2, &lod, cut) == X3D_OK) {
      for (auto *part : cut) {
        if (!part) continue;
        readSplats(part, data);
        x3d_splats_free(part);
      }
    }
    x3d_splats *parents = nullptr;
    if (x3d_splats_parents(splats, &parents) == X3D_OK) {
      readSplats(parents, data);
      x3d_splats_free(parents);
    }
  }
  x3d_splats_free(splats);
}

void consume(x3d_skin *skin) {
  x3d_skin_data data{};
  if (x3d_skin_view(skin, &data, sizeof data) == X3D_OK) {
    readArray(data.corner_sources, data.vertex_count);
    readBytes(data.bind_positions, data.source_count * 12);
    readArray(data.influence_weights, data.influence_count);
  }
  x3d_skin_free(skin);
}

void consume(x3d_skin_pose *pose) {
  x3d_skin_pose_data data{};
  if (x3d_skin_pose_view(pose, &data, sizeof data) == X3D_OK) {
    readBytes(data.palette, data.joint_count * 64);
    readBytes(data.posed_positions, data.source_count * 12);
  }
  x3d_skin_pose_free(pose);
}

void consume(x3d_shader *shader) {
  x3d_shader_data data{};
  if (x3d_shader_view(shader, &data, sizeof data) == X3D_OK) {
    for (std::size_t i = 0; i < data.stage_count; ++i) {
      x3d_shader_stage_data stage{};
      if (x3d_shader_stage_at(shader, i, &stage, sizeof stage) == X3D_OK)
        readBytes(stage.source.data, stage.source.size);
    }
    for (std::size_t i = 0; i < data.field_count; ++i) {
      x3d_texture_data texture{};
      if (x3d_shader_field_texture_at(shader, i, 0, &texture, sizeof texture) == X3D_OK) readTexture(texture);
    }
  }
  x3d_shader_free(shader);
}

void consume(x3d_lights *lights) {
  std::size_t count = 0;
  if (x3d_lights_count(lights, &count) == X3D_OK) {
    for (std::size_t i = 0; i < count; ++i) {
      x3d_light_data light{};
      if (x3d_lights_at(lights, i, &light, sizeof light) == X3D_OK) readBytes(&light, sizeof light);
    }
  }
  x3d_lights_free(lights);
}

void consume(x3d_environment *environment) {
  for (std::size_t face = 0; face < 6; ++face) {
    x3d_texture_data texture{};
    if (x3d_environment_face(environment, face, &texture, sizeof texture) == X3D_OK) readTexture(texture);
  }
  x3d_environment_free(environment);
}

void consume(x3d_projectors *projectors) {
  std::size_t count = 0;
  if (x3d_projectors_count(projectors, &count) == X3D_OK) {
    for (std::size_t i = 0; i < count; ++i) {
      x3d_texture_data texture{};
      if (x3d_projectors_texture(projectors, i, &texture, sizeof texture) == X3D_OK) readTexture(texture);
    }
  }
  x3d_projectors_free(projectors);
}

void consume(x3d_delta *delta) {
  x3d_render_changes changes{};
  if (x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK) readArray(changes.added.data, changes.added.count);
  x3d_delta_free(delta);
}

void consume(x3d_field_value *value) {
  x3d_value view{};
  if (x3d_field_value_view(value, &view) == X3D_OK && view.type == X3D_MFVEC3F) readBytes(view.data, view.count * 12);
  x3d_field_value_free(value);
}

// ---- One host: files next to the scene, a fixed picture for every texture.

struct Host {
  fs::path directory;
};

x3d_resource_status fetch(void *user, const char *url, x3d_resource_kind, x3d_resource_reply *reply) {
  std::string name = url;
  if (name.starts_with("file://")) name.erase(0, 7);
  const auto path = static_cast<const Host *>(user)->directory / name;
  std::error_code error;
  if (name.empty() || !fs::is_regular_file(path, error)) return X3D_RESOURCE_STATUS_FAILED;
  const auto bytes = readFile(path);
  return x3d_resource_reply_data(reply, asBytes(bytes), bytes.size()) == X3D_OK ? X3D_RESOURCE_STATUS_READY
                                                                               : X3D_RESOURCE_STATUS_FAILED;
}

x3d_resource_status decode(void *, const char *, const char *, x3d_texture_pixels *out) {
  static const std::uint8_t pixels[4 * 4 * 4]{};
  out->rgba = pixels;
  out->width = out->height = 4;
  out->components = 4;
  return X3D_RESOURCE_STATUS_READY;
}

struct Destroy {
  void operator()(x3d_session *session) const { check(x3d_session_destroy(session), "x3d_session_destroy"); }
  void operator()(x3d_tileset *tileset) const { check(x3d_tileset_destroy(tileset), "x3d_tileset_destroy"); }
};
using Session = std::unique_ptr<x3d_session, Destroy>;

// `host` must outlive the session. `variant` spreads the optional work over the threads.
Session open(const fs::path &path, Host &host, unsigned variant) {
  host.directory = path.parent_path();
  const auto text = readFile(path);
  const auto directory = host.directory.string();
  x3d_load_options load{};
  load.struct_size = sizeof load;
  load.base_dir = directory.c_str();
  load.resource_handler = fetch;
  load.resource_user = &host;
  x3d_doc *document = nullptr;
  // Some suite scenes are files that a reader must refuse.
  if (x3d_doc_load_memory(asBytes(text), text.size(), &load, &document) != X3D_OK) return {};
  if (variant % 3 == 0) {
    x3d_diagnostics *diagnostics = nullptr;
    if (x3d_doc_validate(document, &diagnostics) == X3D_OK) x3d_diagnostics_free(diagnostics);
    x3d_buffer saved{};
    if (x3d_doc_write(document, X3D_ENCODING_CLASSIC, &saved) == X3D_OK) x3d_buffer_free(&saved);
  }
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.scripts = 1;
  options.interaction = X3D_INTERACTION_ALL;
  options.enable_audio = 1;
  options.resource_handler = fetch;
  options.resource_user = &host;
  options.texture_decoder = decode;
  options.physics_worker_threads = variant % 2 ? 2 : 0;
  options.script_call_budget_ms = 60000; // the sanitizer slows Scripts down
  x3d_session *session = nullptr;
  if (const auto status = x3d_session_create(&document, &options, &session); status != X3D_OK) {
    check(status, "x3d_session_create");
    x3d_doc_free(document);
    return {};
  }
  ++sessions;
  return Session(session);
}

// Where owned results go: read at once, or on the pool's threads.
struct Sink {
  Pool *pool = nullptr;
  template <class T> void operator()(T *result) const {
    if (pool) pool->add([result] { consume(result); });
    else consume(result);
  }
};

void readItem(x3d_session *s, std::uint32_t id, const Sink &sink) {
  const auto take = [&](auto call, auto *result) {
    if (call(s, id, &result) == X3D_OK) sink(result);
  };
  take(x3d_session_item_mesh, static_cast<x3d_mesh *>(nullptr));
  take(x3d_session_item_deformed_mesh, static_cast<x3d_mesh *>(nullptr));
  take(x3d_session_item_material, static_cast<x3d_material *>(nullptr));
  take(x3d_session_item_particles, static_cast<x3d_particles *>(nullptr));
  take(x3d_session_item_volume, static_cast<x3d_volume *>(nullptr));
  take(x3d_session_item_splats, static_cast<x3d_splats *>(nullptr));
  take(x3d_session_item_splats, static_cast<x3d_splats *>(nullptr)); // two handles of one payload
  take(x3d_session_item_skin, static_cast<x3d_skin *>(nullptr));
  take(x3d_session_item_skin_pose, static_cast<x3d_skin_pose *>(nullptr));
  take(x3d_session_item_shader, static_cast<x3d_shader *>(nullptr));
}

// Reads the fields of the first root nodes and writes some back.
void readFields(x3d_session *s, int frame, const Sink &sink) {
  std::size_t roots = 0;
  if (x3d_session_child_count(s, nullptr, nullptr, &roots) != X3D_OK) return;
  for (std::size_t i = 0; i < std::min<std::size_t>(roots, 8); ++i) {
    const x3d_node *node = nullptr;
    std::size_t fields = 0;
    if (x3d_session_child_at(s, nullptr, nullptr, i, &node) != X3D_OK || !node) continue;
    if (x3d_session_field_count(s, node, &fields) != X3D_OK) continue;
    for (std::size_t f = 0; f < fields; ++f) {
      x3d_field_desc field{};
      x3d_field_value *value = nullptr;
      x3d_value view{};
      if (x3d_session_field_at(s, node, f, &field, sizeof field) != X3D_OK) continue;
      if (x3d_session_get_field(s, node, field.name, &value) != X3D_OK) continue;
      if ((frame + f) % 7 == 0 && x3d_field_value_view(value, &view) == X3D_OK)
        (void)x3d_session_set_field(s, node, field.name, &view); // read-only fields refuse
      sink(value);
    }
  }
}

const char kAdded[] =
    "<Transform translation='1 2 3'><Shape><Appearance><Material/></Appearance>"
    "<IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet></Shape>"
    "<Shape><Text string='\"hi\"'/></Shape></Transform>";

// A frame as a host runs it: tick, sound, an edit now and then, and the whole render feed.
void runFrame(x3d_session *s, int frame, unsigned variant, Pool *pool) {
  const Sink sink{pool};
  check(x3d_session_tick(s, 1000 + frame * 0.11), "x3d_session_tick");
  ++ticks;
  float audio[2 * 256];
  if (x3d_session_render_audio(s, audio, 256, 2, 44100) == X3D_OK) readBytes(audio, sizeof audio);
  if (frame == 1) {
    const x3d_node *made[1]{};
    std::size_t count = 0;
    if (x3d_session_create_nodes(s, kAdded, made, 1, &count) == X3D_OK)
      check(x3d_session_insert(s, nullptr, nullptr, 0, made[0]), "x3d_session_insert");
  }
  if (frame == 4) (void)x3d_session_remove(s, nullptr, nullptr, 0); // an empty scene refuses

  x3d_delta *delta = nullptr;
  const auto feed = frame % 5 == 4 ? x3d_session_snapshot : x3d_session_delta;
  check(feed(s, X3D_VIEW_NONE, &delta), "x3d_session_delta");
  if (delta) sink(delta);
  std::size_t count = 0;
  (void)x3d_session_item_order(s, nullptr, 0, &count);
  std::vector<std::uint32_t> items(count);
  if (count) check(x3d_session_item_order(s, items.data(), items.size(), &count), "x3d_session_item_order");
  if (items.size() > 40) items.resize(40);
  for (const auto id : items) readItem(s, id, sink);

  if (x3d_lights *lights = nullptr; x3d_session_lights(s, &lights) == X3D_OK) sink(lights);
  if (x3d_environment *sky = nullptr; x3d_session_environment(s, &sky) == X3D_OK) sink(sky);
  if (x3d_projectors *projectors = nullptr; x3d_session_projectors(s, &projectors) == X3D_OK) sink(projectors);
  if (x3d_environment_lights *lights = nullptr; x3d_session_environment_lights(s, &lights) == X3D_OK)
    x3d_environment_lights_free(lights);

  x3d_pick_query query{};
  query.struct_size = sizeof query;
  query.source = X3D_PICK_RAY;
  query.ray.origin[2] = 10;
  query.ray.direction[2] = -1;
  std::size_t hits = 0;
  (void)x3d_session_pick(s, X3D_VIEW_NONE, &query, nullptr, sizeof(x3d_pick_hit), 0, &hits);
  readFields(s, frame, sink);
  if (frame == 3 && variant % 2) {
    x3d_buffer glb{};
    if (x3d_session_write_glb(s, nullptr, &glb) == X3D_OK) x3d_buffer_free(&glb);
  }
  x3d_buffer log{};
  if (x3d_session_script_log(s, &log) == X3D_OK) x3d_buffer_free(&log);
}

// ---- The modes.

using Files = std::vector<fs::path>;

template <class Body> void onThreads(int threads, Body body) {
  std::vector<std::thread> running;
  for (int k = 0; k < threads; ++k) running.emplace_back(body, unsigned(k));
  for (auto &thread : running) thread.join();
}

void runSessions(const Files &files, int threads) {
  onThreads(threads, [&](unsigned k) {
    for (std::size_t i = 0; i < files.size(); ++i) {
      Host host;
      const auto session = open(files[i], host, unsigned(i) + k);
      for (int frame = 0; session && frame < 6; ++frame) runFrame(session.get(), frame, k, nullptr);
    }
  });
}

void runResults(const Files &files, int threads) {
  Pool pool(2);
  std::atomic<std::size_t> next{0};
  onThreads(threads, [&](unsigned k) {
    for (std::size_t i; (i = next++) < files.size();) {
      Host host;
      const auto session = open(files[i], host, unsigned(i) + k);
      for (int frame = 0; session && frame < 6; ++frame) runFrame(session.get(), frame, k, &pool);
    }
  });
}

void runRoam(const Files &files, int threads) {
  struct Slot {
    std::mutex mutex;
    Host host;
    Session session;
    int frame = 0;
  };
  Pool pool(1);
  std::vector<Slot> slots(static_cast<std::size_t>(threads));
  std::atomic<std::size_t> next{0};
  onThreads(threads + 1, [&](unsigned k) {
    std::mt19937 random(k);
    while (next < files.size()) {
      auto &slot = slots[random() % slots.size()];
      const std::unique_lock lock(slot.mutex, std::try_to_lock);
      if (!lock) {
        std::this_thread::yield();
      } else if (slot.session && slot.frame < 6) {
        runFrame(slot.session.get(), slot.frame++, k, &pool);
      } else if (const std::size_t i = next++; i < files.size()) {
        slot.session.reset();
        slot.frame = 0;
        slot.session = open(files[i], slot.host, unsigned(i));
      }
    }
  });
}

void runBusy(const Files &files, int threads) {
  for (const auto &file : files) {
    Host host;
    const auto session = open(file, host, 1);
    if (!session) continue;
    std::atomic<bool> stop{false};
    std::thread callers([&] {
      onThreads(threads, [&](unsigned) {
        while (!stop) {
          std::size_t count = 0;
          const auto status = x3d_session_item_count(session.get(), &count);
          if (status == X3D_ERR_BUSY) ++busy;
          else check(status, "x3d_session_item_count");
          std::this_thread::yield();
        }
      });
    });
    for (int frame = 0; frame < 6; ++frame) {
      // The callers can hold the session too.
      while (x3d_session_tick(session.get(), frame * 0.1) == X3D_ERR_BUSY) std::this_thread::yield();
      ++ticks;
    }
    stop = true;
    callers.join();
  }
}

void runTiles(const Files &files, int threads) {
  constexpr std::size_t kTiles = 12;
  for (std::size_t start = 0; start < files.size(); start += kTiles) {
    Host host;
    const std::string box = "\"boundingVolume\":{\"box\":[0,0,0,50,0,0,0,50,0,0,0,50]}";
    std::string children;
    for (std::size_t i = start; i < std::min(files.size(), start + kTiles); ++i)
      children += (children.empty() ? "" : ",") + ("{" + box) + ",\"geometricError\":0,\"content\":{\"uri\":\"" +
                  fs::absolute(files[i]).generic_string() + "\"}}";
    const std::string json = "{\"asset\":{\"version\":\"1.1\"},\"geometricError\":1000,\"root\":{" + box +
                             ",\"geometricError\":500,\"refine\":\"ADD\",\"children\":[" + children + "]}}";
    x3d_tileset_options options{};
    options.struct_size = sizeof options;
    options.asset_handler = fetch;
    options.asset_user = &host;
    x3d_tileset *created = nullptr;
    check(x3d_tileset_create(asBytes(json), json.size(), "tileset.json", &options, &created), "x3d_tileset_create");
    if (!created) return;
    const std::unique_ptr<x3d_tileset, Destroy> tileset(created);
    Pool pool(threads);
    for (int frame = 0; frame < 6; ++frame) {
      x3d_tile_view view{};
      view.struct_size = sizeof view;
      view.eye[2] = 20 + frame;
      view.vertical_fov = 0.8;
      view.height_pixels = 1000;
      x3d_tile_selection *raw = nullptr;
      check(x3d_tileset_tick(tileset.get(), &view, 1, 1, &raw), "x3d_tileset_tick");
      if (!raw) continue;
      const std::shared_ptr<x3d_tile_selection> selection(raw, x3d_tile_selection_free);
      std::size_t count = 0;
      check(x3d_tile_selection_count(raw, &count), "x3d_tile_selection_count");
      for (std::size_t i = 0; i < 2 * count; ++i) { // two threads per document
        pool.add([selection, i, count, frame] {
          x3d_doc *document = nullptr;
          check(x3d_tile_selection_document(selection.get(), i % count, &document), "x3d_tile_selection_document");
          if (!document) return;
          x3d_session_options session{};
          session.struct_size = sizeof session;
          x3d_session *made = nullptr;
          check(x3d_session_create(&document, &session, &made), "x3d_session_create");
          if (!made) return x3d_doc_free(document);
          ++sessions;
          const Session owned(made);
          runFrame(made, frame, 0, nullptr);
        });
      }
    }
  }
}

void runRace() {
  const std::string text = "<X3D><Scene><Transform DEF='A'/><Transform DEF='B'/></Scene></X3D>";
  x3d_doc *document = nullptr;
  check(x3d_doc_load_memory(asBytes(text), text.size(), nullptr, &document), "x3d_doc_load_memory");
  if (!document) return;
  onThreads(2, [&](unsigned k) {
    for (int i = 0; i < 50; ++i) {
      x3d_doc_node *node = nullptr;
      (void)x3d_doc_find_def(document, k ? "A" : "B", &node);
    }
  });
  x3d_doc_free(document);
}

Files findFiles(char **first, char **last, bool models) {
  const auto wanted = [&](const fs::path &path) {
    const auto extension = path.extension();
    return models ? extension == ".gltf" || extension == ".glb" : extension == ".x3d";
  };
  Files files;
  for (; first != last; ++first) {
    if (!fs::is_directory(*first)) {
      files.emplace_back(*first);
      continue;
    }
    for (const auto &entry : fs::recursive_directory_iterator(*first))
      if (entry.is_regular_file() && wanted(entry.path())) files.push_back(entry.path());
  }
  std::sort(files.begin(), files.end());
  return files;
}

} // namespace

int main(int argc, char **argv) {
  const std::string_view mode = argc > 1 ? argv[1] : "";
  const int threads = argc > 2 ? std::atoi(argv[2]) : 0;
  if (mode == "race") {
    runRace();
    return failures != 0;
  }
  const auto files = threads > 0 ? findFiles(argv + 3, argv + argc, mode == "tiles") : Files{};
  if (mode == "sessions") runSessions(files, threads);
  else if (mode == "results") runResults(files, threads);
  else if (mode == "roam") runRoam(files, threads);
  else if (mode == "busy") runBusy(files, threads);
  else if (mode == "tiles") runTiles(files, threads);
  if (sessions == 0) {
    std::fprintf(stderr, "usage: x3d_c_api_threads sessions|results|roam|busy|tiles|race THREADS PATH...\n"
                         "No session ran.\n");
    return 2;
  }
  std::printf("%s: %zu files, %u sessions, %u ticks, %u results on other threads, %u busy, %u failures\n",
              argv[1], files.size(), sessions.load(), ticks.load(), results.load(), busy.load(), failures.load());
  return failures != 0;
}
