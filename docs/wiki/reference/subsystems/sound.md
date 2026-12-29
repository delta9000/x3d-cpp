---
title: Sound
summary: X3D Sound graphs, supported fields, and the AudioBackend interface.
tags: [reference, subsystem, sound, audio, seam]
updated: 2026-12-29
related:
  - ../../explanation/decisions/0020-sound-seam.md
  - ../../explanation/decisions/0026-audiobackend-second-backend-swap-test.md
  - ../../explanation/decisions/0050-audio-pcm-and-ellipsoid-seam.md
  - ../../explanation/decisions/0087-audio-analysis-and-convolution.md
  - ../../explanation/decisions/0090-live-audio-host-hooks.md
  - ../../explanation/decisions/0105-binaural-tails-and-wide-buses.md
  - ../seam-matrix.md
  - event-cascade.md
---

# Sound

`SoundSystem` builds the X3D §16 audio graph. The dependency-free
`BuiltinDspBackend` renders its samples to host-owned buffers.

## Host interface

| Call | Behavior |
|---|---|
| `SoundSystem(backend)` | Uses the supplied `AudioBackend`. A null backend leaves the system inert. |
| `attach(node, ctx)` | Enrolls `AudioDestination`, `Sound`, and `SpatialSound` as render destinations, `StreamAudioDestination` as a stream destination, and `ListenerPointSource` as a listener candidate. It follows `children` upstream and shares handles for nodes referenced more than once. It also enrolls a standalone `ChannelSplitter` for its `outputs` connections. |
| `setListener(listener)` | Overrides the scene's listener for all `SpatialSound` nodes; null drops the override. See [Spatial sound](#spatial-sound) for the scene's own choice. |
| `listener()` | The `ListenerPointSource` in use, or null when `SpatialSound` listens from the view. |
| `update(now, ctx)` | Rewires nodes whose routing lists changed, reads scalar fields and changed impulse responses after [event cascade](event-cascade.md) delivery, samples spatial motion, and publishes changed scalar measurements from the last render. |
| `detach(node, ctx)` | Removes the node and its connections from the built-in graph, including any splitter taps. |
| `render(frames, sampleRate, out, destIndex)` | Pulls mono PCM from the indexed destination, starting with index 0. |
| `renderStereo(frames, sampleRate, outLR, destIndex)` | Pulls stereo PCM in interleaved left/right order from the indexed destination. |
| `renderChannels(frames, sampleRate, channels, out, destIndex)` | Pulls 1 to 32 interleaved channels from the indexed destination. Lanes beyond an `AudioDestination`'s live capacity carry silence. |
| `renderAllDestinations(frames, sampleRate, channels, audible)` | Renders the indexed audible destinations and delivers stream blocks in one call. The built-in backend shares each live input block across the outputs. |
| `renderMix(frames, sampleRate, channels, out)` | Adds every indexed audible destination into one block, for a host with one output. The sum is not limited. |
| `setAudioInputOpener(opener)` | Opens live input for `StreamAudioSource` and `MicrophoneSource` (see [Live audio](#live-audio)). Setting it reopens every attached source. |
| `setAudioOutputSink(sink)` | Receives each `StreamAudioDestination` block. |
| `renderStreams(frames, sampleRate, channels)` | Renders every stream destination at 1 to 32 interleaved channels and passes each block to the sink. |
| `streamDestinationCount()` | Number of attached stream destinations. They are not in the `render` index. |
| `mediaDeviceID(destIndex)` | The indexed `AudioDestination`'s `mediaDeviceID`, empty for `Sound` and `SpatialSound`. |
| `analyserData(analyser)` | Copies the latest analysis snapshot. Returns an empty optional before the first active render or for an unattached node. |
| `setMaxVoices(count)` | Plays at most `count` Sound and SpatialSound voices (0, the default: no limit); see [Voices and priority](#voices-and-priority). |
| `voices()` | Every Sound and SpatialSound as ranked on the last update. |

`attachStandardRuntime` registers `SoundTimeSystem` and `MediaTimeSystem`.
These systems drive `isActive`, `isPaused`, and `elapsedTime`. Enroll
`SoundSystem` with the context to refresh the backend each tick.

Each update compares every node's `children`, a `Sound` node's `source` (followed by its
`children`), and
a splitter's `outputs` with the lists it was wired from. A changed node drops
its input edges and is wired again: new inputs are built, dropped inputs stop
feeding it, and a merger's slots and a splitter's taps are rebuilt. Splitter
taps that feed a rewired node stay connected. A node no longer referenced
stays built but silent until a list names it again or it is detached.

The backend receives authored fields, PCM data, and geometry through opaque
node handles. It owns DSP state and calculates attenuation, pan, and pitch
from the supplied geometry. The host calls render and uses the resulting PCM
for playback, capture, or measurement. Serialize scene updates, rendering, and
snapshot reads on each built-in backend instance.

## Processing nodes

| Node | Built-in behavior |
|---|---|
| `Gain` | Multiplies the input by `gain`. |
| `BiquadFilter` | Renders all eight filter modes and updates frequency, detune, type, Q, and gain during playback. The shelf and peaking modes use `gain` in decibels. The shelf modes have a fixed monotonic slope and ignore `qualityFactor`. Invalid active parameters pass the input through. A non-finite output sample renders as 0 and restarts the filter state. |
| `Delay` | Delays each channel by `delayTime` clamped to `[0, maxDelayTime]`, then applies `gain`. As in Web Audio, `maxDelayTime` is capped at 180 s. Memory grows with the audio received, up to that maximum. |
| `DynamicsCompressor` | Applies soft-knee compression using `threshold`, `knee`, `ratio`, `attack`, `release`, and `gain`. Threshold ranges from −100 to 0 dB and ratio from 1 to 20, following the X3D UOM and the cited Web Audio Recommendation. The knee starts at threshold. Attack and release set the time per 10 dB of gain change. The next tick publishes the nonnegative attenuation in dB, or zero after a silent block. |
| `WaveShaper` | Looks up each sample in the current `curve` by linear interpolation and applies `gain`. An empty curve applies gain alone. `2X` and `4X` shape at that multiple of the render rate (see [Oversampling](#oversampling)). |
| `Analyser` | Passes PCM through unchanged. The processing `gain` scales the analysis samples, and the timing fields control when measurements update. |
| `Convolver` | Applies `buffer` as one mono impulse response at the render sample rate to each input channel and applies `gain`. The installed response uses the `normalize` value captured when the buffer is written. The flat Part 1 `buffer` field is read as one channel. For a stereo impulse-response matrix, split the input and route each input-to-output path through a separate mono `Convolver`, then merge the two output channels. |

Disabled processors pass the mixed input through. A bypassed analyser keeps
its last snapshot.

A processor can keep rendering for `tailTime` seconds after its last input
stops supplying frames or its own clock stops.

- Zero samples from a running source are ordinary PCM.
- A finite buffer can end within a render block, and one processor's tail can
  feed another processor. The first sample at or after the tail duration is
  silent.
- Gain and Analyser always have a zero tail (§16.4.12, §16.4.1). A stopped Gain
  emits silence. A stopped Analyser passes PCM through with measurement
  suspended.
- A negative or non-finite `tailTime` is zero.
- Starting again ends the tail. Pausing suspends processing without a tail.

`tailTime`, `loopStart` and `loopEnd` are SFFloat, so a value within float
precision of a whole sample frame means that frame.

### Oversampling

`2X` and `4X` interpolate the input by that factor (zero-stuffing and a
32 × factor tap Blackman-windowed sinc low-pass with its cutoff at 0.45 of the
render Nyquist), apply the curve at the higher rate, filter again, and keep
every second or fourth sample. Harmonics the curve creates above the render
Nyquist are filtered instead of folding back. The filters delay the output by
31.75 render samples. Changing `oversample` or switching into or out of an
empty curve restarts the filter history.

An active convolver with an empty `buffer` emits silence. Replacing `buffer`
or stopping the convolver with a zero `tailTime` clears its history; with a
tail it clears when the tail ends. Pausing holds it until playback
resumes. With `normalize` true, the backend applies Web Audio's equal-power
impulse response scaling. A nonfinite impulse tap contributes zero.

The built-in backend uses uniformly partitioned overlap-save convolution with
no added latency. The first partition of B taps runs in direct form, and the
remaining partitions multiply input spectra from a frequency-domain delay line.
B is the power of two nearest `sqrt(8 × length)`, clamped to 64–4096, so a
2-second impulse response at 48 kHz costs about 2,000 operations per sample and
channel instead of 96,000.

### Analyser data

The backend applies a Blackman window and a radix-2 FFT to the latest input
samples. For analysis it mixes every channel to mono by the
[speaker rules](#channel-routing), whatever the node's own
`channelInterpretation`. The output keeps its channels. It clamps `fftSize` to 32–32768 and rounds down to
a power of two. `smoothingTimeConstant` blends magnitude with the previous
analysis per render. The latest window has zero padding before the start of
the input. Increasing the FFT size includes earlier samples received
while the node was active, up to 32768 samples. Resizing resets spectral smoothing.

| Snapshot member | Values |
|---|---|
| `floatFrequencyData` | `fftSize / 2` bins in decibels. Silence is negative infinity. |
| `byteFrequencyData` | The same bins mapped from `minDecibels`–`maxDecibels` to 0–255. An invalid range uses −100 to −30 dB. |
| `floatTimeDomainData` | `fftSize` PCM samples, oldest first. |
| `byteTimeDomainData` | The same samples mapped by `128 * (1 + sample)` and clipped to 0–255. |

On the tick after render, `SoundSystem` delivers a changed
`frequencyBinCount` through the binding's input/output field. The four arrays
are Web Audio methods, not X3D fields, so the host reads them through
`analyserData()`.

## Channel routing

| Node | Built-in behavior |
|---|---|
| `ChannelMerger` | Mixes each of the first 32 `children` to mono, applies `gain`, and places it in the corresponding channel of one output stream. Empty child slots contribute silence. Disabled, it mixes its inputs as any node does, without `gain`. |
| `ChannelSplitter` | Exposes the mixed channels separately. Each `outputs` entry receives the mono channel at its index. Entries beyond the available bus width receive silence while enabled. Wire those receiving nodes downstream to hear their output. A direct child connection can carry the mixed block to a `ChannelSelector`. Disabled, every output receives the whole input. |
| `ChannelSelector` | Emits the zero-based `channelSelection` as mono after mixing the inputs. A missing channel emits silence. Disabled, it passes every channel through without `gain`. |

| `channelCountMode` | Mixing width |
|---|---|
| `MAX` | Widest input, or the slot count for a merger. |
| `CLAMPED_MAX` | The smaller of `MAX` and the configured count. |
| `EXPLICIT` | The configured count. |

After a render, the next tick publishes the widest input on the output-only
`channelCount` field. A selector receiving stereo reports two even though its
output is mono. A merger counts its input slots, including silent slots.
Buses carry 1 to 32 channels. Direct backend users can configure a mixing
width of 1 to 32 with `NodeParams::channelCount` or `Param::ChannelCount`.
Scene nodes use two for the configured width, since `channelCount` is
output-only.

`SPEAKERS` follows the Web Audio up-mix and down-mix rules between mono,
stereo, quad (L R SL SR), and 5.1 (L R C LFE SL SR); for example, 5.1 to
stereo is L + √½(C + SL) and R + √½(C + SR), dropping LFE, and quad to stereo
averages each front channel with its surround. To mono, 5.1 is
√½(L + R) + C + ½(SL + SR) and quad the average of its channels. Other widths, and every width
with `DISCRETE`, copy channel *i* to channel *i*: extra input channels are
dropped and extra output channels are silent. A destination mixes to the
host's requested width using the speaker rules and applies
`AudioDestination.gain`.

## Spatial sound

`SpatialSound` mixes graph inputs before panning. Its equal-power path mixes
to at most two channels and pans by horizontal azimuth. With `spatialize` FALSE
it keeps the channels of a wider input. `enableHRTF` selects
the [HRTF path](#hrtf) when spatialization is enabled. The panner takes the
source's world `location` and the listener's world `position` and `orientation`.

The Linear, Inverse, and Exponential distance models hold the gain reached at
`maxDistance` for more distant sources. Cone gain interpolates between the
inner and outer angles. `intensity` uses the same decibel mapping as
[classic Sound](#sound-node).

| Listener source | Rule |
|---|---|
| Host override | `setListener` wins over the scene. |
| Scene | The first enrolled `ListenerPointSource` in the SpatialSound's layer that is `enabled` and `isActive`. Its start and stop lifecycle runs in `SoundTimeSystem`. |
| None | The current view of the SpatialSound's layer (§16.4.13), as for `Sound`. |

Separate layers can use separate listeners at the same time. A listener
change resets Doppler history for its panner. Classic `Sound` plays to the
view. `SoundSystem::listener()` reports the default layer's listener or the
global host override.

A `ListenerPointSource` connected as an audio graph input mixes each traversed
`Sound` and `SpatialSound` placement in its layer from its own pose. A
processing node or destination can consume this signal. Connected listeners
share the authored sources and keep separate spatialization and PCM cursors.
The listener's gain applies to its own mix. Its mix is silent while it is
disabled or inactive.

The application supplies and drives the `AudioOutputSink` for stream
destinations. The host controls whether streams from external scenes or
prototypes may be recorded or forwarded.

With `trackCurrentView` enabled, the listener takes its pose from the viewer
in its layer. The panner applies source `gain` and `intensity` and listener
`gain`. The cone is centred on the transformed `direction`. Its gain falls
linearly from one at half the inner angle to `coneOuterGain` at half the
outer angle. Setting `spatialize` to false centres the output.

| Doppler input | Behavior |
|---|---|
| `SpatialSound.dopplerEnabled`, `ListenerPointSource.dopplerEnabled` | Either flag enables pitch shift from source and listener motion. |
| Classic `Sound` | Shifts while its listener source (the table above) has `dopplerEnabled`. The motion is between the Sound and the view it plays to. In the mix of a connected `ListenerPointSource` it is between the Sound and that listener. |
| Successive scene ticks | The runtime divides each world-space position change by the time between ticks. The first sample and non-increasing timestamps yield zero velocity. |
| Jumps | A step implying 343 m/s or more (a teleporting `Transform`, a viewpoint jump, a write to a position) yields zero velocity for that endpoint and tick. Binding another viewpoint while the listener has `trackCurrentView` yields zero velocity for that tick. |
| Speed of sound | 343 m/s. The backend projects both velocities along the listener-to-source line, clamps each projection to ±95% of the speed of sound, and applies `(343 + listenerRadialSpeed) / (343 + sourceRadialSpeed)` to oscillator frequency or PCM playback rate. |

### HRTF

With `enableHRTF` true and `spatialize` true, the panner renders each ear
through Brown and Duda's structural model of a spherical head instead of
equal-power panning:

| Stage | Per ear |
|---|---|
| Interaural delay | Woodworth: (a/c)(1 − cos γ) when the angle γ between the source and the ear axis is under 90°, else (a/c)(1 + γ − π/2), with c = 343 m/s. |
| Head shadow | One-pole, one-zero filter (β + αs)/(β + s), β = 2c/a, by the bilinear transform. α runs from 2 facing the ear to 0.1 at 150°, so the far ear loses high frequencies; low frequencies keep unity gain. |
| Pinna | Five echoes with gains 0.5, −1, 0.5, −0.25, 0.25 and delays that follow azimuth and elevation, which give front, back, and height cues. |

The head radius a is half of `ListenerPointSource.interauralDistance`, or
0.0875 m when it is 0, clamped to 0.005–1 m. Delays glide across each render
block as the source or listener moves. A source at the listener's position is
heard straight ahead. Distance, cone, gain, and Doppler apply as for panning.

### Sound node

Classic `Sound` uses its layer's viewer pose and the transformed ellipsoids
defined by `minFront`, `minBack`, `maxFront`, and `maxBack`. The runtime
reads those fields each tick so routes can animate them. At zero `intensity`
the output is silent, and positive values follow the recommended decibel
ramp. When `spatialize` is true, §16.2.3's squared pan factors apply to the
left and right channels using the listener's horizontal azimuth; a wider input
is first mixed to stereo by the [speaker rules](#channel-routing). With
`spatialize` false, a mono signal is centred and stereo or wider input
keeps its channels.

Only traversed scene placements of `Sound` and `SpatialSound` are audible.
The runtime pans each placement using its transform and layer listener pose,
then mixes the placements of a shared emitter into its existing destination.
During rendering, a hidden placement continues pulling its input graph so
playback resumes in phase when a Switch, LOD, or layer makes it visible again.

A `Sound` or `SpatialSound` with `enabled` FALSE renders silence and is never
an active voice.

## Voices and priority

Each update ranks every enrolled `Sound` and `SpatialSound` as a
`SoundVoice`, by the §16.2.2 keys:

| Order | Key |
|---|---|
| 1 | Active voices first: a source feeding the node, through any processing nodes, is active and not paused |
| 2 | Decreasing `priority` (clamped to [0, 1]) |
| 3 | For priority above 0.5, decreasing `startTime` of `Sound.source`, or the latest active graph source when there is no assigned media source |
| 4 | Decreasing level at the listener: authored `intensity` times ellipsoid attenuation for Sound. SpatialSound uses the distance model, cone, `intensity` and `gain`. Shared nodes use the strongest audible placement. |

| `SoundVoice` field | Meaning |
|---|---|
| `node`, `destination` | The Sound or SpatialSound and its render index |
| `enabled` | Its `enabled` field. A disabled voice is never active. |
| `traversed` | Whether the emitter has a traversed scene placement. An emitter hidden by scene traversal is never active. |
| `priority`, `active`, `startTime`, `level` | The ranking keys |
| `playing` | Within `maxVoices()` (every active voice when there is no limit) |

With `setMaxVoices(n)`, the first `n` active voices play and the destinations
of the others are disabled, so they render silence until they rank in again.
A host that mixes destinations itself can read `voices()` to apply the same
choice. A SpatialSound nested inside an `AudioDestination` graph is part of
that destination and is not a voice.

## Sources

| Node | Input and playback |
|---|---|
| `OscillatorSource` | Plays a sine, another built-in waveform or a custom `periodicWave` at `frequency`, `detune` and `gain`. See [Oscillator waves](#oscillator-waves). |
| `AudioClip` | Tries `url` entries through `setAssetResolver` and decodes bytes through `setAudioDecoder`, once `load` is TRUE (§9.3.2). Pending loads retry each tick. A changed URL or `load` value invalidates the previous PCM, and `duration_changed` reports the unpitched duration or minus one while unavailable. PCM starts at the current clip phase after a late decode or missed audio pulls. Consecutive pulls at one scene timestamp advance continuously. Playback uses `gain` and the `pitch` captured at activation. A non-looping clip plays one pass. |
| `BufferAudioSource` | Plays authored `buffer` PCM, or the audio of a `url` when `buffer` is empty. See [Buffers](#buffers). |
| `StreamAudioSource` | Plays the host input opened for `streamIdentifier`, scaled by `gain`, while enabled and active. `channelCount` reports the latest measured width and resets to zero when the input changes or is unavailable. |
| `MicrophoneSource` | Plays the host input opened for `mediaDeviceID`, scaled by `gain`, while enabled and active. |
| `MovieTexture` | Plays the track that the host passes to `setMovieTrack` when it opens the movie, a `PcmTrack` read while it plays. The playhead follows the movie's clock: it starts at the current picture after a late load, and seeks, loops and reverses with it. Playback uses `gain` and plays at `speed` × `pitch`, both captured at activation. The host also reports the duration and `hasSound` ([Movies](extract-textures.md#movies)). |

### Oscillator waves

- Built-in waveforms use the Web Audio Fourier phase and omit harmonics above Nyquist.
- A custom wave gives real and imaginary harmonic terms. It ignores the DC bin and terms from the
  8,192nd on, uses zero for an omitted array, and normalizes the peak on an oversampled grid.
- Supplied custom arrays need at least two entries, and equal length when both are present. An
  invalid pair renders silence until corrected.
- A disabled `PeriodicWave` is ignored, leaving a sine.
- Waveform and pitch changes keep the phase. A new run after stopping starts at zero phase.

### Buffers

| Part | Behaviour |
|---|---|
| Authored `buffer` | Read as consecutive channel planes, kept separate. It takes precedence over a URL. A change to the PCM, channel count or sample rate replaces the buffer |
| `url` | Loads decoded channel planes when `buffer` is empty and `load` is TRUE, and posts the decoded `sampleRate`. Setting `load` to FALSE or changing `url` releases the old audio |
| `bufferDuration` | The frame count divided by the sample rate. An authored rate of zero uses 44100 Hz for DSP and leaves the duration unknown to the lifecycle |
| `length`, `bufferlength`, `bufferLength` | Frames |
| `channelCount` | The output width |
| Speed | `playbackRate` × detune, captured at activation, with `gain`. A negative rate plays in reverse |
| End | A non-looping source is silent after the final frame |

With `loop`, playback wraps from `loopEnd` to `loopStart`, in seconds:

| Loop region | Plays |
|---|---|
| `loopEnd` zero or past the end | To the end of the buffer |
| `loopStart` at or beyond the end | Repeats the final frame |
| `loopEnd` before `loopStart`, within the buffer | Loops the whole buffer |

### Audio files

A missing resolver or audio decoder leaves the associated file sources silent
and pending: they load once the host sets them. An
[autoRefresh](system-asset-io.md#autorefresh) of an AudioClip or a url
BufferAudioSource decodes the media again and swaps the new
Buffer in once it is Ready. A BufferAudioSource refresh tries its selected
URL first, then falls back to the other entries in order.
`io::wav::makeWavDecoder()` decodes WAV integer PCM or float samples into separate
channel planes. `io::plmpeg::Movie::sound()` is the MP2 track of an MPEG
program stream. `firstAudioDecoderOf({...})` tries several decoders in order.

`io::mpg123::makeMpg123AudioDecoder()` decodes MP3 with the system libmpg123, an
optional library that no default build needs. Build it with
`-DX3D_CPP_BUILD_MPG123=ON` and link `x3d_mpg123`. `x3d run`, `x3d_scene_run` and an
audio-enabled C ABI session then also play MP3 files. It leaves out the
encoder padding a LAME header declares, so a loop has no gap, and rejects a file
whose rate or channel count changes midway or that decodes to more than 2^28 samples
(about 50 minutes of 44.1 kHz stereo).

| Other field or node | Limit |
|---|---|
| `AudioClip.description`, `BufferAudioSource.description` | Unused. |
| `AcousticProperties` | The SDK exposes surface coefficients on `MaterialDesc::acoustic` ([Extract](extract.md)). A C++ acoustic backend can use `X3DExecutionContext::collide` in the active navigation layer to locate a surface, including a `Collision.proxy`, then resolve its material. The built-in panner models distance and direction. |
| `AudioDestination.maxChannelCount` | Limits the destination mix, including zero for silence. Fixed-width render calls keep their requested layout. The host supplies the endpoint and chooses its format. |
| `StreamAudioSource.channelCountMode`, `channelInterpretation` | These govern input mixing, and a source has no inputs. |

## Live audio

| Hook | Contract |
|---|---|
| `AudioInputOpener` | Called with an `AudioStreamRequest` (kind `Stream` or `Microphone`, the node, `streamIdentifier`, `mediaDeviceID`) when the source is built and when either field changes. It returns an `AudioInputCallback`, or null when the stream is unavailable. |
| `AudioInputCallback` | Called once per audio block in the built-in backend while the source is enabled and active. It writes the requested frames at the render rate, interleaved, and returns 1 to 32 channels. Missing frames are silent. A panner's Doppler pitch does not apply to live input. |
| `AudioOutputSink` | Receives an `AudioStreamOutput` per stream destination for each `renderStreams` or `renderAllDestinations` call: the node, `streamIdentifier`, `mediaDeviceID`, frame count, channel count, rate and samples. |

`SoundTimeSystem` runs the start, stop, pause and resume lifecycle for stream
and microphone sources and for `ListenerPointSource`. A disabled destination renders silence. Each update
sets a destination's `isActive` to whether it is enabled and was rendered
since the previous update.

## Source and tests

| Path or target | Role |
|---|---|
| `runtime/sound/AudioBackend.hpp` | Node kinds, initial parameters and the backend interface. |
| `runtime/sound/AudioBackend.cpp` | Default methods mute detached nodes, report unavailable measurements and adapt mono or stereo rendering to multichannel and batch requests. |
| `runtime/sound/SoundSystem.hpp`, `runtime/sound/SoundSystem.cpp` | Scene attachment, graph connections, tick updates and destination rendering. |
| `runtime/sound/SoundSystemProcessing.cpp` | Node creation, parameter updates, channel counts and analyser readback. |
| `runtime/sound/SoundSystemSources.cpp` | Oscillator waveforms, media loading, buffer playback and live inputs. |
| `runtime/sound/SoundSystemSpatial.cpp` | Listener and emitter poses, placement mixes and voice ranking. |
| `runtime/sound/Attenuation.hpp` | Ellipsoid, distance and cone level at the listener. |
| `runtime/sound/dsp/BuiltinDspBackend.cpp` | Graph traversal, channel mixing and destination output. |
| `runtime/sound/dsp/BuiltinDspBackendSources.cpp` | Oscillator synthesis, buffer sampling and live input. |
| `runtime/sound/dsp/BuiltinDspBackendSpatial.cpp` | Panning, attenuation, Doppler and binaural rendering. |
| `runtime/sound/dsp/BuiltinDspBackendProcessing.cpp` | Filters, delay, compression, convolution, wave shaping and processor tails. |
| `runtime/sound/dsp/BuiltinDspBackendAnalysis.cpp` | FFT, analyser snapshots and meter readback. |
| `runtime/sound/AudioDecoder.hpp` | Injected decoder from bytes to planar PCM. |
| `runtime/sound/PcmTrack.hpp` | A track that a Buffer reads while it plays. |
| `runtime/sound/AudioStreams.hpp` | Live input requests and opener, stream destination blocks and sink. |
| `x3d_sound_system` | Graph construction, parameters, spatial rendering, and PCM playback. |
| `x3d_sound_immersive_*` | WAV decoding, AudioClip, BufferAudioSource, MovieTexture audio, and classic Sound. |
| `x3d_sound_priority` | Voice ranking and `setMaxVoices`. |
| `x3d_sound_enabled` | `enabled` on Sound, SpatialSound, channel nodes and PeriodicWave; MovieTexture `gain` and `pitch`. |
| `x3d_sound_breadth_*` | Analyser windows, processor timing and metering, impulse responses, channel routing, SpatialSound, listener capture, live input, and stream output. |
| `x3d_sound_breadth` | HRTF, `tailTime`, 32-channel buses, live rewiring, and oversampling. |

The scene runner can install the WAV decoder and offline DSP backend.
Audio feed assertions check the first destination's stereo RMS. SoundSystem
publishes channel and destination observations in graph enrollment order.

## Related

- [ADR-0020 · AudioBackend](../../explanation/decisions/0020-sound-seam.md)
- [ADR-0026 · Backend swap test and amendment](../../explanation/decisions/0026-audiobackend-second-backend-swap-test.md)
- [ADR-0050 · Decoded PCM and Sound ellipsoids](../../explanation/decisions/0050-audio-pcm-and-ellipsoid-seam.md)
- [ADR-0087 · Analyser snapshots and Convolver impulse responses](../../explanation/decisions/0087-audio-analysis-and-convolution.md)
- [ADR-0090 · Live audio through host hooks](../../explanation/decisions/0090-live-audio-host-hooks.md)
- [ADR-0105 · Binaural HRTF, tails, and wide buses](../../explanation/decisions/0105-binaural-tails-and-wide-buses.md)
- [Seam matrix](../seam-matrix.md)
