// MPEG-1 MovieDecoder adapter. See ADR-0041.
#ifndef X3D_RUNTIME_IO_PLMPEG_PLMPEG_MOVIE_DECODER_HPP
#define X3D_RUNTIME_IO_PLMPEG_PLMPEG_MOVIE_DECODER_HPP

#include "AssetResolver.hpp" // x3d::runtime::extract::AssetResolver
#include "MovieDecoder.hpp"  // x3d::runtime::extract::MovieDecoder

namespace x3d::runtime::io::plmpeg {

/// Returns a MovieDecoder that decodes MPEG-1 video via pl_mpeg.
///
/// `resolver` fetches the movie's encoded bytes for a URL (AssetKind::Movie);
/// the returned decoder keeps one Movie per URL. Resolver `Pending`
/// surfaces as a `Pending` frame (retry next frame); `Failed`/empty caches a
/// permanent failure for that URL. Copies share the movies: use one decoder on
/// one thread at a time.
x3d::runtime::extract::MovieDecoder
makePlMpegMovieDecoder(x3d::runtime::extract::AssetResolver resolver);

} // namespace x3d::runtime::io::plmpeg

#endif // X3D_RUNTIME_IO_PLMPEG_PLMPEG_MOVIE_DECODER_HPP
