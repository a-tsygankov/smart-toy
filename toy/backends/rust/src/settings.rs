//! What a person chose in the window, kept between starts.

use serde::{Deserialize, Serialize};

/// The characters: a 3D number, or the flat plush face.
pub const CHARACTERS: [(&str, &str); 4] = [
    ("trumbo", "Trumbo · 3D"),
    ("piko", "Piko · 3D"),
    ("momo", "Momo · 3D"),
    ("plush", "Drawn face"),
];
/// How the drawn face looks.
pub const FACES: [(&str, &str); 3] = [
    ("plush", "Plush"),
    ("classic", "Classic"),
    ("eye", "One goggle eye"),
];

/// A display the toy could have, as in `sim_support.cpp`.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Screen {
    pub id: &'static str,
    pub name: &'static str,
    pub width: i32,
    pub height: i32,
    pub round: bool,
}

const fn screen(
    id: &'static str,
    name: &'static str,
    width: i32,
    height: i32,
    round: bool,
) -> Screen {
    Screen {
        id,
        name,
        width,
        height,
        round,
    }
}

/// The first is the usual one.
pub const SCREENS: [Screen; 6] = [
    screen("round480", "480×480 round, the sharpest", 480, 480, true),
    screen("gc9a01", "1.28″ round, 240×240", 240, 240, true),
    screen("amoled175", "1.75″ round AMOLED, 466×466", 466, 466, true),
    screen("st7789", "2.0″ upright, 240×320", 240, 320, false),
    screen("square240", "1.3″ square, 240×240", 240, 240, false),
    screen("pi-hdmi", "3.5″ wide, 480×320", 480, 320, false),
];
pub const MATERIALS: [(i32, &str); 5] = [
    (0, "Plush fabric"),
    (1, "Long fur"),
    (2, "Smooth skin"),
    (4, "Velvet"),
    (6, "Short fur"),
];
pub const MOVEMENTS: [&str; 9] = [
    "Automatic",
    "Stand on rear paws",
    "Wave one paw",
    "Gesture with both paws",
    "Jump",
    "Trumpet",
    "Dance",
    "Wave an ear",
    "Peekaboo with ears",
];
pub const PREVIEWS: [&str; 12] = [
    "Live toy",
    "Listening",
    "Thinking",
    "Speaking",
    "Sleepy",
    "Happy",
    "Excited",
    "Surprised",
    "Sad",
    "Curious",
    "Caring",
    "Singing",
];
pub const BANDS: [(&str, &str); 6] = [
    ("", "From the age"),
    ("2", "2"),
    ("3-4", "3–4"),
    ("5-6", "5–6"),
    ("7-8", "7–8"),
    ("9-10+", "9–10+"),
];
/// Semitones, as in `voices.hpp`.
pub const THEMES: [(&str, &str); 3] = [
    ("auto", "As this computer"),
    ("light", "Light"),
    ("dark", "Dark"),
];
pub const PITCH: std::ops::RangeInclusive<i32> = -4..=12;

/// The pretend hardware.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Body {
    pub battery: i32,
    pub temperature: i32,
    pub charging: bool,
    /// The cover of the camera is closed.
    pub shutter: bool,
}

impl Default for Body {
    fn default() -> Self {
        Self {
            battery: 100,
            temperature: 30,
            charging: false,
            shutter: false,
        }
    }
}

/// A voice kept with its pitch.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Favourite {
    pub name: String,
    pub lang: String,
    pub voice: String,
    pub pitch: i32,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct Settings {
    pub lang: String,
    pub character: String,
    pub material: i32,
    pub detailed: bool,
    pub rotation: f32,
    pub auto_rotate: bool,
    /// Voice ids; empty: the first that speaks the language.
    pub voice_ru: String,
    pub voice_en: String,
    pub pitch: i32,
    pub muted: bool,
    /// Colours of the window: one of [`THEMES`].
    pub theme: String,
    /// The language of the hints over the controls: one of [`hints::LANGUAGES`].
    ///
    /// [`hints::LANGUAGES`]: crate::hints::LANGUAGES
    pub hints: String,
    /// The picture is small, for more room to read.
    pub folded: bool,
    /// The drawn face: one of [`FACES`], on one of [`SCREENS`].
    pub face: String,
    pub screen: String,
    /// Yawns and looks around between turns.
    pub lively: bool,
    /// The processor draws the fur although there is a graphics chip.
    pub processor: bool,
    pub favourites: Vec<Favourite>,
    /// These start afresh every time.
    #[serde(skip)]
    pub movement: i32,
    #[serde(skip)]
    pub preview: i32,
    #[serde(skip)]
    pub body: Body,
    /// Off: the toy follows its script only.
    #[serde(skip, default = "on")]
    pub llm: bool,
}

fn on() -> bool {
    true
}

impl Default for Settings {
    fn default() -> Self {
        Self {
            lang: "ru".into(),
            character: "trumbo".into(),
            material: 1,
            detailed: true,
            rotation: 18.0,
            auto_rotate: false,
            voice_ru: String::new(),
            voice_en: String::new(),
            pitch: 3,
            muted: false,
            theme: "auto".into(),
            folded: false,
            hints: "en".into(),
            face: "plush".into(),
            screen: SCREENS[0].id.into(),
            lively: true,
            processor: false,
            favourites: Vec::new(),
            movement: 0,
            preview: 0,
            body: Body::default(),
            llm: true,
        }
    }
}

impl Settings {
    /// Reads saved settings; what is missing or damaged gets its default.
    #[must_use]
    pub fn parse(json: Option<&str>) -> Self {
        let mut s: Self = json
            .and_then(|j| serde_json::from_str(j).ok())
            .unwrap_or_default();
        s.pitch = s.pitch.clamp(*PITCH.start(), *PITCH.end());
        if !CHARACTERS.iter().any(|(id, _)| *id == s.character) {
            s.character = Self::default().character;
        }
        if !FACES.iter().any(|(id, _)| *id == s.face) {
            s.face = Self::default().face;
        }
        s.screen = s.screen().id.into();
        if s.lang != "en" {
            s.lang = "ru".into();
        }
        s
    }

    #[must_use]
    pub fn screen(&self) -> &'static Screen {
        SCREENS
            .iter()
            .find(|s| s.id == self.screen)
            .unwrap_or(&SCREENS[0])
    }

    /// Keeps the voice of this language with the pitch, once.
    pub fn keep_voice(&mut self, lang: &str, voice_name: &str) {
        let (voice, pitch) = (self.voice(lang).to_owned(), self.pitch);
        let name = format!("{voice_name} {pitch:+}");
        self.favourites.retain(|f| f.name != name);
        self.favourites.push(Favourite {
            name,
            lang: lang.to_owned(),
            voice,
            pitch,
        });
    }

    /// The number of a 3D character, or none for the flat face.
    #[must_use]
    pub fn companion(&self) -> Option<i32> {
        CHARACTERS
            .iter()
            .position(|(id, _)| *id == self.character)
            .filter(|i| *i < 3)
            .and_then(|i| i32::try_from(i).ok())
    }

    pub fn voice_mut(&mut self, lang: &str) -> &mut String {
        if lang == "en" {
            &mut self.voice_en
        } else {
            &mut self.voice_ru
        }
    }

    #[must_use]
    pub fn voice(&self, lang: &str) -> &str {
        if lang == "en" {
            &self.voice_en
        } else {
            &self.voice_ru
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn damaged_or_old_settings_still_start() {
        assert_eq!(Settings::parse(Some("{broken")), Settings::default());
        let s = Settings::parse(Some(r#"{"lang":"en","pitch":99,"character":"gone"}"#));
        assert_eq!(
            (s.lang.as_str(), s.pitch, s.character.as_str()),
            ("en", 12, "trumbo")
        );
    }

    #[test]
    fn a_voice_is_kept_once_for_each_pitch() {
        let mut s = Settings {
            voice_ru: "a".into(),
            ..Settings::default()
        };
        s.keep_voice("ru", "A");
        s.keep_voice("ru", "A");
        s.pitch = 0;
        s.keep_voice("ru", "A");
        let names: Vec<_> = s.favourites.iter().map(|f| f.name.as_str()).collect();
        assert_eq!(names, ["A +3", "A +0"]);
    }

    #[test]
    fn the_pretend_body_and_the_model_switch_start_afresh() {
        let mut s = Settings::default();
        s.body.battery = 3;
        s.llm = false;
        s.face = "eye".into();
        let again = Settings::parse(Some(&serde_json::to_string(&s).unwrap()));
        assert_eq!(again.body, Body::default());
        assert!(again.llm);
        assert_eq!(again.face, "eye");
    }

    #[test]
    fn the_plush_face_is_not_a_3d_character() {
        let mut s = Settings::default();
        assert_eq!(s.companion(), Some(0));
        s.character = "plush".into();
        assert_eq!(s.companion(), None);
    }
}
