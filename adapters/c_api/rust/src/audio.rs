//! Sound from the thread of a session to the callback of a sound device.
use crate::{error::Result, session::Session};
use std::{
    sync::{
        Arc,
        atomic::{AtomicU32, AtomicUsize, Ordering},
    },
    time::Duration,
};

/// A lock-free queue between a session and a sound device, which asks for samples
/// on a thread of its own: `ahead` is how much sound waits in it, and so the
/// longest frame that is not heard as a gap. A tenth of a second suits most
/// programs. The device plays that much later.
///
/// Render once a frame, and fill the device's buffer in its callback:
///
/// ```no_run
/// # use std::time::Duration;
/// # fn play(callback: impl FnMut(&mut [f32]) + Send + 'static) {}
/// # fn run(session: &mut x3d::Session) -> x3d::Result<()> {
/// let (mut pump, mut feed) = x3d::audio_queue(2, 48000., Duration::from_millis(100));
/// // With cpal: device.build_output_stream(config, move |data, _| feed.fill(data, |s| s), ..)
/// play(move |data: &mut [f32]| feed.fill(data, |sample| sample));
/// loop {
///     // session.tick(..), draw, and then
///     pump.render(session)?;
///     # break;
/// }
/// # Ok(())
/// # }
/// ```
///
/// # Panics
/// When `channels` is 0.
pub fn audio_queue(channels: u32, sample_rate: f32, ahead: Duration) -> (AudioPump, AudioFeed) {
    assert!(channels > 0, "sound needs a channel");
    let frames = (sample_rate * ahead.as_secs_f32()).max(1.) as usize;
    let limit = frames * channels as usize;
    let ring = Arc::new(Ring {
        samples: (0..limit.next_power_of_two())
            .map(|_| AtomicU32::new(0))
            .collect(),
        written: AtomicUsize::new(0),
        read: AtomicUsize::new(0),
    });
    let pump = AudioPump {
        ring: ring.clone(),
        limit,
        samples: Vec::new(),
        channels,
        sample_rate,
        volume: 1.,
    };
    (pump, AudioFeed { ring })
}

// The counts go up and wrap. They index a power of two of samples, kept as bits.
struct Ring {
    samples: Box<[AtomicU32]>,
    written: AtomicUsize,
    read: AtomicUsize,
}
impl Ring {
    fn at(&self, count: usize) -> &AtomicU32 {
        &self.samples[count & (self.samples.len() - 1)]
    }
}

/// The session's end of an [`audio_queue`].
pub struct AudioPump {
    ring: Arc<Ring>,
    limit: usize,
    samples: Vec<f32>,
    channels: u32,
    sample_rate: f32,
    /// A factor on every sample, 1 at first.
    pub volume: f32,
}
impl AudioPump {
    /// The frames that the next [`AudioPump::render`] makes: what the device has
    /// played since the last one.
    pub fn frames(&self) -> usize {
        let waiting = (self.ring.written.load(Ordering::Relaxed))
            .wrapping_sub(self.ring.read.load(Ordering::Acquire));
        (self.limit - waiting) / self.channels as usize
    }

    /// Fills the queue from the session, which needs
    /// [`SessionOptions::audio`](crate::SessionOptions::audio). Samples are limited
    /// to 1. Returns the loudest.
    pub fn render(&mut self, session: &mut Session) -> Result<f32> {
        let frames = self.frames();
        self.samples.resize(frames * self.channels as usize, 0.);
        session.render_audio(&mut self.samples, self.channels, self.sample_rate)?;
        let mut written = self.ring.written.load(Ordering::Relaxed);
        let mut peak = 0f32;
        for sample in &self.samples {
            let sample = (sample * self.volume).clamp(-1., 1.);
            peak = peak.max(sample.abs());
            (self.ring.at(written)).store(sample.to_bits(), Ordering::Relaxed);
            written = written.wrapping_add(1);
        }
        self.ring.written.store(written, Ordering::Release);
        Ok(peak)
    }
}

/// The sound device's end of an [`audio_queue`]. It never waits or allocates.
pub struct AudioFeed {
    ring: Arc<Ring>,
}
impl AudioFeed {
    /// Fills a device's buffer, interleaved, with silence where the session is late.
    /// `convert` makes a sample of the device's type.
    pub fn fill<T>(&mut self, buffer: &mut [T], convert: impl Fn(f32) -> T) {
        let mut read = self.ring.read.load(Ordering::Relaxed);
        let written = self.ring.written.load(Ordering::Acquire);
        for to in buffer {
            let mut sample = 0.;
            if read != written {
                sample = f32::from_bits(self.ring.at(read).load(Ordering::Relaxed));
                read = read.wrapping_add(1);
            }
            *to = convert(sample);
        }
        self.ring.read.store(read, Ordering::Release);
    }
}
