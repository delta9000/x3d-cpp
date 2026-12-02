#include "x3d/sai/experimental/reference_provider.hpp"
#include "x3d/sai/experimental/testing/provider_fixture.hpp"
#include "x3d/sai_provider.hpp"

#include <iostream>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

namespace sai = x3d::sai::experimental;
namespace p = sai::provider;

namespace {

template <class T> T take(sai::result<T> result) {
  if (!result)
    throw std::runtime_error(result.error().message);
  return std::move(*result);
}

void take(sai::result<void> result) {
  if (!result)
    throw std::runtime_error(result.error().message);
}

void require(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}

// CAVEOS saves retained values by DEF and field name and resolves fresh
// handles when it reloads. Use one column and the same console-visible values.
void check_column_reload(const sai::testing::provider_factory &factory) {
  auto prepare = [&] {
    auto service = take(factory());
    const auto scene = take(service->create_scene());
    const auto context = take(service->root_context(scene));
    const auto column = take(service->create_node(context, "Transform"));
    const auto wave =
        take(service->create_node(context, "PositionInterpolator"));
    take(service->define_name(column, "Column0"));
    take(service->define_name(wave, "Wave0"));
    take(service->append_root(context, column));
    take(service->append_root(context, wave));
    take(service->author(take(service->get_field(wave, "key")),
                         sai::float_list{0, 1}));
    take(service->author(take(service->get_field(wave, "keyValue")),
                         sai::vec3f_list{{0, 1, -3}, {0, 3, -3}}));
    take(service->add_route(context,
                            take(service->get_field(wave, "value_changed")),
                            take(service->get_field(column, "translation"))));
    const auto active = take(service->activate(scene));
    return std::tuple{std::move(service), context, active};
  };
  const auto lookup = [](p::service &service, const p::context &context,
                         const char *node, const char *name) {
    return take(service.get_field(take(service.named(context, node)), name));
  };
  const auto submit = [](p::service &service, const p::activation &active,
                         const p::client &client, sai::event_time time,
                         std::vector<p::write> writes) {
    auto receipt = take(service.enqueue(client, std::move(writes)));
    const auto report = take(service.pump(active, time));
    require(!report.error && report.state == p::activation_state::active &&
                take(receipt.status()).state == p::request_state::processed,
            "column submission failed");
    return receipt;
  };

  auto [service, context, active] = prepare();
  const auto client = take(service->connect(active));
  const auto scale = lookup(*service, context, "Column0", "scale");
  const auto translation = lookup(*service, context, "Column0", "translation");
  const auto fraction = lookup(*service, context, "Wave0", "set_fraction");
  std::size_t old_callbacks = 0;
  auto observer = take(service->observe(
      active, translation, [&](const p::notification &) { ++old_callbacks; }));
  const auto completed =
      submit(*service, active, client, {9},
             {{scale, sai::vec3f{1, 3, 1}}, {fraction, 0.5f}});
  const auto saved_scale = take(service->read(scale));
  const auto saved_translation = take(service->read(translation));
  require(saved_scale == p::payload{sai::vec3f{1, 3, 1}} &&
              saved_translation == p::payload{sai::vec3f{0, 2, -3}},
          "column did not reach the saved pose");
  require(old_callbacks == 0, "pump delivered a callback inline");
  const auto pending = take(service->enqueue(client, {{fraction, 1.f}}));
  take(service->close());
  service.reset();
  require(take(completed.status()).state == p::request_state::processed &&
              take(pending.status()).state == p::request_state::cancelled,
          "reload lost the terminal results of old requests");

  auto [reloaded, new_context, new_active] = prepare();
  const auto new_client = take(reloaded->connect(new_active));
  const auto new_scale = lookup(*reloaded, new_context, "Column0", "scale");
  const auto new_translation =
      lookup(*reloaded, new_context, "Column0", "translation");
  require(!reloaded->read(translation), "reload accepted an old field handle");
  submit(*reloaded, new_active, new_client, {0},
         {{new_scale, saved_scale}, {new_translation, saved_translation}});
  require(take(reloaded->read(new_scale)) == saved_scale &&
              take(reloaded->read(new_translation)) == saved_translation &&
              old_callbacks == 0,
          "reload did not restore the pose or delivered an old callback");
  take(reloaded->close());
}

} // namespace

int main() {
  try {
    const auto make_reference = [] { return sai::make_reference_provider(); };
    const auto make_native = [] { return sai::native::make_service(); };
    auto reference = sai::testing::run_provider_fixture(make_reference);
    auto native = sai::testing::run_provider_fixture(make_native);
    if (native != reference)
      throw std::runtime_error(
          "independent providers returned different fixture reports");
    std::cout << "identical independent-provider reports: " << native.checks
              << " checks per backend\n";
    check_column_reload(make_reference);
    check_column_reload(make_native);
    std::cout << "column reload: scale=(1,3,1) translation=(0,2,-3) on both "
                 "providers\n";
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
