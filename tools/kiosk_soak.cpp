// kiosk_soak — one long session that uses everything a museum kiosk does at once.
//
//   x3d_kiosk_soak [--ticks N] [--leak BYTES]
//
// The program is a host of the C library, through its public header alone. A
// "visit" of 600 ticks at 30 Hz is one iteration, and N (default 300,000) is
// rounded up to whole visits. During a visit
//   - an Inline, a texture and the music reload by autoRefresh, with answers
//     that come late, and with an outage in which every fetch fails
//   - the exhibit's Inline goes through four files: an animation, a physics
//     scene, a Script with PROTO instances, and particles with an audio graph
//   - a tablet edits the scene over X3DRC: it inserts, changes, removes and puts
//     back nodes, writes fields and watches a falling body. A second client
//     logs in and leaves
//   - Jolt drops four bodies (in a library with physics), and the host pulls every tick's sound
//   - a visitor touches a button that a Script counts, and the host inserts and
//     removes nodes of its own
//
// The host keeps the live items as a renderer would, from the deltas alone. A
// visit ends as it began, and then these must hold:
//   - each delta named only ids that were live, and added only ids that were not
//   - the items that the deltas left equal the ones of a fresh snapshot
//   - as many items are live as after the other visits, and the ids stay small
//   - the handles of nodes that stayed are the same, and those of nodes that
//     left report ERR_DETACHED
//   - no file descriptor or thread is left over
//   - over the run, neither the heap nor the resident set keeps growing
//     (soak_memory.hpp), apart from what a session keeps for its host by
//     contract: a handle of each node asked for, and each load warning. The
//     first 60 visits, in which the tables of a session fill, do not count, and
//     a run of fewer than 120 does not judge the memory. A run that seems to
//     grow goes on for four times as long
// --leak drops BYTES per tick, to show that the check can fail.
//
// Exit code: 0 clean, 1 a leak or a broken rule, 2 usage.

#include "soak_memory.hpp"
#include "x3d/x3d_c.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

constexpr long kVisit = 600; // ticks
constexpr double kRate = 30;
constexpr int kPixel = 60; // how much brighter the picture is in each quarter of a visit
constexpr float kSampleRate = 8000;
constexpr const char *kToken = "kiosk-soak-token-0123456789abcdef";

[[noreturn]] void fail(const std::string &what) { throw std::runtime_error(what); }

void ok(x3d_status status, const char *call) {
  if (status != X3D_OK) fail(std::string(call) + ": status " + std::to_string(status) + ", " + x3d_last_error());
}
#define OK(call) ok(call, #call)

void expect(bool holds, const std::string &what) {
  if (!holds) fail(what);
}

// ---- The scene and its files ----

const char kScene[] = R"(<X3D profile='Full' version='4.1'><head>
<component name='EnvironmentalEffects' level='4'/><component name='ParticleSystems' level='3'/>
<component name='RigidBodyPhysics' level='2'/><component name='Sound' level='3'/><component name='Text' level='1'/>
</head><Scene>
<Viewpoint DEF='Home' position='0 2 14'/><NavigationInfo type='"NONE"'/><Background skyColor='0.1 0.1 0.2'/>
<PointLight DEF='Lamp' location='0 8 4' radius='100'/>
<Shape DEF='Floor'><Appearance><Material/></Appearance><Box size='20 0.1 20'/></Shape>
<Transform translation='-6 3 0'><Shape><Appearance><Material/>
  <ImageTexture DEF='Poster' url='"poster.png"' autoRefresh='3' autoRefreshTimeLimit='0'/></Appearance><Box/></Shape></Transform>
<Transform translation='0 6 0'><Shape><Appearance><Material/></Appearance><Text DEF='Title' string='"Welcome"'/></Shape></Transform>
<Transform translation='6 3 0'><Inline DEF='News' url='"news.x3d"' autoRefresh='4' autoRefreshTimeLimit='0'/></Transform>
<Inline DEF='Exhibit' url='"exhibit0.x3d"'/>
<Sound maxFront='100' maxBack='100' minFront='50' minBack='50'><AudioClip DEF='Music' url='"music.wav"' loop='true' autoRefresh='7' autoRefreshTimeLimit='0'/></Sound>
<Group DEF='Guest'/>
<Transform translation='0 1 6'><Shape><Appearance><Material/></Appearance><Box size='1 1 1'/></Shape><TouchSensor DEF='Button'/></Transform>
<Script DEF='Counter'><field name='touch' type='SFTime' accessType='inputOnly'/>
  <field name='count' type='SFInt32' accessType='inputOutput' value='0'/><field name='label' type='MFString' accessType='outputOnly'/>
<![CDATA[ecmascript:
function touch(t) { count = count + 1; label = new MFString('Visit ' + count % 10); }]]></Script>
<ROUTE fromNode='Button' fromField='touchTime' toNode='Counter' toField='touch'/>
<ROUTE fromNode='Counter' fromField='label' toNode='Title' toField='string'/>
<RigidBodyCollection DEF='Pit'>
  <RigidBody containerField='bodies' fixed='true' position='0 -0.45 0'><CollidableShape containerField='geometry'>
    <Shape containerField='shape'><Box size='20 1 20'/></Shape></CollidableShape></RigidBody>
  @BODIES@</RigidBodyCollection>
@BALLS@</Scene></X3D>)";

std::string sceneText() {
  std::string text = kScene, bodies, balls;
  for (int i = 0; i < 4; ++i) {
    const std::string n = std::to_string(i);
    bodies += "<RigidBody DEF='Body" + n + "' containerField='bodies' position='" + n + " 4 -3'><CollidableShape containerField='geometry'>"
              "<Shape containerField='shape'><Sphere radius='0.4'/></Shape></CollidableShape></RigidBody>";
    balls += "<Transform DEF='Ball" + n + "'><Shape><Appearance><Material/></Appearance><Sphere radius='0.4'/></Shape></Transform>"
             "<ROUTE fromNode='Body" + n + "' fromField='position' toNode='Ball" + n + "' toField='translation'/>";
  }
  text.replace(text.find("@BODIES@"), 8, bodies);
  text.replace(text.find("@BALLS@"), 7, balls);
  return text;
}

std::string file(const std::string &body) {
  return "<X3D profile='Full' version='4.1'><Scene>" + body + "</Scene></X3D>";
}

const std::string kExhibits[] = {
    file(R"(<Viewpoint description='Look'/><TimeSensor DEF='T' loop='true' cycleInterval='3'/>
      <Transform DEF='Piece'><Shape><Appearance><Material/></Appearance><Cone/></Shape></Transform>
      <PositionInterpolator DEF='P' key='0 0.5 1' keyValue='0 2 0 1 2 0 0 2 0'/><Inline url='"part.x3d"'/>
      <ROUTE fromNode='T' fromField='fraction_changed' toNode='P' toField='set_fraction'/>
      <ROUTE fromNode='P' fromField='value_changed' toNode='Piece' toField='translation'/>)"),
    file(R"(<Transform DEF='Piece'><Shape><Appearance><Material/></Appearance><Box/></Shape></Transform>
      <RigidBodyCollection><RigidBody DEF='B' containerField='bodies' position='-3 5 0'><CollidableShape containerField='geometry'>
      <Shape containerField='shape'><Box/></Shape></CollidableShape></RigidBody></RigidBodyCollection>
      <ROUTE fromNode='B' fromField='position' toNode='Piece' toField='translation'/>)"),
    file(R"(<ProtoDeclare name='Stand'><ProtoInterface><field name='at' type='SFVec3f' accessType='inputOutput' value='0 0 0'/>
      </ProtoInterface><ProtoBody><Transform><IS><connect nodeField='translation' protoField='at'/></IS>
      <Shape><Appearance><Material/></Appearance><Cylinder/></Shape></Transform></ProtoBody></ProtoDeclare>
      <Group DEF='Piece'><ProtoInstance name='Stand'/><ProtoInstance name='Stand'><fieldValue name='at' value='2 0 0'/></ProtoInstance></Group>
      <TimeSensor DEF='T' loop='true'/><Group DEF='Made'/>
      <Script DEF='S' directOutput='true'><field name='tick' type='SFTime' accessType='inputOnly'/>
      <field name='made' type='SFNode' accessType='initializeOnly'><Group USE='Made'/></field><![CDATA[ecmascript:
      var n = 0;
      function tick(t) { if (++n % 10 == 0) made.children = n % 20 ? new MFNode(new SFNode(
        'Transform { translation 0 3 0 children Shape { appearance Appearance { material Material {} } geometry Sphere {} } }')) : new MFNode(); }
      ]]></Script><ROUTE fromNode='T' fromField='time' toNode='S' toField='tick'/>)"),
    file(R"(<Group DEF='Piece'/><ParticleSystem maxParticles='60' particleLifetime='1'><PointEmitter speed='1'/>
      <Appearance><Material/></Appearance></ParticleSystem><AudioDestination><Gain gain='0.1'><OscillatorSource loop='true'/></Gain></AudioDestination>)"),
};
const std::string kPart = file("<Transform translation='3 1 0'><Shape><Appearance><Material/></Appearance><Box size='0.5 0.5 0.5'/></Shape></Transform>");

/// The news as they are during `quarter` of a visit: the last is the one that a visit ends with.
std::string news(long quarter) {
  std::string shapes;
  for (long i = 0; i <= quarter; ++i)
    shapes += "<Transform translation='0 " + std::to_string(i) + " 0'><Shape><Appearance><Material diffuseColor='" +
              (quarter % 2 ? "1 0 0" : "0 1 0") + "'/></Appearance><Text string='\"news " + std::to_string(i) + "\"'/></Shape></Transform>";
  return file(shapes);
}

std::string music() { // half a second of a 440 Hz tone, 16-bit mono WAV
  const std::uint32_t rate = std::uint32_t(kSampleRate), bytes = rate;
  std::string wav = "RIFF";
  const auto put = [&](std::uint32_t value, int size) {
    for (int i = 0; i < size; ++i) wav += char(value >> (8 * i) & 0xFF);
  };
  put(36 + bytes, 4);
  wav += "WAVEfmt ";
  put(16, 4), put(1, 2), put(1, 2), put(rate, 4), put(rate * 2, 4), put(2, 2), put(16, 2);
  wav += "data";
  put(bytes, 4);
  for (std::uint32_t i = 0; i < bytes / 2; ++i)
    put(std::uint32_t(std::int32_t(8000 * std::sin(i * 440 * 2 * 3.14159265 / rate))) & 0xFFFF, 2);
  return wav;
}

// ---- The host's network ----

struct Network {
  long phase = 0; // the tick of the visit
  long answered = 0, late = 0, failed = 0;
  std::map<std::string, std::uint64_t> newest; // by file: the last refresh asked for
  const std::string tone = music();
  std::uint8_t pixels[2 * 2 * 4] = {};

  bool down() const { return phase >= 200 && phase < 300; }

  /// The host's cache: a refresh makes it fetch again, which takes until the next question.
  x3d_resource_status answer(const std::string &name, std::uint64_t refresh) {
    auto &known = newest[name];
    if (refresh > known) {
      known = refresh;
      ++late;
      return X3D_RESOURCE_STATUS_PENDING;
    }
    if (refresh && down()) {
      ++failed;
      return X3D_RESOURCE_STATUS_FAILED;
    }
    ++answered;
    return X3D_RESOURCE_STATUS_READY;
  }

  static x3d_resource_status resource(void *user, const char *url, x3d_resource_kind, x3d_resource_reply *reply) {
    auto &self = *static_cast<Network *>(user);
    const std::string path = url, name = path.substr(path.rfind('/') + 1);
    std::uint64_t refresh = 0;
    x3d_resource_reply_refresh(reply, &refresh);
    if (const auto status = self.answer(name, refresh); status != X3D_RESOURCE_STATUS_READY) return status;
    std::string bytes;
    if (name == "news.x3d") bytes = news(self.phase / (kVisit / 4));
    else if (name == "part.x3d") bytes = kPart;
    else if (name == "music.wav") bytes = self.tone;
    else if (name.rfind("exhibit", 0) == 0) bytes = kExhibits[std::size_t(name[7] - '0') % std::size(kExhibits)];
    else return X3D_RESOURCE_STATUS_FAILED;
    const auto *data = reinterpret_cast<const std::uint8_t *>(bytes.data());
    return x3d_resource_reply_data(reply, data, bytes.size()) == X3D_OK ? X3D_RESOURCE_STATUS_READY : X3D_RESOURCE_STATUS_FAILED;
  }

  static x3d_resource_status texture(void *user, const char *url, const char *, x3d_texture_pixels *out) {
    auto &self = *static_cast<Network *>(user);
    if (const auto status = self.answer(url, out->refresh); status != X3D_RESOURCE_STATUS_READY) return status;
    std::fill(std::begin(self.pixels), std::end(self.pixels), std::uint8_t(self.phase / (kVisit / 4) * kPixel));
    out->rgba = self.pixels;
    out->width = out->height = 2;
    out->components = 3;
    return X3D_RESOURCE_STATUS_READY;
  }
};

// ---- What a renderer keeps ----

struct Item {
  float transform[16] = {};
  x3d_item_info info{};
  std::size_t vertices = 0;
  float diffuse[3] = {};
  int pixel = -1; // of the first texture

  /// Text that two items share when they look the same, whatever their ids.
  std::string text() const {
    std::string out = std::to_string(info.kind) + " layer " + std::to_string(info.layer) + " at";
    char number[32];
    const auto add = [&](const float *values, int count) {
      for (int i = 0; i < count; ++i) out += (std::snprintf(number, sizeof number, " %.6g", double(values[i])), number);
    };
    add(transform, 16);
    if (info.kind != X3D_ITEM_KIND_PARTICLES) { // their mesh and bounds are those of each tick
      out += " box", add(info.bounds.min, 3), add(info.bounds.max, 3);
      out += " vertices " + std::to_string(vertices);
    }
    out += " colour", add(diffuse, 3);
    return out + " pixel " + std::to_string(pixel);
  }
};

class Feed {
public:
  explicit Feed(x3d_session *session) : session_(session) {}

  void follow() {
    x3d_delta *delta = nullptr;
    OK(x3d_session_delta(session_, X3D_VIEW_NONE, &delta));
    const std::unique_ptr<x3d_delta, void (*)(x3d_delta *)> owner(delta, x3d_delta_free);
    x3d_render_changes changes{};
    OK(x3d_delta_view(delta, &changes, sizeof changes));
    expect(!changes.truncated, "a delta was truncated");
    replacements += changes.replacement != X3D_REPLACEMENT_NONE;
    for (const auto id : ids(changes.removed)) expect(items_.erase(id) == 1, "a delta removed an id that is not live");
    for (const auto id : ids(changes.added)) {
      expect(items_.try_emplace(id).second, "a delta added an id that is live");
      highest = std::max(highest, id);
      readTransform(id), readGeometry(id), readMaterial(id);
    }
    for (const auto id : ids(changes.updated_transform)) readTransform(id);
    for (const auto id : ids(changes.updated_geometry)) readGeometry(id);
    for (const auto id : ids(changes.updated_material)) readMaterial(id);
    std::size_t count = 0;
    OK(x3d_session_item_count(session_, &count));
    expect(count == items_.size(), "the session has " + std::to_string(count) + " items, the deltas left " +
                                       std::to_string(items_.size()));
    peak = std::max(peak, count);
  }

  /// Compares what the deltas left with a fresh snapshot, and goes on from that.
  void compare() {
    const auto followed = sorted();
    x3d_delta *delta = nullptr;
    OK(x3d_session_snapshot(session_, X3D_VIEW_NONE, &delta));
    const std::unique_ptr<x3d_delta, void (*)(x3d_delta *)> owner(delta, x3d_delta_free);
    x3d_render_changes changes{};
    OK(x3d_delta_view(delta, &changes, sizeof changes));
    items_.clear();
    for (const auto id : ids(changes.added)) {
      items_.try_emplace(id);
      readTransform(id), readGeometry(id), readMaterial(id);
    }
    const auto fresh = sorted();
    std::vector<std::string> stale, missing;
    std::set_difference(followed.begin(), followed.end(), fresh.begin(), fresh.end(), std::back_inserter(stale));
    std::set_difference(fresh.begin(), fresh.end(), followed.begin(), followed.end(), std::back_inserter(missing));
    if (stale.empty() && missing.empty()) return;
    std::string what = "the deltas left other items than a snapshot has";
    for (const auto &item : stale) what += "\n  deltas:   " + item;
    for (const auto &item : missing) what += "\n  snapshot: " + item;
    fail(what);
  }

  std::size_t size() const { return items_.size(); }
  bool shows(int pixel) const {
    return std::any_of(items_.begin(), items_.end(), [&](const auto &entry) { return entry.second.pixel == pixel; });
  }
  bool live(std::uint32_t id) const { return items_.count(id) == 1; }

  std::uint32_t highest = 0;
  std::size_t peak = 0;
  long replacements = 0;

private:
  static std::vector<std::uint32_t> ids(const x3d_item_ids &list) { return {list.data, list.data + list.count}; }

  Item &at(std::uint32_t id) {
    const auto found = items_.find(id);
    expect(found != items_.end(), "a delta updated an id that is not live");
    return found->second;
  }
  void readTransform(std::uint32_t id) { OK(x3d_session_item_transform(session_, id, at(id).transform)); }
  void readGeometry(std::uint32_t id) {
    auto &item = at(id);
    OK(x3d_session_item_info(session_, id, &item.info, sizeof item.info));
    if (item.info.kind != X3D_ITEM_KIND_MESH) return;
    x3d_mesh *mesh = nullptr;
    OK(x3d_session_item_mesh(session_, id, &mesh));
    x3d_mesh_data data{};
    const auto status = x3d_mesh_view(mesh, &data, sizeof data);
    x3d_mesh_free(mesh);
    ok(status, "x3d_mesh_view");
    item.vertices = data.vertex_count;
  }
  void readMaterial(std::uint32_t id) {
    auto &item = at(id);
    x3d_material *material = nullptr;
    OK(x3d_session_item_material(session_, id, &material));
    const std::unique_ptr<x3d_material, void (*)(x3d_material *)> owner(material, x3d_material_free);
    x3d_material_data data{};
    OK(x3d_material_view(material, &data, sizeof data));
    std::copy(std::begin(data.diffuse), std::end(data.diffuse), item.diffuse);
    item.pixel = -1;
    if (!data.texture_count) return;
    x3d_texture_data texture{};
    OK(x3d_material_texture_at(material, 0, &texture, sizeof texture));
    if (texture.rgba) item.pixel = texture.rgba[0];
  }
  std::vector<std::string> sorted() const {
    std::vector<std::string> out;
    for (const auto &[id, item] : items_) out.push_back(item.text());
    std::sort(out.begin(), out.end());
    return out;
  }

  x3d_session *session_;
  std::map<std::uint32_t, Item> items_;
};

// ---- An X3DRC client ----

/// The string member `key` of a message, from `start` on; empty without one.
std::string member(const std::string &message, const std::string &key, std::size_t start = 0) {
  const std::string opening = "\"" + key + "\":\"";
  const auto at = message.find(opening, start);
  if (at == std::string::npos) return {};
  const auto from = at + opening.size();
  return message.substr(from, message.find('"', from) - from);
}

/// A WebSocket that never waits: the host ticks between a question and its answer.
class Tablet {
public:
  explicit Tablet(std::uint16_t port) : socket_(::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0)) {
    expect(socket_ >= 0, "no socket");
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    expect(::connect(socket_, reinterpret_cast<const sockaddr *>(&address), sizeof address) == 0, "X3DRC does not accept");
    const int on = 1;
    ::setsockopt(socket_, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
    write("GET /x3drc HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
          "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Protocol: x3drc.0\r\n\r\n");
  }
  ~Tablet() { ::close(socket_); }
  Tablet(const Tablet &) = delete;
  Tablet &operator=(const Tablet &) = delete;

  long ask(const std::string &method, const std::string &params) {
    const std::string text = "{\"jsonrpc\":\"2.0\",\"id\":" + std::to_string(++id_) + ",\"method\":\"" + method +
                             "\",\"params\":" + params + "}";
    std::string frame(1, char(0x81));
    if (text.size() < 126) frame += char(0x80 | text.size());
    else frame += {char(0x80 | 126), char(text.size() >> 8), char(text.size() & 0xFF)};
    frame.append(4, '\0'); // a mask of zeros leaves the text as it is
    write(frame + text);
    return id_;
  }

  /// The messages that have arrived.
  std::vector<std::string> read() {
    char block[16384];
    for (ssize_t n; (n = ::recv(socket_, block, sizeof block, MSG_DONTWAIT)) != -1;) {
      expect(n != 0, "X3DRC closed the connection");
      received_.append(block, std::size_t(n));
    }
    expect(errno == EAGAIN || errno == EINTR, "the X3DRC connection broke");
    if (!open_) {
      const auto end = received_.find("\r\n\r\n");
      if (end == std::string::npos) return {};
      expect(received_.find(" 101 ") < end, "X3DRC refused the upgrade");
      received_.erase(0, end + 4);
      open_ = true;
    }
    std::vector<std::string> messages;
    std::size_t at = 0;
    const auto byte = [&](std::size_t i) { return std::size_t(static_cast<unsigned char>(received_[at + i])); };
    while (received_.size() - at >= 2) {
      std::size_t head = 2, size = byte(1);
      if (size >= 126) {
        const std::size_t wide = size == 126 ? 2 : 8;
        head += wide;
        if (received_.size() - at < head) break;
        size = 0;
        for (std::size_t i = 2; i < head; ++i) size = size << 8 | byte(i);
      }
      if (received_.size() - at < head + size) break;
      expect(byte(0) == 0x81, "X3DRC sent another frame than a whole text: " + std::to_string(byte(0)) + " " +
                                  received_.substr(at + head, size));
      messages.push_back(received_.substr(at + head, size));
      at += head + size;
    }
    received_.erase(0, at);
    return messages;
  }

private:
  void write(const std::string &bytes) {
    expect(::send(socket_, bytes.data(), bytes.size(), MSG_NOSIGNAL) == ssize_t(bytes.size()), "X3DRC takes no more bytes");
  }

  int socket_;
  bool open_ = false;
  long id_ = 0;
  std::string received_;
};

// ---- The kiosk ----

class Kiosk {
public:
  explicit Kiosk(bool physics) : physics_(physics) {
    x3d_load_options load{};
    load.struct_size = sizeof load;
    load.encoding = X3D_ENCODING_XML;
    load.resource_handler = Network::resource;
    load.resource_user = &network_;
    const std::string text = sceneText();
    x3d_doc *doc = nullptr;
    OK(x3d_doc_load_memory(reinterpret_cast<const std::uint8_t *>(text.data()), text.size(), &load, &doc));
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.interaction = X3D_INTERACTION_ALL;
    options.resource_handler = Network::resource;
    options.resource_user = &network_;
    options.texture_decoder = Network::texture;
    options.texture_decoder_user = &network_;
    options.scripts = options.enable_audio = 1;
    const auto status = x3d_session_create(&doc, &options, &session_);
    x3d_doc_free(doc);
    ok(status, "x3d_session_create");
    feed_ = std::make_unique<Feed>(session_);
    const std::string policy = std::string("{\"structure\":\"editor\",\"tokens\":{\"") + kToken + "\":\"editor\"}}";
    OK(x3d_session_x3drc_listen_text(session_, policy.c_str(), &port_));
    for (const char *name : {"Floor", "Lamp", "News", "Exhibit", "Guest", "Body0", "Counter"}) stay_[name] = find(name);
    tablet_ = std::make_unique<Tablet>(port_);
    login(*tablet_);
    result(*tablet_, "events.subscribe", R"({"select":[{"at":"Ball0#translation"}],"policy":"latest"})");
    floor_ = describe("Floor");
  }
  ~Kiosk() {
    tablet_.reset();
    x3d_session_destroy(session_);
  }
  Kiosk(const Kiosk &) = delete;
  Kiosk &operator=(const Kiosk &) = delete;

  void visit(std::size_t leak) {
    const long frames = frames_, ticks = ticks_, before = network_.late, failed = network_.failed;
    loudest_ = 0;
    for (network_.phase = 0; network_.phase < kVisit; ++network_.phase) {
      act(network_.phase);
      tick();
      for (long lost = ticks_ - leaked_; leak && lost > 0; --lost) {
        char *bytes = new char[leak];
        std::fill_n(bytes, leak, 'x');
        asm volatile("" : : "r"(bytes) : "memory"); // the allocation must happen
      }
      leaked_ = ticks_;
    }
    network_.phase = kVisit - 1;
    ++visits_;
    expect(!physics_ || frames_ - frames > (ticks_ - ticks) / 20, "the tablet saw too little of the falling body");
    expect(network_.late > before && network_.failed > failed, "no refresh came late, or none failed");
    expect(loudest_ > 0.01F && loudest_ < 4, "the loudest sample of a visit is " + std::to_string(loudest_));
    finish();
  }

  long ticks() const { return ticks_; }
  /// Bytes that the session keeps for its host until it ends: node handles, and load warnings with their texts.
  long kept() const { return handles_ * 128 + warnings_ * 1024; }
  const Feed &feed() const { return *feed_; }

private:
  void tick() {
    OK(x3d_session_tick(session_, double(++ticks_) / kRate));
    feed_->follow();
    float block[2 * std::size_t(kSampleRate / kRate)];
    OK(x3d_session_render_audio(session_, block, std::uint32_t(std::size(block) / 2), 2, kSampleRate));
    for (const float sample : block) {
      expect(std::isfinite(sample), "a sample is not finite");
      loudest_ = std::max(loudest_, std::abs(sample));
    }
    if (!tablet_) return;
    for (auto &message : tablet_->read()) {
      if (message.find("\"events.frame\"") != std::string::npos) ++frames_;
      else inbox_.push_back(std::move(message));
    }
  }

  /// Ticks until a message that `wanted` takes has come to `client`.
  template <class Wanted> std::string await(Tablet &client, const std::string &what, Wanted wanted) {
    const auto deadline = Clock::now() + std::chrono::seconds(30);
    std::vector<std::string> other;
    auto &inbox = &client == tablet_.get() ? inbox_ : other;
    for (;;) {
      if (&client != tablet_.get())
        for (auto &message : client.read()) inbox.push_back(std::move(message));
      for (auto message = inbox.begin(); message != inbox.end(); ++message)
        if (wanted(*message)) {
          std::string found = std::move(*message);
          inbox.erase(message);
          return found;
        }
      expect(Clock::now() < deadline, "X3DRC does not answer " + what);
      tick();
      ::usleep(50); // the server's thread writes the answer
    }
  }

  std::string answer(Tablet &client, const std::string &method, const std::string &params) {
    const std::string id = "\"id\":" + std::to_string(client.ask(method, params));
    return await(client, method, [&](const std::string &message) {
      const auto at = message.find(id);
      return at != std::string::npos && !std::isdigit(static_cast<unsigned char>(message[at + id.size()])) &&
             message.find("\"method\"") == std::string::npos;
    });
  }
  std::string result(Tablet &client, const std::string &method, const std::string &params) {
    auto message = answer(client, method, params);
    expect(message.find("\"error\"") == std::string::npos, method + " " + params + " gave " + message);
    return message;
  }
  void login(Tablet &client) {
    result(client, "session.hello",
           std::string(R"({"protocol":{"min":"0.2","max":"0.2"},"auth":{"token":")") + kToken + "\"}}");
  }
  /// Makes a submission and returns the status that ends it, which must be `processed`.
  std::string submit(const std::string &method, const std::string &params) {
    const auto name = member(result(*tablet_, method, params), "submission");
    expect(!name.empty(), method + " named no submission");
    const auto status = await(*tablet_, "the end of " + method, [&](const std::string &message) {
      return member(message, "submission") == name && member(message, "state") != "submitted";
    });
    expect(member(status, "state") == "processed", method + " " + params + " ended with " + status);
    return status;
  }
  std::string describe(const std::string &address) {
    return member(result(*tablet_, "scene.describe", "{\"at\":\"" + address + "\"}"), "h");
  }

  const x3d_node *find(const std::string &path) const {
    const x3d_node *node = nullptr;
    ok(x3d_session_find_path(session_, path.c_str(), &node), path.c_str());
    return node;
  }
  void set(const x3d_node *node, const char *field, x3d_field_type type, const void *data) {
    const x3d_value value{type, 1, data};
    ok(x3d_session_set_field(session_, node, field, &value), field);
  }
  x3d_status readable(const x3d_node *node, const char *field) const {
    x3d_field_value *value = nullptr;
    const auto status = x3d_session_get_field(session_, node, field, &value);
    x3d_field_value_free(value);
    return status;
  }

  void point(bool pressed) {
    x3d_pointer pointer{};
    pointer.struct_size = sizeof pointer;
    pointer.screen_x = pointer.screen_y = 0.5F;
    pointer.ray_origin[1] = 1;
    pointer.ray_origin[2] = 14;
    pointer.ray_direction[2] = -1;
    pointer.present = 1;
    pointer.button = pressed;
    OK(x3d_session_set_pointer(session_, &pointer));
  }

  void showExhibit(long number) {
    const std::string url = "exhibit" + std::to_string(number) + ".x3d";
    const x3d_string text{url.data(), url.size()};
    set(stay_["Exhibit"], "url", X3D_MFSTRING, &text);
  }

  void act(long phase) {
    if (phase % 120 == 0) { // the bodies fall again
      for (int i = 0; i < 4; ++i) {
        const float up[] = {float(i), 4, -3}, still[] = {0, 0, 0};
        const auto *body = find("Body" + std::to_string(i));
        set(body, "position", X3D_SFVEC3F, up);
        set(body, "linearVelocity", X3D_SFVEC3F, still);
      }
    }
    if (phase % 100 == 40) { // 40, 140, 240, 340: the other three, then the first again; 440 and 540 load it once more
      if (piece_) old_.push_back(piece_);
      piece_ = nullptr;
      showExhibit(std::min(phase / 100 + 1, 4L) % 4);
    }
    if (phase % 100 == 80) {
      const auto *piece = find("Exhibit::Piece");
      handles_ += piece != piece_;
      piece_ = piece;
    }
    if (phase % 100 == 90)
      for (const auto *node : old_)
        expect(readable(node, "metadata") != X3D_OK && x3d_session_field_count(session_, node, &fields_) == X3D_ERR_DETACHED,
               "a node that left the scene is not ERR_DETACHED");
    switch (phase) {
    case 10: point(false); break;
    case 12: point(true); break;
    case 15: point(false); break;
    case 100: { // the tablet hangs up a picture
      const auto status = submit("update.structure", R"({"edits":[{"edit":"insert","into":"Guest","as":"box",
        "text":"<Transform DEF='Tag'><Shape><Appearance><Material DEF='Paint'/></Appearance><Box/></Shape><TouchSensor DEF='Tap'/></Transform>"},
        {"edit":"addRoute","from":"$box::Tap#isActive","to":"Lamp#on"}],"ops":[{"op":"set","at":"$box#translation","value":[0,1,0]}]})");
      tag_ = member(status, "h", status.find("\"nodes\""));
      expect(!tag_.empty(), "the insert names no node: " + status);
      break;
    }
    case 130: submit("update.submit", "{\"ops\":[{\"op\":\"set\",\"at\":\"$" + tag_ + "#translation\",\"value\":[0,2,0]},"
                                      "{\"op\":\"set\",\"at\":\"Lamp#intensity\",\"value\":0.5}]}"); break;
    case 160: submit("update.structure", "{\"edits\":[{\"edit\":\"remove\",\"node\":\"$" + tag_ + "\"}]}"); break;
    case 190: submit("update.structure", "{\"edits\":[{\"edit\":\"insert\",\"into\":\"Guest\",\"node\":\"$" + tag_ + "\"}]}"); break;
    case 220: submit("update.structure", "{\"edits\":[{\"edit\":\"remove\",\"node\":\"$" + tag_ + "\"}]}"); break;
    case 250: submit("update.submit", R"({"ops":[{"op":"set","at":"Lamp#intensity","value":1}]})"); break;
    case 260: result(*tablet_, "scene.tree", R"({"depth":3})"); break;
    case 270: { // a second client looks in
      Tablet guest(port_);
      login(guest);
      result(guest, "events.subscribe", R"({"structure":true})");
      result(guest, "scene.export", "{}");
      break;
    }
    case 310: { // the host adds a light and a sign itself
      const x3d_node *made[2] = {};
      std::size_t count = 0;
      OK(x3d_session_create_nodes(session_, "<PointLight/><Shape><Appearance><Material/></Appearance><Text string='\"Closing soon\"'/></Shape>",
                                  made, 2, &count));
      for (const auto *node : made) OK(x3d_session_insert(session_, stay_["Guest"], "children", SIZE_MAX, node));
      old_.insert(old_.end(), std::begin(made), std::end(made));
      handles_ += long(std::size(made));
      break;
    }
    case 350: // after the outage: no refresh follows a load that failed (9.3.2), so the host asks again
      for (const auto &[node, url] : {std::pair{"News", "news.x3d"}, {"Poster", "poster.png"}, {"Music", "music.wav"}}) {
        const x3d_string text{url, std::strlen(url)};
        set(find(node), "url", X3D_MFSTRING, &text);
      }
      break;
    case 380:
      for (int i = 0; i < 2; ++i) OK(x3d_session_remove(session_, stay_["Guest"], "children", 0));
      break;
    default: break;
    }
  }

  void finish() {
    // What stayed has the handle it had, and the tablet's names it too.
    for (const auto &[name, node] : stay_) expect(find(name) == node, name + " has another handle");
    expect(describe("Floor") == floor_, "the tablet has another handle for the Floor");
    for (long late = -1; late != network_.late;) { // a refresh of the last tick still waits for its answer
      late = network_.late;
      tick();
    }
    std::size_t guests = 0;
    OK(x3d_session_child_count(session_, stay_["Guest"], "children", &guests));
    expect(guests == 0, "nodes are left in Guest");
    old_.clear();

    // Every visit's touch reached the Script.
    x3d_field_value *value = nullptr;
    OK(x3d_session_get_field(session_, stay_["Counter"], "count", &value));
    x3d_value view{};
    OK(x3d_field_value_view(value, &view));
    const auto count = *static_cast<const std::int32_t *>(view.data);
    x3d_field_value_free(value);
    expect(count == visits_, "the Script counted " + std::to_string(count) + " touches in " + std::to_string(visits_) + " visits");

    // A pick finds the Floor's own node and an id that is live.
    x3d_pick_query query{};
    query.struct_size = sizeof query;
    query.source = X3D_PICK_RAY;
    query.ray = {{-8, 3, 8}, {0, -1, 0}};
    x3d_pick_hit hit{};
    std::size_t hits = 0;
    OK(x3d_session_pick(session_, X3D_VIEW_NONE, &query, &hit, sizeof hit, 1, &hits));
    expect(hits == 1 && hit.shape == stay_["Floor"] && feed_->live(hit.item_id), "a pick does not find the Floor");

    if (physics_) {
      x3d_body_state body{};
      OK(x3d_session_body_state(session_, stay_["Body0"], &body, sizeof body));
      expect(body.position[1] > 0.3F && body.position[1] < 4.1F, "a body fell to " + std::to_string(body.position[1]));
    }

    x3d_buffer log{};
    OK(x3d_session_script_log(session_, &log));
    const std::string lines(reinterpret_cast<const char *>(log.data), log.size);
    x3d_buffer_free(&log);
    expect(lines.empty(), "a Script wrote " + lines);
    x3d_resource_diagnostics *reports = nullptr;
    OK(x3d_session_inline_diagnostics(session_, &cursor_, &reports));
    std::size_t failed = 0;
    OK(x3d_resource_diagnostics_count(reports, &failed));
    x3d_resource_diagnostics_free(reports);
    warnings_ += long(failed);

    feed_->compare();
    expect(feed_->shows(kPixel * 3), "the picture is not the one of the last refresh");
    if (visits_ == 1) items_ = feed_->size();
    expect(feed_->size() == items_, std::to_string(feed_->size()) + " items after a visit, " + std::to_string(items_) + " after the first");
    // Ids are given again: they stay near the number of items that were live at once.
    expect(feed_->highest < 4 * feed_->peak, "the ids reach " + std::to_string(feed_->highest) + " for at most " +
                                                 std::to_string(feed_->peak) + " items");
  }

  const bool physics_;
  Network network_;
  x3d_session *session_ = nullptr;
  std::unique_ptr<Feed> feed_;
  std::uint16_t port_ = 0;
  std::unique_ptr<Tablet> tablet_;
  std::vector<std::string> inbox_;
  std::map<std::string, const x3d_node *> stay_;
  std::vector<const x3d_node *> old_;
  const x3d_node *piece_ = nullptr;
  std::string floor_, tag_;
  std::size_t items_ = 0, cursor_ = 0, fields_ = 0;
  long ticks_ = 0, visits_ = 0, frames_ = 0, leaked_ = 0, handles_ = 0, warnings_ = 0;
  float loudest_ = 0;
};

long residentBytes() {
  long total = 0, resident = 0;
  if (std::FILE *file = std::fopen("/proc/self/statm", "r")) {
    if (std::fscanf(file, "%ld %ld", &total, &resident) != 2) resident = 0;
    std::fclose(file);
  }
  return resident * ::sysconf(_SC_PAGESIZE);
}

long entries(const char *directory) {
  return long(std::distance(std::filesystem::directory_iterator(directory), {}));
}

// Pages move in larger steps than allocations do.
constexpr long kResidentNoise = 2 * 1024 * 1024;

// The session's change logs and tables fill during the first visits.
constexpr std::size_t kWarmUp = 60;
constexpr std::size_t kFewest = 2 * kWarmUp; // visits that a verdict on memory takes

long growthAfterWarmUp(const std::vector<long> &samples) {
  return x3d::soak::laterGrowth({samples.begin() + kWarmUp, samples.end()});
}

bool run(long ticks, std::size_t leak, bool physics) {
  Kiosk kiosk(physics);
  std::vector<long> heap, resident;
  long descriptors = 0, threads = 0, heapGrowth = 0, residentGrowth = 0;
  bool leaks = false;
  for (const long goal : {ticks, 5 * ticks}) { // then four times as long again
    heap.reserve(std::size_t(goal / kVisit + 1)), resident.reserve(heap.capacity());
    while (kiosk.ticks() < goal) {
      kiosk.visit(leak);
      heap.push_back(x3d::soak::heapBytes() - kiosk.kept());
      resident.push_back(residentBytes());
      if (heap.size() == 2) descriptors = entries("/proc/self/fd"), threads = entries("/proc/self/task");
      if (heap.size() > 2) {
        // The server closes a connection that the client dropped on its own thread.
        const auto deadline = Clock::now() + std::chrono::seconds(10);
        while (entries("/proc/self/fd") > descriptors && Clock::now() < deadline) ::usleep(1000);
        expect(entries("/proc/self/fd") <= descriptors, "file descriptors are left over");
        expect(entries("/proc/self/task") <= threads, "threads are left over");
      }
    }
    if (heap.size() < kFewest) {
      std::printf("ok   kiosk: %ld ticks in %zu visits, too few to judge the memory; %zu items, ids up to %u, %ld replacements\n",
                  kiosk.ticks(), heap.size(), kiosk.feed().size(), kiosk.feed().highest, kiosk.feed().replacements);
      return true;
    }
    heapGrowth = growthAfterWarmUp(heap), residentGrowth = growthAfterWarmUp(resident);
    leaks = heapGrowth > x3d::soak::kNoise || residentGrowth > kResidentNoise;
    if (!leaks) break;
  }
  std::printf("%s kiosk: %ld ticks in %zu visits; heap %ld KiB, %+ld over the last stretch; resident %ld KiB, %+ld; "
              "%zu items, ids up to %u, %ld replacements\n",
              leaks ? "LEAK" : "ok  ", kiosk.ticks(), heap.size(), heap.back() / 1024, heapGrowth / 1024,
              resident.back() / 1024, residentGrowth / 1024, kiosk.feed().size(), kiosk.feed().highest,
              kiosk.feed().replacements);
  return !leaks;
}

} // namespace

int main(int argc, char **argv) {
  long ticks = 300000;
  std::size_t leak = 0;
  for (int i = 1; i < argc; i += 2) {
    const std::string option = argv[i];
    char *end = nullptr;
    const long value = i + 1 < argc ? std::strtol(argv[i + 1], &end, 10) : 0;
    if (!end || *end || value <= 0 || value > 1000000000 || (option != "--ticks" && option != "--leak")) {
      std::fputs("usage: x3d_kiosk_soak [--ticks N] [--leak BYTES]\n", stderr);
      return 2;
    }
    if (option == "--ticks") ticks = value;
    else leak = std::size_t(value);
  }
  x3d_build_info build{};
  x3d_get_build_info(&build, sizeof build);
  for (const auto &[feature, name] : {std::pair<x3d_feature, const char *>{X3D_FEATURE_SCRIPT_ENGINE, "a Script engine"},
                                      {X3D_FEATURE_X3DRC, "X3DRC"}})
    if (!(build.features & feature)) {
      std::fprintf(stderr, "x3d_kiosk_soak: the library was built without %s\n", name);
      return 2;
    }
  if (!(build.features & X3D_FEATURE_PHYSICS)) std::puts("note kiosk: no physics in this library, so no body falls");
  try {
    return run(ticks, leak, build.features & X3D_FEATURE_PHYSICS) ? 0 : 1;
  } catch (const std::exception &error) {
    std::printf("FAIL kiosk: %s\n", error.what());
    return 1;
  }
}
