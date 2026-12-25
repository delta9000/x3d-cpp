// Room and tracked-device input for the extension sensors
// (runtime/ext/CaveInputSystem.hpp).
#include "c_api_internal.hpp"

#if defined(X3D_HAVE_EXT)
#include "CaveInputSystem.hpp"
#endif

using namespace x3d::c_api;

namespace {

runtime::ext::CaveInputSystem &roomOf(const x3d_session &session) {
  require(bool(session.room), X3D_ERR_UNSUPPORTED,
          "room input needs a document loaded with x3d_load_options.extensions");
  return *session.room;
}

#if defined(X3D_HAVE_EXT)
runtime::ext::DeviceSample sampleOf(const x3d_room_device &in) {
  require(in.name && *in.name, X3D_ERR_ARGUMENT, "a room device needs a name");
  require(in.buttons || !in.button_count, X3D_ERR_ARGUMENT, "room device buttons are null");
  runtime::ext::DeviceSample out;
  out.name = in.name;
  out.valid = in.valid != 0;
  out.roomFromDevice.position = {in.position[0], in.position[1], in.position[2]};
  out.roomFromDevice.orientation = {in.orientation[0], in.orientation[1], in.orientation[2],
                                    in.orientation[3]};
  out.buttons.reserve(in.button_count);
  for (std::size_t i = 0; i < in.button_count; ++i) out.buttons.push_back(in.buttons[i] != 0);
  out.joystick = {in.joystick[0], in.joystick[1]};
  return out;
}
#endif

} // namespace

namespace x3d::c_api {

void installRoomInput([[maybe_unused]] x3d_session &session) {
#if defined(X3D_HAVE_EXT)
  session.room = runtime::ext::installCaveInput(session.runtime->scene(), session.runtime->context());
#endif
}

} // namespace x3d::c_api

extern "C" {

x3d_status x3d_session_submit_room_frame(x3d_session *pointer, const x3d_room_frame *input) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireIdle(session);
    [[maybe_unused]] auto &room = roomOf(session);
    const auto in = given(&required(input));
    require(in.devices || !in.device_count, X3D_ERR_ARGUMENT, "room devices are null");
#if defined(X3D_HAVE_EXT)
    runtime::ext::RoomFrame frame;
    frame.valid = in.valid != 0;
    std::copy_n(in.room_from_world, 16, frame.roomFromWorld.m.begin());
    for (std::size_t i = 0; i < in.device_count; ++i)
      frame.devices.push_back(sampleOf(givenAt(in.devices, i)));
    room.submit(std::move(frame));
#endif
  });
}

x3d_status x3d_session_room_diagnostics(const x3d_session *pointer, x3d_diagnostics **out) {
  return boundary([&] {
    auto &result = output(out);
    [[maybe_unused]] const auto &room = roomOf(checkedSession(pointer));
    auto list = std::make_unique<x3d_diagnostics>();
#if defined(X3D_HAVE_EXT)
    for (const auto &warning : room.warnings())
      list->entries.push_back({X3D_DIAGNOSTIC_CATEGORY_ROOM, X3D_DIAGNOSTIC_SEVERITY_WARNING, warning.message});
#endif
    result = list.release();
  });
}

} // extern "C"
