// Picture.hpp — one picture of a running session, and in words what is wrong
// with one that shows nothing. Behind `x3d render`. The rasterizer itself stays
// in Picture.cpp.
// namespace x3d::cpuraster.
#ifndef X3D_CPURASTER_PICTURE_HPP
#define X3D_CPURASTER_PICTURE_HPP

#include "RuntimeSession.hpp"
#include "SessionView.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace x3d::cpuraster {

struct Picture {
  int width = 0, height = 0;
  std::vector<std::uint8_t> rgba; ///< bottom row first
  std::size_t shapes = 0;         ///< placements the scene draws
  std::size_t inView = 0;         ///< those whose bounding box reaches into the view
  double coverage = 0;            ///< share of the pixels that differ from the background, 0 to 1
  bool truncated = false;         ///< the scene is past the extraction limits: a part is missing
  /// Nothing but background. `reasons` then holds at least one sentence.
  bool empty() const { return coverage == 0; }
  std::vector<std::string> reasons;

  std::string png() const; ///< an RGB PNG file; empty on failure
};

struct PictureOptions {
  int width = 640, height = 480;
  int samples = 4; ///< per pixel: 1 or 4
};

/// Draws the pictures of one session.
class PictureMaker {
public:
  PictureMaker();
  ~PictureMaker();
  PictureMaker(const PictureMaker &) = delete;
  PictureMaker &operator=(const PictureMaker &) = delete;

  /// Gives a session the letters, images and shader files that its pictures
  /// need, read from the scene's directory. Call before RuntimeSession::create;
  /// the session must not outlive this object. A texture resolver that is
  /// already set stays.
  void configure(runtime::SessionOptions &options, const std::string &sceneDir);

  /// The session as of its last tick. Replaces what RuntimeSession::delta()
  /// compares with, so a host that draws from delta() must draw its own.
  Picture draw(runtime::RuntimeSession &session, const runtime::SessionView &view,
               const PictureOptions &options = {});

  /// Urls of images that did not load since the last call.
  std::vector<std::string> takeMissingTextures();

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace x3d::cpuraster

#endif // X3D_CPURASTER_PICTURE_HPP
