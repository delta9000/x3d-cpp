// A badge printer receives just the submitted name, never the editing history.
#include "x3d/x3d_c.h"
#include <iostream>
#include <memory>
#include <string_view>

struct Printer {
  unsigned jobs = 0;
  bool correct = false;
  static void print(void *user, const x3d_node *, const char *,
                    const x3d_value *value) {
    auto &printer = *static_cast<Printer *>(user);
    ++printer.jobs;
    if (value->type == X3D_SFSTRING && value->count == 1) {
      const auto name = *static_cast<const x3d_string *>(value->data);
      printer.correct = std::string_view(name.data, name.size) == "Zoë";
    }
  }
};

int main() {
  constexpr char xml[] = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <StringSensor DEF="Entry" deletionAllowed="true"/></Scene></X3D>)";
  Printer printer;
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_SENSORS;
  if (x3d_doc_load_memory(reinterpret_cast<const uint8_t *>(xml),
                          sizeof xml - 1, nullptr, &doc) ||
      x3d_session_create(&doc, &options, &session)) {
    x3d_doc_free(doc);
    return 1;
  }
  std::unique_ptr<x3d_session, decltype(&x3d_session_destroy)> run(
      session, x3d_session_destroy);
  const x3d_node *entry = nullptr;
  x3d_listener_id id{};
  if (x3d_session_find_def(session, "Entry", &entry) ||
      x3d_session_add_field_listener(session, entry, "finalText",
                                     Printer::print, &printer, &id))
    return 1;
  if (x3d_session_key_character(session, "Zo", 1) != X3D_ERR_ARGUMENT)
    return 1;
  for (auto letter : {"Z", "o", "é"})
    if (x3d_session_key_character(session, letter, 1))
      return 1;
  if (x3d_session_tick(session, 0) || printer.jobs != 0)
    return 1;
  if (x3d_session_string_key(session, X3D_STRING_KEY_DELETE) ||
      x3d_session_key_character(session, "ë", 1) ||
      x3d_session_string_key(session, X3D_STRING_KEY_TERMINATE) ||
      x3d_session_tick(session, 1) ||
      x3d_session_remove_field_listener(session, id))
    return 1;
  // Submissions after closing the desk must not reach the printer.
  if (x3d_session_key_character(session, "X", 1) ||
      x3d_session_string_key(session, X3D_STRING_KEY_TERMINATE) ||
      x3d_session_tick(session, 2))
    return 1;
  std::cout << printer.jobs << " badges issued, corrected UTF-8 name matched "
            << std::boolalpha << printer.correct << '\n';
  return !(printer.jobs == 1 && printer.correct);
}
