//! The user's microphone, for a world that may hear it.
use anyhow::{Context, Result, ensure};
use cpal::{
    FromSample, Sample, SampleFormat, SizedSample, Stream, StreamConfig,
    traits::{DeviceTrait, HostTrait, StreamTrait},
};
use rtrb::{Consumer, Producer, RingBuffer};
use std::{
    collections::VecDeque,
    sync::{
        Arc, Mutex, MutexGuard, PoisonError,
        atomic::{AtomicBool, Ordering},
    },
    time::{Duration, Instant},
};
use x3d::AudioInput;

/// A world that has not listened for so long lets go of the microphone.
const IDLE: Duration = Duration::from_secs(1);
/// The time between two tries to open it.
const AGAIN: Duration = Duration::from_secs(5);
/// Sound that waits longer than this is dropped, in seconds.
const LATEST: f32 = 0.2;

/// What the window shows of it.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub enum Use {
    #[default]
    None,
    /// The world listens, and the user has not said whether it may.
    Asking,
    On,
}

#[derive(Default)]
struct Heard {
    allowed: Option<bool>,
    listened: Option<Instant>,
    /// The microphone's part of the sound under way, one channel.
    block: Vec<f32>,
}

/// What a world and the engine share.
#[derive(Clone, Default)]
pub struct Ear(Arc<Mutex<Heard>>);
impl Ear {
    fn heard(&self) -> MutexGuard<'_, Heard> {
        self.0.lock().unwrap_or_else(PoisonError::into_inner)
    }
    /// The world's end. Every microphone in it is the same one.
    pub fn input(&self) -> AudioInput {
        let ear = self.clone();
        Box::new(move |request, samples| {
            if !request.microphone {
                return false;
            }
            let mut heard = ear.heard();
            heard.listened = Some(Instant::now());
            let ready = !heard.block.is_empty();
            for (to, from) in samples.iter_mut().zip(&heard.block) {
                *to = *from;
            }
            ready
        })
    }
    pub fn allow(&self, allowed: bool) {
        self.heard().allowed = Some(allowed);
    }
    /// Takes over the answer given for the same file before it changed.
    pub fn keep_answer(&self, old: &Self) {
        let allowed = old.heard().allowed;
        self.heard().allowed = allowed;
    }
}

struct Capture {
    queue: Consumer<f32>,
    // Samples around the place in the capture that comes next.
    waiting: VecDeque<f32>,
    /// Of the way from the first waiting sample to the second.
    at: f32,
    rate: f32,
    ended: Arc<AtomicBool>,
    _stream: Stream,
}

fn record<T: SizedSample>(
    device: &cpal::Device,
    config: StreamConfig,
    mut queue: Producer<f32>,
    ended: Arc<AtomicBool>,
) -> Result<Stream>
where
    f32: FromSample<T>,
{
    let channels = usize::from(config.channels);
    let take = move |data: &[T], _: &cpal::InputCallbackInfo| {
        for frame in data.chunks_exact(channels) {
            let sum: f32 = frame.iter().map(|&s| f32::from_sample(s)).sum();
            // Nobody listens fast enough: this is lost.
            let _ = queue.push(sum / channels as f32);
        }
    };
    let failed = move |error: cpal::Error| {
        if crate::sound::ends(error.kind()) {
            ended.store(true, Ordering::Relaxed);
        }
    };
    Ok(device.build_input_stream(config, take, failed, None)?)
}

impl Capture {
    fn open() -> Result<Self> {
        let device = cpal::default_host()
            .default_input_device()
            .context("there is none")?;
        let supported = device.default_input_config()?;
        let format = supported.sample_format();
        let config: StreamConfig = supported.into();
        let rate = config.sample_rate;
        ensure!(config.channels > 0 && rate > 0, "it has no channels");
        let (queue, taken) = RingBuffer::new(rate as usize);
        let ended = Arc::<AtomicBool>::default();
        let stream = match format {
            SampleFormat::F32 => record::<f32>(&device, config, queue, ended.clone())?,
            SampleFormat::I16 => record::<i16>(&device, config, queue, ended.clone())?,
            SampleFormat::I32 => record::<i32>(&device, config, queue, ended.clone())?,
            SampleFormat::U8 => record::<u8>(&device, config, queue, ended.clone())?,
            other => anyhow::bail!("it gives {other} samples"),
        };
        stream.play()?;
        Ok(Self {
            queue: taken,
            waiting: VecDeque::new(),
            at: 0.,
            rate: rate as f32,
            ended,
            _stream: stream,
        })
    }
    fn read(&mut self, block: &mut [f32], rate: f32) {
        while let Ok(sample) = self.queue.pop() {
            self.waiting.push_back(sample);
        }
        resample(&mut self.waiting, &mut self.at, self.rate / rate, block);
        let latest = (self.rate * LATEST) as usize;
        let late = self.waiting.len().saturating_sub(latest);
        self.waiting.drain(..late);
    }
}

// Steps through the waiting samples, and lets go of the ones behind. What is
// not here yet is silence.
fn resample(waiting: &mut VecDeque<f32>, at: &mut f32, step: f32, block: &mut [f32]) {
    for to in block {
        let (Some(a), Some(b)) = (waiting.front(), waiting.get(1)) else {
            *to = 0.;
            continue;
        };
        *to = a + (b - a) * *at;
        *at += step;
        let passed = (*at as usize).min(waiting.len());
        waiting.drain(..passed);
        *at = at.fract();
    }
}

/// The microphone while a world uses it.
#[derive(Default)]
pub struct Microphone {
    capture: Option<Capture>,
    tried: Option<Instant>,
}
impl Microphone {
    /// Before a stretch of the world's sound: what the microphone has for it.
    pub fn prepare(&mut self, ear: &Ear, frames: usize, rate: f32) {
        let mut heard = ear.heard();
        heard.block.clear();
        if let Some(capture) = &mut self.capture {
            heard.block.resize(frames, 0.);
            capture.read(&mut heard.block, rate);
        }
    }
    /// Opens or closes it, as the world listens and the user allows. Comes with
    /// why it does not open, once.
    pub fn follow(&mut self, ear: &Ear) -> (Use, Option<String>) {
        let (allowed, listens) = {
            let heard = ear.heard();
            let listens = heard.listened.is_some_and(|at| at.elapsed() < IDLE);
            (heard.allowed, listens)
        };
        if !listens || allowed != Some(true) {
            *self = Self::default();
            let asking = listens && allowed.is_none();
            return (if asking { Use::Asking } else { Use::None }, None);
        }
        let gone = |capture: &Capture| capture.ended.load(Ordering::Relaxed);
        if self.capture.as_ref().is_some_and(gone) {
            self.capture = None;
        }
        let mut problem = None;
        if self.capture.is_none() && self.tried.is_none_or(|at| at.elapsed() > AGAIN) {
            let first = self.tried.replace(Instant::now()).is_none();
            match Capture::open() {
                Ok(capture) => self.capture = Some(capture),
                Err(error) if first => problem = Some(format!("no microphone: {error:#}")),
                Err(_) => {}
            }
        }
        let on = self.capture.is_some();
        (if on { Use::On } else { Use::None }, problem)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_ramp_stays_a_ramp_at_another_rate() {
        for step in [0.5, 0.919, 1., 3.] {
            let mut waiting: VecDeque<_> = (0..1000).map(|n| n as f32).collect();
            let (mut at, mut heard) = (0., Vec::new());
            for size in [7, 100, 64] {
                let mut block = vec![0.; size];
                resample(&mut waiting, &mut at, step, &mut block);
                heard.extend(block);
            }
            for (i, value) in heard.iter().enumerate() {
                assert!((value - i as f32 * step).abs() < 0.01, "{step} {i} {value}");
            }
        }
        let (mut waiting, mut block) = (VecDeque::from([1., 1.]), [9.; 4]);
        resample(&mut waiting, &mut 0., 1., &mut block);
        assert_eq!(block, [1., 0., 0., 0.]);
    }
}
