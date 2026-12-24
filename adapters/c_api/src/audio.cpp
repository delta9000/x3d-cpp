#include "c_api_internal.hpp"

#include "SoundSystem.hpp"
#include "dsp/BuiltinDspBackend.hpp"
#include "io/wav/WavDecoder.hpp"
#ifdef X3D_HAVE_MPG123
#include "Mpg123AudioDecoder.hpp"
#endif

#include <cmath>

using namespace x3d::c_api;

namespace x3d::c_api {

void enableAudio(x3d_session &session, sdk::SessionOptions &options,
                 runtime::extract::AssetResolver &&resolveAsset, const x3d_session_options &opts) {
  session.sound = std::make_shared<runtime::SoundSystem>(
      std::make_shared<runtime::BuiltinDspBackend>());
  session.sound->setAssetResolver(std::move(resolveAsset));
  session.sound->setAudioDecoder(runtime::firstAudioDecoderOf({
      runtime::io::wav::makeWavDecoder(),
#ifdef X3D_HAVE_MPG123
      runtime::io::mpg123::makeMpg123AudioDecoder(),
#endif
  }));
  session.sound->setMaxVoices(opts.max_voices);
  if (opts.audio_input_handler)
    session.sound->setAudioInputOpener([&session, handler = opts.audio_input_handler, user = opts.audio_input_user](
                                           const runtime::AudioStreamRequest &wanted) {
      return [&session, handler, user, wanted](int frames, float rate, std::vector<float> &out) {
        std::vector<x3d_string> streams;
        for (const auto &name : wanted.streamIdentifier) streams.push_back(viewOf(name));
        x3d_audio_input_request request{};
        request.microphone = wanted.kind == runtime::AudioStreamRequest::Kind::Microphone;
        request.node = handleFor(session, wanted.node);
        request.media_device_id = wanted.mediaDeviceID.c_str();
        request.streams = streams.data();
        request.stream_count = streams.size();
        request.frames = static_cast<uint32_t>(frames);
        request.sample_rate = rate;
        out.assign(static_cast<size_t>(frames) * 2, 0.0f);
        const auto channels = handler(user, &request, sizeof request, out.data());
        const bool heard = channels == 1 || channels == 2;
        out.resize(heard ? static_cast<size_t>(frames) * channels : 0);
        return heard ? static_cast<int>(channels) : 1;
      };
    });
  options.systems.push_back(session.sound);
}

} // namespace x3d::c_api

extern "C" {

x3d_status x3d_session_render_audio(x3d_session *pointer, float *out,
                                   uint32_t frames, uint32_t channels, float sample_rate) {
  return sessionBoundary(pointer, [&] {
    auto &session = checkedSession(pointer);
    require(out, X3D_ERR_ARGUMENT, "audio output buffer is required");
    require(frames > 0 && frames <= 16384, X3D_ERR_ARGUMENT, "audio frame count must be 1 to 16384");
    require(channels > 0 && channels <= runtime::kMaxAudioChannels, X3D_ERR_ARGUMENT,
            "audio channel count must be 1 to 32");
    require(std::isfinite(sample_rate) && sample_rate > 0.0f && sample_rate <= 384000.0f,
            X3D_ERR_ARGUMENT, "audio sample rate must be positive and at most 384000 Hz");
    require(bool(session.sound), X3D_ERR_UNSUPPORTED, "session was created without audio");
    SessionOperation operation(session);
    std::vector<float> samples;
    session.sound->renderMix(static_cast<int>(frames), sample_rate, static_cast<int>(channels),
                             samples);
    if (samples.empty())
      std::fill_n(out, frames * channels, 0.0f);
    else
      std::copy(samples.begin(), samples.end(), out);
    operation.complete();
  });
}

} // extern "C"
