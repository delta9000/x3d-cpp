from __future__ import annotations

import math
import random

import pytest

from tests._spec_test_detail import outs_at
from tests.spec_models import framework as fw
from tests.spec_models import (
    sound,
    sound_analysis,
    sound_motion,
    sound_signals,
    sound_spatial,
    sound_timeline,
)

AUDIO_CLOCK = fw.Clock(125, 0.0, 6)


def test_clip_cycle_uses_pitch_and_ignores_changes_while_active() -> None:
    clock = fw.Clock(8, 0.0, 36)
    model = sound.AudioClipTimeline(random.Random(0), clock)
    model.start_tick = 4
    model.kind, model.duration, model.initial_pitch = "finite", 1.0, 1.0
    model.stop_tick = model.pause_tick = None
    p = model.predict([fw.Send(1, "Clip.pitch", "SFFloat", 2.0),
                       fw.Send(5, "Clip.pitch", "SFFloat", 4.0)])
    assert outs_at(p, 0, "Clip.duration_changed") == [((1.0,), "duration", fw.MUST)]
    assert outs_at(p, 4, "Clip.isActive") == [((True,), "activate", fw.MUST)]
    assert outs_at(p, 5, "Clip.pitch") == []
    assert p.stored[5]["Clip.pitch"][0].values == (2.0,)
    assert outs_at(p, 8, "Clip.isActive") == [((False,), "cycle", fw.MUST)]


def test_sound_ray_from_focus_and_decibel_attenuation() -> None:
    assert sound.ellipsoid_radius(10, 5, 1) == pytest.approx(10)
    assert sound.ellipsoid_radius(10, 5, -1) == pytest.approx(5)
    assert sound.ellipsoid_radius(10, 5, 0) == pytest.approx(20 / 3)
    inner, outer = (2, 1), (10, 5)
    assert sound.sound_attenuation(6, 1, inner, outer) == pytest.approx(1 / math.sqrt(10))
    assert sound.sound_attenuation(3, -1, inner, outer) == pytest.approx(1 / math.sqrt(10))
    assert sound.sound_attenuation(1.5, 0, inner, outer) == pytest.approx(10 ** (-1 / 32))
    assert sound.sound_attenuation(11, 1, inner, outer) == 0


def test_spatial_sound_distance_curves_at_three_reference_distances() -> None:
    assert sound.spatial_attenuation("LINEAR", 6, 2, 10, 1) == pytest.approx(0.5)
    assert sound.spatial_attenuation("INVERSE", 6, 2, 10, 1) == pytest.approx(1 / 3)
    assert sound.spatial_attenuation("EXPONENTIAL", 6, 2, 10, 2) == pytest.approx(1 / 9)


def test_biquad_first_samples_of_an_impulse() -> None:
    # At a quarter of the sample rate cos w0 = 0 and sin w0 = 1; Q = 1 gives alpha = 1/2.
    low = sound_signals.biquad_coefficients("LOWPASS", 2000, 1, 0)
    assert low == pytest.approx((1 / 3, 2 / 3, 1 / 3, 0, 1 / 3))
    # y0 = 1/3, y1 = 2/3, y2 = 1/3 - y0 / 3, y3 = -y1 / 3
    assert sound_signals.biquad([1, 0, 0, 0], low) == pytest.approx([1 / 3, 2 / 3, 2 / 9, -2 / 9])
    # A peak of 20 log10(4) dB: A = 2, so b0 = 1 + A / 2 = 2 and a0 = 1 + 1 / (2 A) = 1.25.
    peak = sound_signals.biquad_coefficients("PEAKING", 2000, 1, 40 * math.log10(2))
    assert peak == pytest.approx((1.6, 0, 0, 0, 0.6))


@pytest.mark.parametrize("kind, at_zero, at_nyquist", [
    ("LOWPASS", 1, 0), ("HIGHPASS", 0, 1), ("BANDPASS", 0, 0), ("NOTCH", 1, 1), ("ALLPASS", 1, 1),
    ("PEAKING", 1, 1), ("LOWSHELF", 4, 1), ("HIGHSHELF", 1, 4),
])
def test_biquad_gain_at_the_ends_of_the_spectrum(kind, at_zero, at_nyquist) -> None:
    b0, b1, b2, a1, a2 = sound_signals.biquad_coefficients(kind, 1000, 2, 20 * math.log10(4))
    assert (b0 + b1 + b2) / (1 + a1 + a2) == pytest.approx(at_zero, abs=1e-9)
    assert (b0 - b1 + b2) / (1 - a1 + a2) == pytest.approx(at_nyquist, abs=1e-9)


def test_processors_on_a_few_samples() -> None:
    assert sound_signals.delayed([4, 8, 0], 1.25) == pytest.approx([0, 3, 7])
    assert [sound_signals.shape(x, [-1, 0, 0.5]) for x in (-2, -0.5, 0.5, 2)] == [-1, -0.5, 0.25, 0.5]
    assert sound_signals.convolved([1, 2, 0], [0.5, 0, 1]) == [0.5, 1, 1]
    # The RMS of 0.5 0.5 is 0.5.
    assert sound_signals.response_scale([0.5, 0.5], 44100) == pytest.approx(0.0025)


def test_compressor_gain_moves_ten_decibels_in_its_attack_and_release_times() -> None:
    model = sound_signals.CompressorSignal(random.Random(0), fw.Clock(125, 0.0, 16))
    model.now = {"threshold": -20.0, "ratio": 2.0, "attack": 0.01, "release": 0.02, "gain": 1.0, "knee": 0.0}
    model.planes = [[1.0] * 100 + [0.1] * 200]
    _, moves = model.envelope([])
    # 20 dB over at 2:1 asks for 10 dB, 80 frames away at 8 kHz; back takes 160.
    assert moves[39][1] == pytest.approx(5)
    assert moves[79][1] == moves[99][1] == pytest.approx(10)
    assert moves[179][1] == pytest.approx(5)
    assert moves[259][1] == pytest.approx(0, abs=1e-9)


def test_oscillator_series() -> None:
    assert sound_signals.harmonics("SQUARE", 3)[1] == (0, 0)
    assert sound_signals.harmonics("SQUARE", 3)[2][1] == pytest.approx(4 / (3 * math.pi))
    assert sound_signals.harmonics("SAWTOOTH", 2)[1][1] == pytest.approx(-1 / math.pi)
    assert sound_signals.harmonics("TRIANGLE", 3)[2][1] == pytest.approx(-8 / (9 * math.pi ** 2))
    assert sound_signals.wave_value([(1, 0), (0, 1)], 0.125) == pytest.approx(math.sqrt(0.5) + 1)
    assert sound_signals.detuned(440, 1200) == 880


def test_a_loop_runs_to_its_end_and_returns_to_its_start() -> None:
    model = sound_signals.BufferPlayback(random.Random(0), AUDIO_CLOCK)
    model.sample_rate, model.rate, model.detune = 8000, 1.0, 0.0
    model.loop, model.frames, model.loop_start, model.loop_end = True, 128, 40, 64
    at = model.positions()
    assert at[62:66] == [62, 63, 40, 41]
    assert model.seams()[:2] == [64, 88]
    model.loop, model.loop_start, model.loop_end = False, 0, 0
    assert model.positions()[126:130] == [126, 127, -1, -1]


def test_speaker_mixes() -> None:
    assert sound_signals.mixed([1], 6) == [0, 0, 1, 0, 0, 0]
    assert sound_signals.mixed([1, 2, 3, 4], 2) == [2, 3]
    assert sound_signals.mixed([1, 2, 3, 4], 2, discrete=True) == [1, 2]
    half = math.sqrt(0.5)
    assert sound_signals.mixed([1, 2, 4, 8, 2, 6], 2) == pytest.approx([1 + 6 * half, 2 + 10 * half])
    assert sound_signals.mixed([1, 2, 3, 6], 1) == [3]
    # The low-frequency channel, 8 here, is dropped.
    assert sound_signals.mixed([1, 2, 4, 8, 2, 6], 1) == pytest.approx([3 * half + 4 + 4])


def test_pan_cone_and_intensity() -> None:
    assert sound_spatial.azimuth((1, 0, -1), (0, 1, 0, 0)) == pytest.approx(45)
    assert sound_spatial.azimuth((1, 0, 1), (0, 1, 0, 0)) == pytest.approx(45)
    # Turned a quarter left, the listener looks along -x.
    assert sound_spatial.azimuth((-1, 0, 0), (0, 1, 0, math.pi / 2)) == pytest.approx(0)
    assert sound_spatial.azimuth((0, 0, -1), (0, 1, 0, math.pi / 2)) == pytest.approx(90)
    # Rolled a quarter to the left, the listener's right ear points up.
    assert sound_spatial.azimuth((0, 1, -1), (0, 0, 1, math.pi / 2)) == pytest.approx(45)
    assert sound_spatial.equal_power([1.0], 0) == pytest.approx((math.sqrt(0.5), math.sqrt(0.5)))
    assert sound_spatial.equal_power([1.0, 0.5], 90) == pytest.approx((0, 1.5))
    assert sound_spatial.equal_power([1.0, 0.5], 0) == pytest.approx((1, 0.5))
    assert sound_spatial.cone_gain(0.75, 1, 2, 0.5) == pytest.approx(0.75)
    assert sound_spatial.intensity_gain(0.5) == pytest.approx(10 ** -0.5)
    assert sound_spatial.intensity_gain(0) == 0


def test_spectrum_of_a_constant_and_of_a_wave() -> None:
    assert sound_analysis.transform([1, 0, 0, 0]) == pytest.approx([1, 1, 1, 1])
    assert sound_analysis.transform([0, 1, 0, 0]) == pytest.approx([1, -1j, -1, 1j])
    # A Blackman window is 0.42 - 0.5 cos + 0.08 cos, so a constant fills three bins.
    assert sound_analysis.spectrum((1.0,) * 32)[:4] == pytest.approx([0.42, 0.25, 0.04, 0], abs=1e-12)
    wave = tuple(math.cos(2 * math.pi * 8 * i / 32) for i in range(32))
    assert sound_analysis.spectrum(wave)[7:10] == pytest.approx([0.125, 0.21, 0.125])


def test_decibels_span_the_bytes() -> None:
    assert sound_analysis.scaled_decibels(0.01, -40, 0) == pytest.approx(0)
    assert sound_analysis.scaled_decibels(0.1, -40, 0) == pytest.approx(127.5)
    assert sound_analysis.scaled_decibels(0, -40, 0) == -math.inf
    assert sound_analysis.magnitude(None) == 0
    assert sound_analysis.magnitude(-20) == pytest.approx(0.1)


def test_doppler_ratio_of_approach_and_retreat() -> None:
    ahead, still = (0, 0, -10), (0, 0, 0)
    # At a third of the speed of sound: approaching c / (c - v) = 3/2, listening (c + v) / c = 4/3.
    third = sound_motion.SPEED_OF_SOUND / 3
    assert sound_motion.doppler_ratio(ahead, (0, 0, third), still) == pytest.approx(1.5)
    assert sound_motion.doppler_ratio(ahead, (0, 0, -third), still) == pytest.approx(0.75)
    assert sound_motion.doppler_ratio(ahead, still, (0, 0, -third)) == pytest.approx(4 / 3)
    assert sound_motion.doppler_ratio(ahead, (0, 0, -third), (0, 0, -third)) == pytest.approx(1)
    assert sound_motion.doppler_ratio(ahead, (third, 0, 0), (0, third, 0)) == pytest.approx(1)


def test_ear_delay_round_a_sphere() -> None:
    assert sound_motion.ear_delay(0, 0.0875) == 0
    # To the side: the radius, and a quarter of the way round.
    assert sound_motion.ear_delay(1, 0.343) == pytest.approx(0.001 * (1 + math.pi / 2))


def test_an_audio_node_leaves_its_pauses_out_of_elapsed_time_8_2_4() -> None:
    model = sound_timeline.AudioNodeTimeline(random.Random(0), fw.Clock(8, 0.0, 16))
    for times in model.first.values():
        times.update(startTime=0.25, stopTime=1.5, pauseTime=0.5, resumeTime=0.0)
    p = model.predict([fw.Send(5, "Level.resumeTime", "SFTime", 1.0),
                       fw.Send(9, "Level.startTime", "SFTime", 9.0)])
    assert outs_at(p, 2, "Level.isActive") == [((True,), "activate", fw.MUST)]
    assert outs_at(p, 3, "Level.elapsedTime") == [((0.125, 0.125), "elapsed", fw.MUST)]
    assert outs_at(p, 4, "Level.isPaused") == [((True,), "pause", fw.MUST)]
    assert outs_at(p, 6, "Level.elapsedTime") == []
    assert outs_at(p, 8, "Level.isPaused") == [((False,), "resume", fw.MUST)]
    # Ran from 0.25 to 0.5 and from 1.0 on; the startTime sent meanwhile is not stored.
    assert outs_at(p, 9, "Level.elapsedTime") == [((0.375, 0.375), "elapsed", fw.MUST)]
    assert p.stored[9]["Level.startTime"][0].values == (0.25,)
    assert outs_at(p, 12, "Level.isActive") == [((False,), "stop", fw.MUST)]


def test_a_stopped_processor_and_its_tail() -> None:
    model = sound_timeline.StoppedProcessorSignal(random.Random(0), AUDIO_CLOCK)
    model.stop, model.tail, model.delay, model.gain = 2, 30, 10, -2.0
    ones = [1.0] * model.length             # 64 of them are heard before the stop
    model.sub = "Echo"
    assert model.process(ones) == [0.0] * 10 + [1.0] * 64 + [0.0] * (model.length - 74)
    model.sub, model.curve = "Shape", [0.5, 0.25, -0.5]
    assert model.process(ones) == [-0.5] * 64 + [0.25] * 30 + [0.0] * (model.length - 94)
    model.sub = "Level"
    assert model.process(ones) == [-2.0] * 64 + [0.0] * (model.length - 64)
    model.sub = "Meter"
    assert model.process(ones) == ones


def test_a_processor_mixes_two_inputs_to_one_width() -> None:
    model = sound_timeline.ProcessorMixSignal(random.Random(0), AUDIO_CLOCK)
    model.sub, model.inputs, model.width, model.pick = "Echo", [[0.25], [0.125, 0.5]], 2, 1
    model.discrete = False
    assert model.signal([])[0][0] == 0.75       # a mono input reaches both sides
    model.discrete = True
    assert model.signal([])[0][0] == 0.5        # or the first channel alone


def test_compressor_knee_meets_the_ratio_line_16_4_11() -> None:
    reduction = sound_signals.CompressorSignal.reduction
    assert reduction(-1.0, 6.0, 4.0) == 0.0
    assert reduction(8.0, 0.0, 4.0) == 6.0          # 8 dB in, 2 dB out
    assert reduction(3.0, 6.0, 4.0) == pytest.approx(0.5625)
    assert reduction(6.0, 6.0, 4.0) == pytest.approx(2.25)
    assert reduction(10.0, 6.0, 4.0) - reduction(6.0, 6.0, 4.0) == pytest.approx(3.0)


def test_a_new_loop_end_turns_playback_back_16_4_5() -> None:
    from tests.spec_models.sound_edits import BufferLoopChange

    model = BufferLoopChange(random.Random(0), AUDIO_CLOCK)
    model.rule, model.fields = "loop-end", {"loop": True, "loopStart": 24, "loopEnd": 260}
    change = fw.Send(4, "Clip.set_loopEnd", "SFTime", 205 / 8000)
    out, _ = model.signal([change])
    assert [round(v * 512) - 1 for v in out[203:207]] == [203, 204, 24, 25]
