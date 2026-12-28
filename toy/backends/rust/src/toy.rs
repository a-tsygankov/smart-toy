//! The toy's functions with Rust types (`toy/backends/web/src/web_main.cpp`).

use std::sync::Arc;

use anyhow::Result;
use serde::Deserialize;
use serde_json::Value;

use crate::fur;
use crate::host::{Host, Services};

/// Samples a second, both ways.
pub const RATE: u32 = 16_000;
const DRAIN_MAX: u32 = 4096;

/// The buttons and sensors, numbered as in `hal.hpp`.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(i32)]
pub enum Input {
    SqueezeDown = 0,
    SqueezeUp = 1,
    Stop = 2,
    MuteOn = 3,
    MuteOff = 4,
    ShutterClosed = 5,
    ShutterOpen = 6,
    Tap = 7,
    LongPress = 8,
    Shake = 9,
}

/// How the toy starts.
pub struct Start<'a> {
    pub lang: &'a str,
    pub size: i32,
    pub round: bool,
    /// Names of the models' providers, for example `gemini,local`.
    pub providers: &'a str,
    pub local_model: &'a str,
    pub seed: u32,
}

/// One picture, RGBA.
#[derive(Debug, Clone, Default)]
pub struct Picture {
    pub width: usize,
    pub height: usize,
    pub rgba: Vec<u8>,
}

/// How a 3D character is drawn now.
#[derive(Debug, Clone, Copy)]
pub struct Pose {
    pub character: i32,
    pub material: i32,
    pub detailed: bool,
    pub time: f32,
    pub rotation: f32,
    pub preview: i32,
    pub movement: i32,
}

/// Something that happened in the toy.
#[derive(Debug, Clone, Deserialize)]
#[serde(tag = "type", rename_all = "lowercase")]
pub enum Event {
    Log {
        a: String,
        b: String,
        #[serde(default)]
        id: u32,
        #[serde(default)]
        source: String,
        #[serde(default)]
        band: String,
    },
    Say {
        a: String,
        b: String,
    },
    Hush {},
    Store {
        a: String,
        b: String,
    },
    Remove {
        a: String,
    },
    Perf {
        row: Value,
    },
    Scenario {
        event: Value,
    },
    #[serde(other)]
    Unknown,
}

/// A mark the toy learns from.
#[derive(Debug, Clone, Default, PartialEq, Eq, Deserialize)]
#[serde(default)]
pub struct Note {
    pub day: String,
    pub reason: String,
    /// Empty: for the whole family.
    pub child: String,
    pub band: String,
    pub line: String,
    pub note: String,
    pub better: String,
    pub active: bool,
}

/// The toy's state for the window.
#[derive(Debug, Clone, Default, Deserialize)]
#[serde(default)]
pub struct Status {
    pub mode: String,
    pub caption: String,
    pub step: String,
    pub lang: String,
    pub child: String,
    pub toy: String,
    pub age: i32,
    pub colour: String,
    pub animal: String,
    pub memories: u32,
    pub band: String,
    pub marks: u32,
    pub mood: String,
    pub muted: bool,
    pub turns: u32,
}

/// The running toy.
pub struct Toy {
    host: Host,
    audio: u32,
    /// Where the folds of Trumbo's mouth are: places, normals, first, count.
    folds: (u32, u32, usize, usize),
}

impl Toy {
    /// Loads the toy; hand over its memories with [`Toy::preload`], then [`Toy::start`] it.
    ///
    /// # Errors
    ///
    /// When the WebAssembly cannot run here.
    pub fn new(services: Arc<dyn Services>) -> Result<Self> {
        let mut host = Host::new(services)?;
        let audio = host.alloc(&vec![0; DRAIN_MAX as usize * 2])?;
        Ok(Self {
            host,
            audio,
            folds: (0, 0, 0, 0),
        })
    }

    fn with_texts<R>(
        &mut self,
        texts: &[&str],
        f: impl FnOnce(&mut Host, &[u32]) -> Result<R>,
    ) -> Result<R> {
        let mut at = Vec::with_capacity(texts.len());
        for t in texts {
            let mut bytes = t.as_bytes().to_vec();
            bytes.retain(|b| *b != 0);
            bytes.push(0);
            at.push(self.host.alloc(&bytes)?);
        }
        let result = f(&mut self.host, &at);
        for a in at {
            self.host.free(a)?;
        }
        result
    }

    fn text(&mut self, name: &str) -> Result<String> {
        let at = self.host.call::<(), u32>(name, ())?;
        self.host.take_text(at)
    }

    fn json(&mut self, name: &str) -> Result<Value> {
        Ok(serde_json::from_str(&self.text(name)?)?)
    }

    pub fn preload(&mut self, key: &str, value: &[u8]) -> Result<()> {
        let data = self.host.alloc(value)?;
        let len = i32::try_from(value.len())?;
        self.with_texts(&[key], |h, t| {
            h.call::<_, ()>("toy_preload", (t[0], data, len))
        })?;
        self.host.free(data)
    }

    /// Returns whether a language model is set up.
    pub fn start(&mut self, s: &Start<'_>) -> Result<bool> {
        let round = i32::from(s.round);
        let on: i32 = self.with_texts(&[s.lang, s.providers, s.local_model], |h, t| {
            h.call(
                "toy_start",
                (t[0], s.size, s.size, round, t[1], t[2], s.seed),
            )
        })?;
        Ok(on != 0)
    }

    pub fn tick(&mut self) -> Result<()> {
        self.host.call("toy_tick", ())
    }

    pub fn press(&mut self, input: Input) -> Result<()> {
        self.host.call("toy_press", input as i32)
    }

    /// Typed words: the toy hears them as a whole turn.
    pub fn child_says(&mut self, text: &str) -> Result<()> {
        self.with_texts(&[text], |h, t| h.call("toy_child_says", (t[0], 1i32)))
    }

    pub fn use_mic(&mut self, on: bool) -> Result<()> {
        self.host.call("toy_use_mic", i32::from(on))
    }

    pub fn mic_started(&mut self) -> Result<bool> {
        Ok(self.host.call::<(), i32>("toy_mic_started", ())? != 0)
    }

    pub fn feed_mic(&mut self, pcm: &[i16]) -> Result<()> {
        if pcm.is_empty() {
            return Ok(());
        }
        let bytes: Vec<u8> = pcm.iter().flat_map(|s| s.to_le_bytes()).collect();
        let at = self.host.alloc(&bytes)?;
        self.host
            .call::<_, ()>("toy_feed_mic", (at, i32::try_from(pcm.len())?))?;
        self.host.free(at)
    }

    /// Up to `max` samples the toy wants to play now.
    pub fn drain_audio(&mut self, max: usize) -> Result<Vec<i16>> {
        let max = i32::try_from(max.min(DRAIN_MAX as usize))?;
        let n: i32 = self.host.call("toy_drain_audio", (self.audio, max))?;
        self.host.read_pcm(self.audio, usize::try_from(n)?)
    }

    /// Tells the toy how much is still to be heard, so its mouth keeps time.
    pub fn audio_pending(&mut self, samples: usize) -> Result<()> {
        self.host.call(
            "toy_audio_pending",
            i32::try_from(samples).unwrap_or(i32::MAX),
        )
    }

    /// Grows each time the toy falls silent at once.
    pub fn speaker_stops(&mut self) -> Result<u32> {
        self.host.call("toy_speaker_stops", ())
    }

    pub fn take_events(&mut self) -> Result<Vec<Event>> {
        Ok(serde_json::from_str(&self.text("toy_take_events")?)?)
    }

    pub fn status(&mut self) -> Result<Status> {
        Ok(serde_json::from_str(&self.text("toy_status")?)?)
    }

    pub fn details(&mut self) -> Result<Value> {
        self.json("toy_details")
    }

    pub fn llm_health(&mut self) -> Result<Value> {
        self.json("toy_llm_health")
    }

    pub fn llm_trace(&mut self) -> Result<Value> {
        self.json("toy_llm_trace")
    }

    pub fn llm_check(&mut self) -> Result<()> {
        self.host.call::<(), i32>("toy_llm_check", ()).map(|_| ())
    }

    pub fn set_band(&mut self, band: &str) -> Result<()> {
        self.with_texts(&[band], |h, t| h.call::<_, i32>("toy_set_band", t[0]))
            .map(|_| ())
    }

    pub fn set_pitch(&mut self, semitones: i32) -> Result<()> {
        self.host.call("toy_set_pitch", semitones)
    }

    /// How much charge there is and how warm it is, as the toy believes.
    pub fn set_power(&mut self, battery: i32, temperature: i32, charging: bool) -> Result<()> {
        self.host
            .call("toy_set_power", (battery, temperature, i32::from(charging)))
    }

    pub fn set_screen(&mut self, width: i32, height: i32, round: bool) -> Result<()> {
        self.host
            .call("toy_set_display", (width, height, i32::from(round)))
    }

    /// `plush`, `classic` or `eye`.
    pub fn set_face(&mut self, style: &str) -> Result<()> {
        self.with_texts(&[style], |h, t| h.call("toy_set_face", t[0]))
    }

    pub fn set_lively(&mut self, on: bool) -> Result<()> {
        self.host.call("toy_set_lively", i32::from(on))
    }

    pub fn use_llm(&mut self, on: bool) -> Result<()> {
        self.host.call("toy_use_llm", i32::from(on))
    }

    /// Which models answer from the next turn on. `own`: a name from
    /// [`Net::add_own`](crate::net::Net::add_own), or empty for the usual ones
    /// with the provider `first` ahead. Returns whether there is one.
    pub fn choose_model(&mut self, first: &str, own: &str, model: &str) -> Result<bool> {
        self.with_texts(&[first, own, model], |h, t| {
            h.call::<_, i32>("toy_choose_model", (t[0], t[1], t[2]))
        })
        .map(|on| on != 0)
    }

    /// The usual models, whichever answer now.
    pub fn usual_health(&mut self) -> Result<Value> {
        self.json("toy_usual_health")
    }

    pub fn usual_check(&mut self) -> Result<()> {
        self.host.call("toy_usual_check", ())
    }

    /// Says something to try the voice. False: the toy is busy.
    pub fn preview_voice(&mut self, text: &str) -> Result<bool> {
        self.with_texts(&[text], |h, t| h.call::<_, i32>("toy_preview_voice", t[0]))
            .map(|said| said != 0)
    }

    /// The marks the toy learns from.
    pub fn notes(&mut self) -> Result<Vec<Note>> {
        Ok(serde_json::from_str(&self.text("toy_notes")?)?)
    }

    /// Switches a mark off or on, or removes it. False: the list has changed.
    pub fn change_note(&mut self, index: usize, line: &str, remove: bool) -> Result<bool> {
        let index = i32::try_from(index)?;
        self.with_texts(&[line], |h, t| {
            h.call::<_, i32>("toy_change_note", (index, t[0], i32::from(remove)))
        })
        .map(|done| done != 0)
    }

    /// Saves what the toy knows or takes other knowledge (`StateDesk::command`):
    /// `{"ok", "text", "about"}`.
    pub fn state(&mut self, request: &Value) -> Result<Value> {
        let at = self.with_texts(&[&request.to_string()], |h, t| {
            h.call::<_, u32>("toy_state", t[0])
        })?;
        Ok(serde_json::from_str(&self.host.take_text(at)?)?)
    }

    /// A grown-up's mark on one of the toy's lines; answers with what was done.
    pub fn mark(&mut self, line: u32, reason: &str, note: &str, better: &str) -> Result<String> {
        let at = self.with_texts(&[reason, note, better], |h, t| {
            h.call::<_, u32>("toy_mark_line", (line, t[0], t[1], t[2]))
        })?;
        self.host.take_text(at)
    }

    /// The flat plush face, if it changed.
    pub fn face(&mut self) -> Result<Option<Picture>> {
        let at: u32 = self.host.call("toy_frame", ())?;
        if at == 0 {
            return Ok(None);
        }
        let width = usize::try_from(self.host.call::<(), i32>("toy_frame_width", ())?)?;
        let height = usize::try_from(self.host.call::<(), i32>("toy_frame_height", ())?)?;
        let rgba = self.host.read(at, width * height * 4)?;
        Ok(Some(Picture {
            width,
            height,
            rgba,
        }))
    }

    /// A 3D character.
    pub fn companion(&mut self, p: Pose) -> Result<Picture> {
        let quality = i32::from(p.detailed);
        let at: u32 = self.host.call(
            "toy_companion_mesh",
            (
                p.character,
                p.material,
                quality,
                p.time,
                p.rotation,
                0i32,
                p.preview,
                p.movement,
            ),
        )?;
        let side = if p.detailed { 480 } else { 360 };
        Ok(Picture {
            width: side,
            height: side,
            rgba: self.host.read(at, side * side * 4)?,
        })
    }

    /// False: another picture is on screen, and the core need not draw the face.
    ///
    /// # Errors
    ///
    /// When the toy crashed.
    pub fn show_face(&mut self, shown: bool) -> Result<()> {
        self.host.call("toy_show_face", i32::from(shown))
    }

    /// Trumbo's mesh for the graphics chip.
    ///
    /// # Errors
    ///
    /// When the toy crashed.
    pub fn fur_mesh(&mut self) -> Result<fur::Mesh> {
        let at: u32 = self.host.call("toy_trumbo_rig", ())?;
        let h: Vec<i32> = bytemuck::pod_collect_to_vec(&self.host.read(at, 15 * 4)?);
        let count = |i: usize| usize::try_from(h[i]);
        let read = |i: usize, bytes: usize| self.host.read(h[i].cast_unsigned(), bytes);
        let vertices = count(0)?;
        self.folds = (
            h[10].cast_unsigned(),
            h[11].cast_unsigned(),
            count(4)?,
            count(5)?,
        );
        Ok(fur::Mesh {
            pos: bytemuck::pod_collect_to_vec(&read(10, vertices * 8)?),
            nor: bytemuck::pod_collect_to_vec(&read(11, vertices * 4)?),
            tag: read(12, vertices * 4)?,
            solid: bytemuck::pod_collect_to_vec(&read(13, count(1)? * 2)?),
            coat: bytemuck::pod_collect_to_vec(&read(14, count(2)? * 2)?),
            bones: count(3)?,
            ear_bones: [h[6], h[7], h[8], h[9]],
            fold_from: count(4)?,
        })
    }

    /// How Trumbo is now, for the graphics chip. After [`Self::fur_mesh`].
    ///
    /// # Errors
    ///
    /// When the toy crashed.
    pub fn fur_frame(&mut self, p: Pose, bones: usize) -> Result<fur::Frame> {
        let args = (
            p.material, p.time, p.rotation, 0i32, p.preview, p.movement, 0f32,
        );
        let at: u32 = self.host.call("toy_trumbo_pose", args)?;
        let (pos, nor, from, count) = self.folds;
        Ok(fur::Frame {
            material: p.material,
            detailed: p.detailed,
            rotation: p.rotation,
            time: p.time,
            pose: bytemuck::pod_collect_to_vec(&self.host.read(at, (bones * 12 + 42) * 4)?),
            fold_pos: bytemuck::pod_collect_to_vec(
                &self.host.read(pos + from as u32 * 8, count * 8)?,
            ),
            fold_nor: bytemuck::pod_collect_to_vec(
                &self.host.read(nor + from as u32 * 4, count * 4)?,
            ),
        })
    }

    pub fn touch_ear(&mut self, side: i32, time: f32) -> Result<()> {
        self.host.call("toy_companion_touch", (side, time))
    }

    /// Asks which models there are; the answer is a `scenario` event. The text says why not.
    pub fn scenario_models(&mut self) -> Result<String> {
        self.text("toy_scenario_models")
    }

    pub fn scenario_start(&mut self, plan: &Value) -> Result<String> {
        let at = self.with_texts(&[&plan.to_string()], |h, t| {
            h.call::<_, u32>("toy_scenario_start", t[0])
        })?;
        self.host.take_text(at)
    }

    pub fn scenario_stop(&mut self) -> Result<()> {
        self.host.call("toy_scenario_stop", ())
    }

    pub fn take_failure(&self) -> Option<String> {
        self.host.take_failure()
    }
}
