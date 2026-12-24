#include "c_api_internal.hpp"

#include "MediaTimeSystem.hpp"
#include "SoundSystem.hpp"
#include "TextureOutputs.hpp"
#include "x3d/nodes/MovieTexture.hpp"
#ifdef X3D_HAVE_PLMPEG
#include "PlMpegMovie.hpp"
#endif

#include <cmath>
#include <cstdint>
#include <span>

using namespace x3d::c_api;

struct x3d_movie {
  CallGate gate; // held while decoding
#ifdef X3D_HAVE_PLMPEG
  std::unique_ptr<runtime::io::plmpeg::Movie> decoder;
#endif
};

namespace {

x3d_movie_data describe(const x3d_movie &movie) {
  x3d_movie_data out{};
#ifdef X3D_HAVE_PLMPEG
  const auto &decoder = *movie.decoder;
  out.width = decoder.width();
  out.height = decoder.height();
  out.frame_rate = decoder.frameRate();
  out.duration = decoder.duration();
  if (const auto sound = decoder.sound()) {
    out.sound_channels = static_cast<uint32_t>(sound.channels);
    out.sound_rate = sound.sampleRate;
  }
#else
  (void)movie;
#endif
  return out;
}

runtime::PcmTrack soundOf(const x3d_movie *movie) {
#ifdef X3D_HAVE_PLMPEG
  if (movie) return movie->decoder->sound();
#else
  (void)movie;
#endif
  return {};
}

x3d::nodes::MovieTexture &movieTexture(sdk::X3DNode &node) {
  auto *movie = dynamic_cast<x3d::nodes::MovieTexture *>(&node);
  require(movie, X3D_ERR_TYPE, "the node is not a MovieTexture");
  return *movie;
}

// The outputs of a loaded movie, delivered on the next tick.
void report(x3d_session &session, x3d::nodes::MovieTexture &movie, uint32_t width, uint32_t height,
            uint32_t components, double duration, bool hasSound) {
  auto &ctx = session.runtime->context();
  if (width && height)
    runtime::extract::reportTextureLoaded(ctx, movie,
                                          {static_cast<int>(width), static_cast<int>(height),
                                           static_cast<int>(components ? components : 3), 0});
  if (duration > 0) runtime::reportMovieDuration(ctx, movie, duration);
  runtime::extract::reportMovieHasSound(ctx, movie, hasSound);
}

const std::vector<x3d_session::MovieEntry> &moviesOf(const x3d_session &session) {
  if (!session.movies) {
    std::vector<x3d_session::MovieEntry> list;
    for (auto &desc : session.runtime->extractor().movies()) {
      auto &entry = list.emplace_back();
      entry.desc = std::move(desc);
      for (const auto &url : entry.desc.urls) entry.urls.push_back(viewOf(url));
    }
    session.movies = std::move(list);
  }
  return *session.movies;
}

} // namespace

extern "C" {

x3d_status x3d_session_movie_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] { output(out) = moviesOf(checkedSession(pointer)).size(); });
}

x3d_status x3d_session_movie_at(const x3d_session *pointer, size_t index,
                                x3d_session_movie_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &session = checkedSession(pointer);
    const auto &movies = moviesOf(session);
    require(index < movies.size(), X3D_ERR_NOT_FOUND, "no such movie");
    const auto &[desc, urls] = movies[index];
    result.node = handleFor(session, desc.node);
    // As copyTexture has it: a MovieTexture * may differ from its X3DNode *.
    result.key = reinterpret_cast<std::uintptr_t>(static_cast<const sdk::X3DNode *>(desc.node));
    result.urls = urls.empty() ? nullptr : urls.data();
    result.url_count = urls.size();
    result.base_url = desc.baseUrl.c_str();
    result.refresh_generation = desc.refreshGeneration;
    result.refresh = desc.refresh;
    result.time = desc.time;
  });
}

x3d_status x3d_movie_open(const uint8_t *bytes, size_t size, x3d_movie **out) {
  return boundary([&] {
    auto &result = output(out);
    require(bytes || size == 0, X3D_ERR_ARGUMENT, "movie bytes are missing");
#ifdef X3D_HAVE_PLMPEG
    auto movie = std::make_unique<x3d_movie>();
    movie->decoder = runtime::io::plmpeg::Movie::open(std::span(bytes, size));
    require(movie->decoder != nullptr, X3D_ERR_PARSE, "not an MPEG-1 movie");
    result = movie.release();
#else
    (void)result;
    throw Error{X3D_ERR_UNSUPPORTED, "this library has no movie decoder"};
#endif
  });
}

void x3d_movie_free(x3d_movie *movie) { delete movie; }

x3d_status x3d_movie_view(const x3d_movie *movie, x3d_movie_data *out, size_t size) {
  return fill(out, size, [&](auto &result) { result = describe(required(movie)); });
}

x3d_status x3d_movie_frame_at(x3d_movie *pointer, double seconds, x3d_movie_frame *out,
                              size_t size) {
  return fill(out, size, [&](auto &result) {
    auto &movie = required(pointer);
    require(!std::isnan(seconds), X3D_ERR_ARGUMENT, "seconds is not a number");
    enterGate(movie.gate, "movie is in use by another thread");
#ifdef X3D_HAVE_PLMPEG
    const auto *frame = movie.decoder->frame(seconds);
    require(frame, X3D_ERR_PARSE, "the movie has no picture that decodes");
    result.rgba = frame->rgba.data();
    result.width = frame->width;
    result.height = frame->height;
    result.time = movie.decoder->frameTime();
#else
    (void)result;
#endif
  });
}

x3d_status x3d_session_set_movie(x3d_session *pointer, const x3d_node *handle,
                                 const x3d_movie *movie) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireIdle(session);
    const auto node = checkedNode(session, handle);
    auto &texture = movieTexture(*node);
    const auto data = movie ? describe(*movie) : x3d_movie_data{};
    if (session.sound) session.sound->setMovieTrack(texture, soundOf(movie));
    report(session, texture, data.width, data.height, 3, data.duration, data.sound_channels != 0);
  });
}

x3d_status x3d_session_report_movie(x3d_session *pointer, const x3d_node *handle,
                                    const x3d_movie_report *input) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    const auto r = given(&required(input));
    auto &movie = movieTexture(*node);
    require(r.components <= 4, X3D_ERR_ARGUMENT, "components must be 0 to 4");
    require(r.width <= INT32_MAX && r.height <= INT32_MAX, X3D_ERR_ARGUMENT,
            "frame size exceeds SFInt32");
    require(std::isfinite(r.duration) && (r.duration > 0 || r.duration == 0 || r.duration == -1),
            X3D_ERR_ARGUMENT, "duration must be positive, 0 or -1");
    report(session, movie, r.width, r.height, r.components, r.duration, r.has_sound != 0);
  });
}

} // extern "C"
