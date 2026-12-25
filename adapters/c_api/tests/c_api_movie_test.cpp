#include "c_api_feed_test_detail.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <thread>
#include <vector>

using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_movie");

namespace {

using Bytes = std::vector<uint8_t>;

const x3d_node *movieNode(const Session &s, const char *def) {
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(s.session, def, &node) == X3D_OK);
  return node;
}

std::vector<x3d_session_movie_data> moviesOf(const Session &s) {
  size_t count = 0;
  REQUIRE(x3d_session_movie_count(s.session, &count) == X3D_OK);
  std::vector<x3d_session_movie_data> out(count);
  for (size_t i = 0; i < count; ++i)
    REQUIRE(x3d_session_movie_at(s.session, i, &out[i], sizeof out[i]) == X3D_OK);
  return out;
}

std::string movieText(const x3d_string &s) { return {s.data, s.size}; }

x3d_texture_data textureOf(const x3d_material *material) {
  x3d_texture_data texture{};
  REQUIRE(x3d_material_texture_at(material, 0, &texture, sizeof texture) == X3D_OK);
  return texture;
}

} // namespace

TEST_CASE("A session lists its movies with the time each shows") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape DEF='First'><Appearance><MovieTexture DEF='A' url='"a.mpg" "b.mpg"' loop='true' startTime='1' speed='2'/>
      </Appearance><Box/></Shape>
    <Shape><Appearance><MovieTexture DEF='B' url='"c.mpg"' load='false' speed='-1'/>
      </Appearance><Box/></Shape>
    <Shape><Appearance><ImageTexture url='"d.png"'/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  auto movies = moviesOf(s);
  REQUIRE(movies.size() == 2);
  CHECK(movies[0].node == movieNode(s, "A"));
  CHECK(movies[1].node == movieNode(s, "B"));
  REQUIRE(movies[0].url_count == 2);
  CHECK(movieText(movies[0].urls[1]) == "b.mpg");
  CHECK(movies[0].base_url != nullptr);
  CHECK(movies[0].refresh_generation == 0);
  CHECK(movies[0].time == 0.0);
  CHECK(movies[1].url_count == 0); // load FALSE
  CHECK(movies[1].time == std::numeric_limits<double>::infinity());

  x3d_session_movie_data none{};
  CHECK(x3d_session_movie_at(s.session, 2, &none, sizeof none) == X3D_ERR_NOT_FOUND);

  // The drawn texture leads to its movie.
  for (const uint32_t id : s.items) {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    const auto texture = textureOf(material);
    if (texture.source == X3D_TEXTURE_SOURCE_MOVIE)
      CHECK((texture.movie == movies[0].key || texture.movie == movies[1].key));
    else
      CHECK(texture.movie == 0);
    x3d_material_free(material);
  }

  REQUIRE(x3d_session_tick(s.session, 1.0) == X3D_OK);
  REQUIRE(x3d_session_tick(s.session, 1.75) == X3D_OK);
  CHECK(moviesOf(s)[0].time == doctest::Approx(1.5));

  REQUIRE(x3d_session_remove(s.session, movieNode(s, "First"), "appearance", 0) == X3D_OK);
  REQUIRE(x3d_session_tick(s.session, 2.0) == X3D_OK);
  CHECK(moviesOf(s).size() == 1);
}

#if defined(X3D_HAVE_PLMPEG)
namespace {

Bytes read(const char *name) {
  std::ifstream in(std::string(X3D_C_TEST_MOVIES) + "/" + name, std::ios::binary);
  Bytes bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  REQUIRE_FALSE(bytes.empty());
  return bytes;
}

x3d_movie *open(const Bytes &bytes) {
  x3d_movie *movie = nullptr;
  REQUIRE(x3d_movie_open(bytes.data(), bytes.size(), &movie) == X3D_OK);
  return movie;
}

} // namespace

TEST_CASE("A movie opens without a session and shows any picture") {
  x3d_movie *movie = open(read("gop_stereo.mpg"));
  x3d_movie_data data{};
  REQUIRE(x3d_movie_view(movie, &data, sizeof data) == X3D_OK);
  CHECK(data.width == 48);
  CHECK(data.height == 32);
  CHECK(data.frame_rate == 25.0);
  CHECK(data.duration == doctest::Approx(2.0));
  CHECK(data.sound_channels == 2);
  CHECK(data.sound_rate == 32000.0f);

  const auto at = [&](double seconds) {
    x3d_movie_frame frame{};
    REQUIRE(x3d_movie_frame_at(movie, seconds, &frame, sizeof frame) == X3D_OK);
    CHECK(frame.width == 48);
    CHECK(frame.height == 32);
    return std::pair(frame.time, Bytes(frame.rgba, frame.rgba + 48 * 32 * 4));
  };
  const auto first = at(0.0), middle = at(1.01), last = at(HUGE_VAL);
  CHECK(first.first == 0.0);
  CHECK(middle.first == doctest::Approx(1.0));
  CHECK(last.first == doctest::Approx(1.96));
  CHECK(middle.second != last.second);
  CHECK(at(1.03) == middle);
  CHECK(at(-3.0) == first);
  x3d_movie_frame frame{};
  CHECK(x3d_movie_frame_at(movie, std::nan(""), &frame, sizeof frame) == X3D_ERR_ARGUMENT);
  CHECK(frame.rgba == nullptr);
  x3d_movie_free(movie);

  const Bytes junk(100, 7);
  CHECK(x3d_movie_open(junk.data(), junk.size(), &movie) == X3D_ERR_PARSE);
  CHECK(movie == nullptr);
  CHECK(x3d_movie_open(nullptr, 0, &movie) == X3D_ERR_PARSE);
  CHECK(x3d_movie_open(nullptr, 1, &movie) == X3D_ERR_ARGUMENT);
  x3d_build_info info{};
  REQUIRE(x3d_get_build_info(&info, sizeof info) == X3D_OK);
  CHECK((info.features & X3D_FEATURE_MOVIES) != 0);
}

TEST_CASE("A session plays the sound of the movie it is given and reports it") {
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.enable_audio = 1;
  Session s(R"(<X3D profile='Full' version='4.1'><Scene><Viewpoint position='0 0 0'/>
    <Sound DEF='S'><MovieTexture DEF='M' containerField='source' url='"m.mpg"' loop='true' startTime='1'/></Sound>
  </Scene></X3D>)", &options);
  const x3d_node *node = movieNode(s, "M");
  const auto loudness = [&](double from) {
    REQUIRE(x3d_session_tick(s.session, from) == X3D_OK);
    std::vector<float> out(2 * 3200);
    REQUIRE(x3d_session_render_audio(s.session, out.data(), 3200, 2, 32000) == X3D_OK);
    return *std::ranges::max_element(out);
  };
  CHECK(loudness(1.0) == 0.0f);

  x3d_movie *movie = open(read("red_tone.mpg"));
  REQUIRE(x3d_session_set_movie(s.session, node, movie) == X3D_OK);
  CHECK(x3d_session_set_movie(s.session, movieNode(s, "S"), movie) == X3D_ERR_TYPE);
  x3d_movie_free(movie); // the session has its share
  CHECK(loudness(1.5) > 0.05f);
  // 0.4 s long, and it loops.
  CHECK(loudness(3.0) > 0.05f);

  const auto number = [&](const char *field) {
    x3d_field_value *value = nullptr;
    REQUIRE(x3d_session_get_field(s.session, node, field, &value) == X3D_OK);
    x3d_value view{};
    REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
    const double out = view.type == X3D_SFTIME   ? *static_cast<const double *>(view.data)
                       : view.type == X3D_SFBOOL ? *static_cast<const uint8_t *>(view.data)
                                                 : *static_cast<const int32_t *>(view.data);
    x3d_field_value_free(value);
    return out;
  };
  CHECK(number("width") == 32);
  CHECK(number("height") == 32);
  CHECK(number("colorDepth") == 3);
  CHECK(number("duration_changed") == doctest::Approx(0.4));
  CHECK(number("hasSound") == 1);

  REQUIRE(x3d_session_set_movie(s.session, node, nullptr) == X3D_OK);
  CHECK(loudness(3.5) == 0.0f);
  CHECK(number("hasSound") == 0);
}

TEST_CASE("A movie decodes on one thread while a session takes its sound") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>
    <MovieTexture DEF='M' url='"m.mpg"'/></Appearance><Box/></Shape></Scene></X3D>)");
  const x3d_node *node = movieNode(s, "M");
  x3d_movie *movie = open(read("gop_stereo.mpg"));
  std::atomic<bool> stop{false};
  std::atomic<int> wrong{0};
  std::thread worker([&] {
    for (int i = 0; !stop; ++i) {
      x3d_movie_frame frame{};
      if (x3d_movie_frame_at(movie, (i * 7 % 50) / 25.0, &frame, sizeof frame) != X3D_OK) ++wrong;
    }
  });
  for (int i = 0; i < 200; ++i) {
    x3d_movie_data data{};
    CHECK(x3d_movie_view(movie, &data, sizeof data) == X3D_OK);
    CHECK(x3d_session_set_movie(s.session, node, movie) == X3D_OK);
  }
  stop = true;
  worker.join();
  CHECK(wrong == 0);
  x3d_movie_free(movie);
}
#else
TEST_CASE("Movies need the decoder") {
  const uint8_t byte = 0;
  x3d_movie *movie = nullptr;
  CHECK(x3d_movie_open(&byte, 1, &movie) == X3D_ERR_UNSUPPORTED);
  CHECK(movie == nullptr);
  x3d_build_info info{};
  REQUIRE(x3d_get_build_info(&info, sizeof info) == X3D_OK);
  CHECK((info.features & X3D_FEATURE_MOVIES) == 0);
}
#endif

TEST_SUITE_END();
