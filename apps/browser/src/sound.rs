//! The world's sound on the default output device.
use crate::microphone::{Ear, Microphone};
use anyhow::{Context, Result, ensure};
use cpal::{
    ErrorKind, FromSample, SampleFormat, SizedSample, Stream, StreamConfig,
    traits::{DeviceTrait, HostTrait, StreamTrait},
};
use std::{
    sync::{
        Arc,
        atomic::{AtomicBool, Ordering},
    },
    time::Duration,
};
use x3d::{AudioFeed, AudioPump, Session, audio_queue};

/// Sound rendered ahead of what plays. A frame that takes longer is heard as a gap.
const AHEAD: Duration = Duration::from_millis(100);

pub struct Sound {
    pump: AudioPump,
    rate: f32,
    ended: Arc<AtomicBool>,
    _stream: Stream,
}

// Whether the stream plays nothing after this.
pub fn ends(error: ErrorKind) -> bool {
    !matches!(
        error,
        ErrorKind::Xrun | ErrorKind::DeviceChanged | ErrorKind::RealtimeDenied
    )
}

fn play<T: SizedSample + FromSample<f32>>(
    device: &cpal::Device,
    config: StreamConfig,
    mut feed: AudioFeed,
    ended: Arc<AtomicBool>,
) -> Result<Stream> {
    let fill = move |data: &mut [T], _: &cpal::OutputCallbackInfo| {
        feed.fill(data, T::from_sample);
    };
    let failed = move |error: cpal::Error| {
        if ends(error.kind()) {
            ended.store(true, Ordering::Relaxed);
        }
    };
    Ok(device.build_output_stream(config, fill, failed, None)?)
}

impl Sound {
    pub fn open() -> Result<Self> {
        let device = cpal::default_host()
            .default_output_device()
            .context("no sound device")?;
        let supported = device.default_output_config()?;
        let format = supported.sample_format();
        let config: StreamConfig = supported.into();
        let (channels, rate) = (config.channels, config.sample_rate as f32);
        ensure!(
            channels > 0 && rate > 0.,
            "the sound device has no channels"
        );
        let (pump, played) = audio_queue(channels.into(), rate, AHEAD);
        let ended = Arc::<AtomicBool>::default();
        let stream = match format {
            SampleFormat::F32 => play::<f32>(&device, config, played, ended.clone())?,
            SampleFormat::I16 => play::<i16>(&device, config, played, ended.clone())?,
            SampleFormat::I32 => play::<i32>(&device, config, played, ended.clone())?,
            SampleFormat::U8 => play::<u8>(&device, config, played, ended.clone())?,
            other => anyhow::bail!("the sound device wants {other} samples"),
        };
        stream.play()?;
        Ok(Self {
            pump,
            rate,
            ended,
            _stream: stream,
        })
    }

    /// The device is gone. Open it anew.
    pub fn ended(&self) -> bool {
        self.ended.load(Ordering::Relaxed)
    }

    /// Renders what the device has played since the last call. The loudest
    /// sample comes back.
    pub fn render(
        &mut self,
        world: &mut Session,
        volume: f32,
        microphone: &mut Microphone,
        ear: &Ear,
    ) -> Result<f32> {
        microphone.prepare(ear, self.pump.frames(), self.rate);
        self.pump.volume = volume;
        Ok(self.pump.render(world)?)
    }
}
