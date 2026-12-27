//! The computer's speaker and microphone. The toy works at 16 kHz mono; the
//! devices keep their own rates.

use std::collections::VecDeque;
use std::sync::{Arc, Mutex};
use std::time::Instant;

use anyhow::{Context, Result, bail};
use cpal::traits::{DeviceTrait, HostTrait, StreamTrait};
use cpal::{FromSample, SampleFormat, SizedSample, Stream, StreamConfig};

use crate::host::lock;
use crate::toy::RATE;

type Queue = Arc<Mutex<VecDeque<i16>>>;

/// Plays what the toy says. Without a device the sound passes in silence at
/// its own pace, so the talk goes on the same way.
pub struct Speaker {
    queue: Queue,
    device: Option<Stream>,
    clock: Instant,
    passed: u64,
    broken: Arc<Mutex<Option<String>>>,
}

impl Speaker {
    /// `silent`: do not even try a device.
    #[must_use]
    pub fn open(silent: bool) -> (Self, Option<String>) {
        let queue = Queue::default();
        let broken = Arc::default();
        let (device, problem) = if silent {
            (None, None)
        } else {
            match play(&queue, &broken) {
                Ok(s) => (Some(s), None),
                Err(e) => (None, Some(format!("no speaker: {e:#}"))),
            }
        };
        (
            Self {
                queue,
                device,
                clock: Instant::now(),
                passed: 0,
                broken,
            },
            problem,
        )
    }

    pub fn push(&self, pcm: &[i16]) {
        lock(&self.queue).extend(pcm);
    }

    pub fn clear(&self) {
        lock(&self.queue).clear();
    }

    /// Samples not heard yet.
    pub fn pending(&mut self) -> usize {
        if lock(&self.broken).take().is_some() {
            self.device = None; // unplugged: go on in silence
        }
        let mut queue = lock(&self.queue);
        let due = u64::try_from(self.clock.elapsed().as_millis()).unwrap_or(u64::MAX)
            * u64::from(RATE)
            / 1000;
        if self.device.is_none() {
            let gone = usize::try_from(due - self.passed)
                .unwrap_or(usize::MAX)
                .min(queue.len());
            queue.drain(..gone);
        }
        self.passed = due;
        queue.len()
    }
}

fn play(queue: &Queue, broken: &Arc<Mutex<Option<String>>>) -> Result<Stream> {
    let device = cpal::default_host()
        .default_output_device()
        .context("this computer has none")?;
    let supported = device.default_output_config()?;
    let format = supported.sample_format();
    let config: StreamConfig = supported.into();
    let stream = match format {
        SampleFormat::F32 => play_as::<f32>(&device, config, queue, broken),
        SampleFormat::I16 => play_as::<i16>(&device, config, queue, broken),
        SampleFormat::I32 => play_as::<i32>(&device, config, queue, broken),
        other => bail!("its sample format {other} is not supported"),
    }?;
    stream.play()?;
    Ok(stream)
}

fn play_as<T: SizedSample + FromSample<f32>>(
    device: &cpal::Device,
    config: StreamConfig,
    queue: &Queue,
    broken: &Arc<Mutex<Option<String>>>,
) -> Result<Stream> {
    let (queue, broken) = (Arc::clone(queue), Arc::clone(broken));
    let channels = usize::from(config.channels);
    let step = f64::from(RATE) / f64::from(config.sample_rate);
    let (mut at, mut from, mut to) = (0.0f64, 0.0f32, 0.0f32);
    let stream = device.build_output_stream(
        config,
        move |out: &mut [T], _: &_| {
            let mut queue = lock(&queue);
            for frame in out.chunks_mut(channels) {
                at += step;
                while at >= 1.0 {
                    at -= 1.0;
                    from = to;
                    to = f32::from(queue.pop_front().unwrap_or(0)) / 32768.0;
                }
                frame.fill(T::from_sample(from + (to - from) * at as f32));
            }
        },
        move |e| note(&broken, &e),
        None,
    )?;
    Ok(stream)
}

/// Only a lost device matters; a late buffer is a click.
fn note(broken: &Mutex<Option<String>>, e: &cpal::Error) {
    if matches!(
        e.kind(),
        cpal::ErrorKind::DeviceNotAvailable | cpal::ErrorKind::StreamInvalidated
    ) {
        *lock(broken) = Some(e.to_string());
    }
}

/// The microphone while it is open.
pub struct Mic {
    heard: Arc<Mutex<Vec<i16>>>,
    broken: Arc<Mutex<Option<String>>>,
    _stream: Stream,
}

impl Mic {
    #[must_use]
    pub fn is_there() -> bool {
        cpal::default_host().default_input_device().is_some()
    }

    /// # Errors
    ///
    /// When there is none, or the system does not allow it.
    pub fn open() -> Result<Self> {
        let device = cpal::default_host()
            .default_input_device()
            .context("this computer has no microphone")?;
        let supported = device.default_input_config()?;
        let format = supported.sample_format();
        let config: StreamConfig = supported.into();
        let (heard, broken) = (Arc::default(), Arc::default());
        let stream = match format {
            SampleFormat::F32 => listen_as::<f32>(&device, config, &heard, &broken),
            SampleFormat::I16 => listen_as::<i16>(&device, config, &heard, &broken),
            SampleFormat::I32 => listen_as::<i32>(&device, config, &heard, &broken),
            other => bail!("the microphone's sample format {other} is not supported"),
        }?;
        stream.play()?;
        Ok(Self {
            heard,
            broken,
            _stream: stream,
        })
    }

    /// What came since the last call.
    #[must_use]
    pub fn take(&self) -> Vec<i16> {
        std::mem::take(&mut *lock(&self.heard))
    }

    #[must_use]
    pub fn problem(&self) -> Option<String> {
        lock(&self.broken).clone()
    }
}

fn listen_as<T: SizedSample>(
    device: &cpal::Device,
    config: StreamConfig,
    heard: &Arc<Mutex<Vec<i16>>>,
    broken: &Arc<Mutex<Option<String>>>,
) -> Result<Stream>
where
    f32: FromSample<T>,
{
    let (heard, broken) = (Arc::clone(heard), Arc::clone(broken));
    let channels = usize::from(config.channels);
    let mut down = Downsampler::new(config.sample_rate);
    let stream = device.build_input_stream(
        config,
        move |data: &[T], _: &_| {
            let mut heard = lock(&heard);
            for frame in data.chunks(channels) {
                let sum: f32 = frame
                    .iter()
                    .map(|s| <f32 as FromSample<T>>::from_sample_(*s))
                    .sum();
                down.push(sum / channels as f32, &mut heard);
            }
            // Nobody takes it while the toy does not listen.
            let extra = heard.len().saturating_sub(RATE as usize * 2);
            heard.drain(..extra);
        },
        move |e| note(&broken, &e),
        None,
    )?;
    Ok(stream)
}

/// To 16 kHz: the mean of the samples that fall into each new one.
struct Downsampler {
    step: f64,
    at: f64,
    sum: f32,
    count: u16,
}

impl Downsampler {
    fn new(from: u32) -> Self {
        Self {
            step: f64::from(RATE) / f64::from(from),
            at: 0.0,
            sum: 0.0,
            count: 0,
        }
    }

    fn push(&mut self, sample: f32, out: &mut Vec<i16>) {
        self.sum += sample;
        self.count += 1;
        self.at += self.step;
        while self.at >= 1.0 - 1e-9 {
            self.at -= 1.0;
            let mean = if self.count == 0 {
                sample
            } else {
                self.sum / f32::from(self.count)
            };
            out.push((mean.clamp(-1.0, 1.0) * 32767.0) as i16);
            (self.sum, self.count) = (0.0, 0);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_second_stays_a_second_at_any_rate() {
        for from in [8_000, 16_000, 44_100, 48_000] {
            let (mut d, mut out) = (Downsampler::new(from), Vec::new());
            (0..from).for_each(|_| d.push(0.5, &mut out));
            assert!(out.len().abs_diff(16_000) <= 1, "{from}: {}", out.len());
            assert!(out.iter().all(|s| (16_380..=16_385).contains(s)));
        }
    }

    #[test]
    fn without_a_device_sound_passes_at_its_own_pace() {
        let (mut s, _) = Speaker::open(true);
        s.push(&[1; 1600]);
        assert!(s.pending() > 1000);
        std::thread::sleep(std::time::Duration::from_millis(150));
        assert_eq!(s.pending(), 0);
    }
}
