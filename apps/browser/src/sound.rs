//! The world's sound on the default output device.
use anyhow::{Context, Result, ensure};
use cpal::{
    FromSample, SampleFormat, SizedSample, Stream, StreamConfig,
    traits::{DeviceTrait, HostTrait, StreamTrait},
};
use rtrb::{Consumer, Producer, RingBuffer};
use x3d::Session;

/// Sound rendered ahead of what plays, in seconds. A frame that takes longer
/// is heard as a gap.
const AHEAD: f32 = 0.1;

pub struct Sound {
    queue: Producer<f32>,
    samples: Vec<f32>,
    channels: u32,
    rate: u32,
    _stream: Stream,
}

fn play<T: SizedSample + FromSample<f32>>(
    device: &cpal::Device,
    config: StreamConfig,
    mut queue: Consumer<f32>,
) -> Result<Stream> {
    let fill = move |data: &mut [T], _: &cpal::OutputCallbackInfo| {
        for sample in data {
            *sample = T::from_sample(queue.pop().unwrap_or(0.));
        }
    };
    let failed = |error| eprintln!("sound: {error}");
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
        let (channels, rate) = (u32::from(config.channels), config.sample_rate);
        ensure!(channels > 0 && rate > 0, "the sound device has no channels");
        let capacity = (rate as f32 * AHEAD) as usize * channels as usize;
        let (queue, played) = RingBuffer::new(capacity);
        let stream = match format {
            SampleFormat::F32 => play::<f32>(&device, config, played)?,
            SampleFormat::I16 => play::<i16>(&device, config, played)?,
            SampleFormat::I32 => play::<i32>(&device, config, played)?,
            SampleFormat::U8 => play::<u8>(&device, config, played)?,
            other => anyhow::bail!("the sound device wants {other} samples"),
        };
        stream.play()?;
        Ok(Self {
            queue,
            samples: Vec::new(),
            channels,
            rate,
            _stream: stream,
        })
    }

    /// Renders what the device has played since the last call. The loudest
    /// sample comes back.
    pub fn render(&mut self, world: &mut Session, volume: f32) -> Result<f32> {
        let channels = self.channels as usize;
        let count = self.queue.slots() / channels * channels;
        self.samples.resize(count, 0.);
        world.render_audio(&mut self.samples, self.channels, self.rate as f32)?;
        let mut peak = 0f32;
        for &sample in &self.samples {
            let sample = (sample * volume).clamp(-1., 1.);
            peak = peak.max(sample.abs());
            let _ = self.queue.push(sample);
        }
        Ok(peak)
    }
}
