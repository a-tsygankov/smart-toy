//! Which language models the toy asks: the usual ones or a grown-up's own
//! server with the OpenAI-style API (`web/public/own-llm.js`, `sim_models.cpp`).

use std::fmt;

use serde::{Deserialize, Serialize};
use serde_json::Value;
use ureq::http::Uri;

use crate::host::HttpReply;

/// Models the brain never picks by itself (`nonChat` in `toy/brain/src/llm.cpp`).
#[rustfmt::skip]
const NOT_CHAT: [&str; 20] = [
    "whisper", "guard", "tts", "orpheus", "playai", "embed", "vision", "image", "audio", "live",
    "veo", "imagen", "aqa", "lora", "coder", "math", "-r1", "qwq", "safety", "moderation",
];

#[derive(Debug, Clone, Copy, PartialEq, Eq, Default, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum Source {
    /// The usual models.
    #[default]
    Online,
    /// Only the server at [`Choice::base`].
    Own,
}

/// What was chosen, as in `toy-sim`'s `llm.json`. Its `Debug` form hides the key.
#[derive(Clone, PartialEq, Eq, Default, Serialize, Deserialize)]
#[serde(default)]
pub struct Choice {
    #[serde(rename = "use")]
    pub source: Source,
    /// `http://192.168.1.20:11434`, without `/v1`.
    pub base: String,
    /// Empty: the toy picks one.
    pub model: String,
    pub key: String,
    /// The usual provider to ask first; empty: the usual order.
    pub first: String,
}

impl fmt::Debug for Choice {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "Choice({:?}, first {:?})", self.source, self.first)
    }
}

impl Choice {
    /// Reads a saved choice; anything broken means the usual models.
    #[must_use]
    pub fn parse(json: Option<&str>) -> Self {
        let mut c: Self = json
            .and_then(|j| serde_json::from_str(j).ok())
            .unwrap_or_default();
        match parse_address(&c.base) {
            Ok(base) => c.base = base,
            Err(_) if c.is_own() || !c.base.is_empty() => return Self::default(),
            Err(_) => {}
        }
        c
    }

    #[must_use]
    pub fn is_own(&self) -> bool {
        self.source == Source::Own
    }

    /// With the saved key when it is wanted, none was typed and the address is
    /// the one it was saved with.
    #[must_use]
    pub fn with_saved_key(mut self, keep: bool, saved: &Self) -> Self {
        if self.key.is_empty() && keep && !saved.base.is_empty() && self.base == saved.base {
            self.key.clone_from(&saved.key);
        }
        self
    }
}

/// The server's address without the API path, from what a person typed.
///
/// # Errors
///
/// What is wrong with it, in words.
pub fn parse_address(text: &str) -> Result<String, &'static str> {
    let text = text.trim();
    if text.is_empty() {
        return Err("Type the server's address, for example 192.168.1.20:11434.");
    }
    let full = if text.contains("://") {
        text.to_owned()
    } else {
        format!("http://{text}")
    };
    let no = "That is not a web address.";
    let uri: Uri = full.parse().map_err(|_| no)?;
    let scheme = uri.scheme_str().unwrap_or_default().to_lowercase();
    if scheme != "http" && scheme != "https" {
        return Err("The address must start with http:// or https://.");
    }
    let host = uri.authority().map_or("", |a| a.as_str());
    if host.contains('@') {
        return Err("Put the key in its own box, not in the address.");
    }
    if uri.host().is_none_or(str::is_empty) || full.contains('\\') {
        return Err(no);
    }
    let path = uri.path().trim_end_matches('/');
    let path = path
        .strip_suffix("/chat/completions")
        .or_else(|| path.strip_suffix("/models"))
        .unwrap_or(path);
    let path = path.strip_suffix("/v1").unwrap_or(path);
    let path = path.trim_end_matches('/');
    Ok(format!("{scheme}://{}{path}", host.to_lowercase()))
}

/// What a server said when it was asked for its models.
#[derive(Debug, Clone, PartialEq, Eq, Default)]
pub struct Tested {
    pub ok: bool,
    pub message: String,
    pub models: Vec<String>,
}

impl Tested {
    /// Reads the answer to `/v1/models`. `model`: the wanted one, or empty.
    #[must_use]
    pub fn read(reply: &HttpReply, model: &str) -> Self {
        let no = |message: String| Self {
            message,
            ..Self::default()
        };
        match reply.status {
            0 => {
                return no(format!(
                    "No answer ({}). Check the address, that the server is running, and, on another computer, \
                     that it listens on the network (Ollama: OLLAMA_HOST=0.0.0.0).",
                    reply.body
                ));
            }
            s @ (401 | 403) => {
                return no(format!("The server refused (HTTP {s}). Check the API key."));
            }
            200 => {}
            s => {
                return no(format!(
                    "The server answered HTTP {s} for /v1/models. Check the address."
                ));
            }
        }
        let answer: Value = serde_json::from_str(&reply.body).unwrap_or_default();
        let Some(list) = answer["data"].as_array() else {
            return no("Something answered, but not with a model list. Check the address.".into());
        };
        let models: Vec<String> = list
            .iter()
            .filter_map(|m| m["id"].as_str())
            .filter(|id| !id.is_empty())
            .map(str::to_owned)
            .collect();
        let chat = |id: &String| {
            let id = id.to_lowercase();
            !NOT_CHAT.iter().any(|w| id.contains(w))
        };
        let (ok, message) = if models.is_empty() {
            (false, "The server works but has no models yet.".to_owned())
        } else if !model.is_empty() && !models.iter().any(|m| m == model) {
            (
                false,
                format!("The server works but has no model named “{model}”."),
            )
        } else if model.is_empty() && !models.iter().any(chat) {
            (
                false,
                "The server works, but the toy would not pick any of its models by itself. \
                 Type the name of the one to use."
                    .to_owned(),
            )
        } else {
            let s = if models.len() == 1 { "" } else { "s" };
            (
                true,
                format!("The server works: {} model{s}.", models.len()),
            )
        };
        Self {
            ok,
            message,
            models,
        }
    }
}

fn text<'a>(v: &'a Value, key: &str) -> &'a str {
    v[key].as_str().unwrap_or_default()
}

/// A model's name without its maker.
#[must_use]
pub fn short(model: &str) -> &str {
    let name = model.rsplit('/').next().unwrap_or_default();
    name.strip_suffix(":free")
        .or_else(|| name.strip_suffix(".gguf"))
        .unwrap_or(name)
}

/// One provider in words: "groq (llama): ready, last answer 640 ms".
#[must_use]
pub fn describe(p: &Value) -> String {
    let number = |key: &str| p[key].as_u64().unwrap_or(0);
    let or = |key: &str, other: &'static str| match text(p, key) {
        "" => other.to_owned(),
        why => why.to_owned(),
    };
    let mut parts = vec![match (text(p, "state"), number("lastMs")) {
        ("ready", 0) => "ready".to_owned(),
        ("ready", ms) => format!("ready, last answer {ms} ms"),
        ("unchecked", _) => "not checked yet".to_owned(),
        ("resting", _) => {
            let left = match number("restMs") {
                ms if ms >= 60_000 => format!("{} min", ms.div_ceil(60_000)),
                ms => format!("{} s", ms.div_ceil(1000)),
            };
            format!("{}, next try in {left}", or("why", "resting"))
        }
        _ => format!("off: {}", or("why", "unknown")),
    }];
    let (calls, failures) = (number("calls"), number("failures"));
    if calls > 0 {
        let s = if calls == 1 { "" } else { "s" };
        let failed = if failures > 0 {
            format!(", {failures} failed")
        } else {
            String::new()
        };
        parts.push(format!("{calls} call{s}{failed}"));
    }
    let model = match text(p, "model") {
        "" => String::new(),
        m => format!(" ({m})"),
    };
    format!("{}{model}: {}", text(p, "name"), parts.join("; "))
}

/// Which of the models answers at the moment, or nothing.
#[must_use]
pub fn answers_now(health: &Value) -> String {
    let list = health["providers"]
        .as_array()
        .map_or(&[][..], Vec::as_slice);
    let Some(p) = list.iter().find(|p| p["state"] == "ready") else {
        return String::new();
    };
    match short(text(p, "model")) {
        "" => format!("Answers now: {}", text(p, "name")),
        model => format!("Answers now: {} ({model})", text(p, "name")),
    }
}

#[cfg(test)]
mod tests {
    use serde_json::json;

    use super::*;

    #[test]
    fn an_address_is_cleaned_or_refused() {
        for (typed, base) in [
            ("192.168.1.20:11434", "http://192.168.1.20:11434"),
            (" http://Box:8080/v1/ ", "http://box:8080"),
            (
                "https://a.example/llm/v1/chat/completions",
                "https://a.example/llm",
            ),
            ("http://box/v1/models?x=1", "http://box"),
            ("localhost:1234/", "http://localhost:1234"),
            ("[::1]:8080", "http://[::1]:8080"),
        ] {
            assert_eq!(parse_address(typed).as_deref(), Ok(base), "{typed}");
        }
        for typed in [
            "",
            "ftp://box",
            "http://key@box",
            "http://",
            "two words",
            "http://box\\x",
            "file:///etc/passwd",
        ] {
            assert!(parse_address(typed).is_err(), "{typed}");
        }
    }

    #[test]
    fn the_file_of_toy_sim_is_understood_and_a_broken_one_means_the_usual_models() {
        let c = Choice::parse(Some(
            r#"{"use":"own","base":"http://box:1/v1","model":"m","key":"secret","first":"","firstModel":""}"#,
        ));
        assert!(c.is_own());
        assert_eq!((c.base.as_str(), c.model.as_str()), ("http://box:1", "m"));
        assert!(!format!("{c:?}").contains("secret"));
        let first = Choice::parse(Some(r#"{"use":"online","base":"","first":"ollama"}"#));
        assert_eq!(first.first, "ollama");
        for broken in [
            None,
            Some("{"),
            Some(r#"{"use":"own","base":""}"#),
            Some(r#"{"use":"own","base":"ftp://x"}"#),
        ] {
            assert_eq!(Choice::parse(broken), Choice::default());
        }
    }

    #[test]
    fn a_saved_key_goes_only_to_the_server_it_was_saved_for() {
        let at = |base: &str, key: &str| Choice {
            source: Source::Own,
            base: base.into(),
            key: key.into(),
            ..Choice::default()
        };
        let saved = at("http://a", "k");
        let key = |c: Choice, keep| c.with_saved_key(keep, &saved).key;
        assert_eq!(key(at("http://a", ""), true), "k");
        assert_eq!(key(at("http://a", ""), false), "");
        assert_eq!(key(at("http://b", ""), true), "");
        assert_eq!(key(at("http://a", "new"), true), "new");
    }

    #[test]
    fn the_brain_skips_the_same_models() {
        let brain = include_str!("../../../brain/src/llm.cpp");
        let list = brain.split("nonChat = {").nth(1).unwrap();
        let list = list.split('}').next().unwrap();
        let theirs: Vec<_> = list.split('"').skip(1).step_by(2).collect();
        assert_eq!(theirs, NOT_CHAT);
    }

    #[test]
    fn a_test_says_what_to_do() {
        let ask = |status, body: &str, model: &str| {
            let reply = HttpReply {
                status,
                body: body.into(),
                retry_after_s: 0,
            };
            Tested::read(&reply, model)
        };
        let two = r#"{"data":[{"id":"gemma"},{"id":"whisper-1"}]}"#;
        assert_eq!(ask(200, two, "").message, "The server works: 2 models.");
        assert!(ask(200, two, "gemma").ok);
        let other = ask(200, two, "qwen");
        assert!(!other.ok && other.message.contains("“qwen”") && other.models.len() == 2);
        assert!(!ask(200, r#"{"data":[{"id":"whisper-1"}]}"#, "").ok);
        assert!(
            ask(200, r#"{"data":[]}"#, "")
                .message
                .contains("no models yet")
        );
        assert!(
            ask(200, "<html>", "")
                .message
                .contains("not with a model list")
        );
        assert!(ask(401, "", "").message.contains("API key"));
        assert!(ask(404, "", "").message.contains("HTTP 404"));
        assert!(
            ask(0, "could not connect", "")
                .message
                .contains("could not connect")
        );
    }

    #[test]
    fn a_provider_is_described_like_in_the_browser_version() {
        assert_eq!(
            describe(
                &json!({"name": "groq", "model": "a/b", "state": "ready", "lastMs": 640, "calls": 2, "failures": 1})
            ),
            "groq (a/b): ready, last answer 640 ms; 2 calls, 1 failed"
        );
        assert_eq!(
            describe(
                &json!({"name": "ollama", "state": "resting", "why": "is not running", "restMs": 90_000})
            ),
            "ollama: is not running, next try in 2 min"
        );
        let health = json!({"providers": [{"name": "a", "state": "off"}, {"name": "b", "model": "x/y:free", "state": "ready"}]});
        assert_eq!(answers_now(&health), "Answers now: b (y)");
    }
}
