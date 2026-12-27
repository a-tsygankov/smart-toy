//! Talks with the real toy: its WebAssembly, its threads and its memories.

use std::io::{Read, Write};
use std::net::TcpListener;
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

use serde_json::json;
use toy_sim_rs::models::{Choice, Source};
use toy_sim_rs::net::Net;
use toy_sim_rs::secrets::Secrets;
use toy_sim_rs::session::{Command, Offer, Options, Remote, Session, Switch, View, Who};
use toy_sim_rs::settings::Settings;
use toy_sim_rs::sherpa::find_models;
use toy_sim_rs::voice::read_wav;

fn start(data: &Path, server: Option<String>, models: Option<PathBuf>) -> (Session, Remote) {
    let options = Options {
        data: data.to_owned(),
        models,
        switch: Switch::Saved,
        local_model: "test".into(),
        silent: true,
        seed: Some(7),
    };
    Session::start(options, Net::new(Secrets::default(), server)).unwrap()
}

fn view(remote: &Remote) -> View {
    remote.view.lock().unwrap().clone()
}

fn until(
    session: &mut Session,
    remote: &Remote,
    what: &str,
    ready: impl Fn(&View) -> bool,
) -> View {
    let began = Instant::now();
    loop {
        session.step().unwrap();
        let v = view(remote);
        if ready(&v) {
            return v;
        }
        assert!(
            began.elapsed() < Duration::from_secs(60),
            "waited too long for {what}: {:?}",
            v.lines
        );
        std::thread::sleep(Duration::from_millis(5));
    }
}

/// Says it and waits for the whole answer.
fn say(session: &mut Session, remote: &Remote, words: &str) -> String {
    until(session, remote, "a quiet toy", |v| v.status.mode == "idle");
    let before = view(remote).lines.last().map_or(0, |l| l.n);
    remote.send(Command::Say(words.into()));
    let answered = |v: &View| v.lines.iter().any(|l| l.n > before && l.who == Who::Toy);
    let v = until(session, remote, "the answer", |v| {
        answered(v) && v.status.mode == "idle"
    });
    v.lines
        .iter()
        .rfind(|l| l.who == Who::Toy)
        .unwrap()
        .text
        .clone()
}

#[test]
fn the_toy_remembers_a_child_after_a_restart() {
    let dir = tempfile::tempdir().unwrap();
    {
        let (mut s, r) = start(dir.path(), None, None);
        assert!(say(&mut s, &r, "Маша").contains("Маша"));
        say(&mut s, &r, "да");
    }
    let (mut s, r) = start(dir.path(), None, None);
    let v = until(&mut s, &r, "the profile", |v| {
        v.details["profile"]["child"].is_string()
    });
    assert_eq!(v.details["profile"]["child"], "Маша");
}

/// A model server on this computer that gives every request the same answer.
fn server(answer: &'static str) -> String {
    let listener = TcpListener::bind("127.0.0.1:0").unwrap();
    let address = format!("http://{}", listener.local_addr().unwrap());
    std::thread::spawn(move || {
        for stream in listener.incoming() {
            let mut stream = stream.unwrap();
            let (mut got, mut buffer) = (Vec::new(), [0; 4096]);
            loop {
                let n = stream.read(&mut buffer).unwrap_or(0);
                got.extend_from_slice(&buffer[..n]);
                let text = String::from_utf8_lossy(&got).to_lowercase();
                let length = text
                    .split("content-length: ")
                    .nth(1)
                    .and_then(|t| t.lines().next()?.trim().parse().ok());
                let body = got
                    .windows(4)
                    .position(|w| w == b"\r\n\r\n")
                    .map(|i| got.len() - i - 4);
                if n == 0 || body.is_some_and(|b| b >= length.unwrap_or(0)) {
                    break;
                }
            }
            let models = got.starts_with(b"GET");
            let body = if models {
                json!({ "data": [{ "id": "test" }] })
            } else {
                json!({ "choices": [{ "message": { "content": answer }, "finish_reason": "stop" }] })
            }
            .to_string();
            let _ = write!(
                stream,
                "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{body}",
                body.len()
            );
        }
    });
    address
}

#[test]
fn a_model_on_this_computer_answers() {
    let dir = tempfile::tempdir().unwrap();
    let url = server(
        r#"{"intent":"answer","child_name":"Маша","lang":"ru","reaction":"Какое чудесное имя!","mood":"happy"}"#,
    );
    let (mut s, r) = start(dir.path(), Some(url), None);
    say(&mut s, &r, "ну вообще-то меня все зовут Маша");
    let v = view(&r);
    let understood = v
        .lines
        .iter()
        .find(|l| l.who == Who::Brain && l.text.starts_with("intent="))
        .unwrap();
    assert!(
        understood.text.contains("name=Маша") && understood.text.contains("llamacpp/test"),
        "{}",
        understood.text
    );
}

#[test]
fn the_model_can_be_switched_off_and_on() {
    let dir = tempfile::tempdir().unwrap();
    let url = server(
        r#"{"intent":"answer","child_name":"Маша","lang":"ru","reaction":"Ого!","mood":"happy"}"#,
    );
    let (mut s, r) = start(dir.path(), Some(url), None);
    let asked = |v: &View| {
        v.lines
            .iter()
            .filter(|l| l.text.starts_with("intent="))
            .count()
    };
    let mut settings = Settings {
        llm: false,
        ..Settings::default()
    };
    r.send(Command::Settings(settings.clone()));
    say(&mut s, &r, "ну вообще-то меня все зовут Маша");
    assert_eq!(asked(&view(&r)), 0);
    assert!(view(&r).llm_off);
    settings.llm = true;
    r.send(Command::Settings(settings));
    say(&mut s, &r, "ну вообще-то меня все зовут Маша");
    assert_eq!(asked(&view(&r)), 1);
    assert!(!view(&r).llm_off);
}

/// An answer that takes this name for the child's.
fn named(name: &str) -> &'static str {
    json!({ "intent": "answer", "child_name": name, "lang": "ru", "reaction": "Ого!", "mood": "happy" })
        .to_string()
        .leak()
}

#[test]
fn a_model_server_chosen_while_the_toy_runs_answers_and_comes_back() {
    let dir = tempfile::tempdir().unwrap();
    let (usual, other) = (server(named("Маша")), server(named("Петя")));
    let understood = |v: &View| {
        v.lines
            .iter()
            .rfind(|l| l.text.starts_with("intent="))
            .map(|l| l.text.clone())
            .unwrap_or_default()
    };
    {
        let (mut s, r) = start(dir.path(), Some(usual.clone()), None);
        say(&mut s, &r, "ну вообще-то меня все зовут как-то так");
        let first = understood(&view(&r));
        assert!(
            first.contains("name=Маша") && first.contains("llamacpp"),
            "{first}"
        );
        r.send(Command::UseModel {
            choice: Choice {
                source: Source::Own,
                base: other,
                ..Choice::default()
            },
            keep_key: false,
        });
        until(&mut s, &r, "the other server", |v| {
            v.health["providers"][0]["state"] == "ready"
                && v.health["providers"][0]["name"] == "my server"
        });
        say(&mut s, &r, "нет, вообще-то меня все зовут иначе");
        let second = understood(&view(&r));
        assert!(second.contains("my server"), "{second}");
    }
    // Chosen the next time, too, although the usual one is there.
    let (mut s, r) = start(dir.path(), Some(usual), None);
    let v = until(&mut s, &r, "the saved server", |v| {
        v.health["providers"][0]["state"] == "ready"
    });
    assert_eq!(v.health["providers"][0]["name"], "my server");
    let models = v.models.unwrap();
    assert_eq!(models.usual["providers"][0]["name"], "llamacpp");
}

#[test]
fn ollama_can_be_asked_first() {
    let dir = tempfile::tempdir().unwrap();
    let options = Options {
        data: dir.path().to_owned(),
        models: None,
        switch: Switch::Saved,
        local_model: String::new(),
        silent: true,
        seed: Some(7),
    };
    let ollama = server(named("Петя"));
    let net = Net::new(Secrets::default(), Some(server(named("Маша")))).with_ollama(Some(&ollama));
    let (mut s, r) = Session::start(options, net).unwrap();
    let names = |v: &View| {
        let list = v.health["providers"].as_array().unwrap();
        list.iter()
            .map(|p| p["name"].as_str().unwrap().to_owned())
            .collect::<Vec<_>>()
    };
    until(&mut s, &r, "the usual order", |v| {
        names(v) == ["llamacpp", "ollama"]
    });
    r.send(Command::UseModel {
        choice: Choice {
            first: "ollama".into(),
            ..Choice::default()
        },
        keep_key: false,
    });
    until(&mut s, &r, "Ollama first", |v| {
        names(v) == ["ollama", "llamacpp"] && v.health["providers"][0]["state"] == "ready"
    });
    say(&mut s, &r, "ну вообще-то меня все зовут как-то так");
    assert!(
        view(&r)
            .lines
            .iter()
            .any(|l| l.text.starts_with("intent=") && l.text.contains("ollama"))
    );
}

#[test]
fn a_toy_saved_by_toy_sim_opens_here_and_can_be_undone() {
    let dir = tempfile::tempdir().unwrap();
    let (mut s, r) = start(&dir.path().join("data"), None, None);
    say(&mut s, &r, "Петя");
    say(&mut s, &r, "да");
    until(&mut s, &r, "the first child", |v| v.status.child == "Петя");

    // Written by `toy-sim`, not by this program.
    let file = dir.path().join("toy.json");
    std::fs::write(&file, include_str!("toy-sim-state.json")).unwrap();
    r.send(Command::Offer(Offer::Load(file)));
    let v = until(&mut s, &r, "what is inside", |v| {
        v.knowledge.offered.is_some()
    });
    let offered = v.knowledge.offered.as_ref().unwrap();
    assert_eq!(offered.about["origin"], "desktop");
    assert_eq!(offered.about["child"], "Маша");
    assert_eq!(offered.now["child"], "Петя");
    assert_eq!(v.status.child, "Петя");
    // Its dates move to now: the talk of long ago becomes one of today.
    r.send(Command::Accept(true));
    until(&mut s, &r, "the other child", |v| v.status.child == "Маша");
    r.send(Command::Knowledge);
    let v = until(&mut s, &r, "the numbers", |v| {
        v.knowledge.offered.is_none() && v.knowledge.stats["lastTalk"].is_string()
    });
    let talked = v.knowledge.stats["lastTalk"].as_str().unwrap();
    assert!(!talked.starts_with("2020-05-01"), "{talked}");

    r.send(Command::Offer(Offer::Undo));
    let v = until(&mut s, &r, "the earlier toy", |v| {
        v.knowledge.offered.is_some()
    });
    assert_eq!(v.knowledge.offered.as_ref().unwrap().about["child"], "Петя");
    r.send(Command::Accept(false));
    until(&mut s, &r, "the first child again", |v| {
        v.status.child == "Петя"
    });
}

#[test]
fn the_pretend_body_acts_as_in_toy_sim() {
    let dir = tempfile::tempdir().unwrap();
    let (mut s, r) = start(dir.path(), None, None);
    until(&mut s, &r, "a quiet toy", |v| {
        v.status.mode == "idle" && v.lines.len() > 1
    });
    let mut settings = Settings {
        character: "plush".into(),
        // Only this face has the status page.
        face: "eye".into(),
        lively: false,
        ..Settings::default()
    };
    let mut set = |f: &dyn Fn(&mut Settings)| {
        f(&mut settings);
        r.send(Command::Settings(settings.clone()));
    };
    let body = |v: &View, key: &str| v.details["toy"]["power"][key].as_f64();
    set(&|s| s.body.temperature = 51);
    until(&mut s, &r, "rest when hot", |v| v.status.mode == "resting");
    set(&|s| s.body.temperature = 47);
    until(&mut s, &r, "47 degrees", |v| {
        body(v, "temperatureC") == Some(47.0)
    });
    assert_eq!(view(&r).status.mode, "resting", "wakes only below 45");
    set(&|s| s.body.temperature = 40);
    until(&mut s, &r, "awake", |v| v.status.mode == "idle");
    set(&|s| s.body.shutter = true);
    until(&mut s, &r, "the shutter", |v| {
        v.details["toy"]["shutterClosed"] == true
    });
    set(&|s| s.body.shutter = false);
    until(&mut s, &r, "the open shutter", |v| {
        v.details["toy"]["shutterClosed"] == false
    });

    // The status page: words on black instead of the white of the eye.
    let dark = |v: &View| {
        let points = v.picture.rgba.chunks(4);
        let all = points.len();
        points.filter(|p| p[..3].iter().all(|c| *c < 40)).count() * 10 > all * 7
    };
    assert!(!dark(&view(&r)));
    r.send(Command::LongPress);
    let held = Instant::now();
    until(&mut s, &r, "the status page", dark);
    // Later it could be a sleepy eye.
    assert!(held.elapsed() < Duration::from_secs(5));
    until(&mut s, &r, "the eye again", |v| !dark(v));
}

#[test]
fn a_shaken_toy_shows_it() {
    let dir = tempfile::tempdir().unwrap();
    let (mut s, r) = start(dir.path(), None, None);
    until(&mut s, &r, "a quiet toy", |v| {
        v.status.mode == "idle" && v.lines.len() > 1
    });
    let mood = view(&r).status.mood;
    r.send(Command::Shake);
    until(&mut s, &r, "another mood", |v| v.status.mood != mood);
}

#[test]
fn a_dead_model_server_leaves_the_script() {
    let dir = tempfile::tempdir().unwrap();
    let port = TcpListener::bind("127.0.0.1:0")
        .unwrap()
        .local_addr()
        .unwrap()
        .port();
    let (mut s, r) = start(dir.path(), Some(format!("http://127.0.0.1:{port}")), None);
    assert!(say(&mut s, &r, "Маша").contains("Маша"));
}

#[test]
fn a_written_conversation_is_played_and_kept() {
    let dir = tempfile::tempdir().unwrap();
    let file: serde_json::Value =
        serde_json::from_str(include_str!("../../../../web/public/scenarios.json")).unwrap();
    let scenario = file["scenarios"]
        .as_array()
        .unwrap()
        .iter()
        .find(|s| s["id"] == "first-meeting-ru")
        .unwrap();
    let (mut s, r) = start(dir.path(), None, None);
    r.send(Command::RunStart(json!({
        "scenarios": [scenario], "models": [{ "provider": "script", "model": "" }],
        "repeat": 1, "everyTurn": false, "patient": true,
    })));
    let v = until(&mut s, &r, "the result", |v| {
        !v.runs.records.is_empty() && !v.runs.running
    });
    let head = &v.runs.records[0]["head"];
    assert!(head["checks"].as_i64().unwrap() > 0, "{head}");
    assert_eq!(
        v.details["profile"]["child"], "",
        "the toy itself learns nothing from it"
    );
    r.send(Command::RunForget(head["id"].as_str().unwrap().into()));
    until(&mut s, &r, "an empty list", |v| v.runs.records.is_empty());
}

#[test]
#[ignore = "needs the downloaded speech models"]
fn recorded_speech_is_understood_and_answered_aloud() {
    let models = find_models(Path::new(env!("CARGO_MANIFEST_DIR"))).expect("a .toy-sim folder");
    let (pcm, rate) =
        read_wav(&std::fs::read(models.join("stt/model/test_wavs/en.wav")).unwrap()).unwrap();
    // The recognizer takes 16 kHz; the sample comes at 24 or 16.
    let pcm: Vec<i16> = (0..pcm.len() * 16_000 / rate as usize)
        .map(|i| pcm[i * rate as usize / 16_000])
        .collect();
    let dir = tempfile::tempdir().unwrap();
    let (mut s, r) = start(dir.path(), None, Some(models));
    until(&mut s, &r, "a quiet toy", |v| {
        v.status.mode == "idle" && v.lines.len() > 1
    });
    s.hear(&pcm).unwrap();
    let v = until(&mut s, &r, "the child's words", |v| {
        v.lines.iter().any(|l| l.who == Who::Child)
    });
    let heard = &v.lines.iter().find(|l| l.who == Who::Child).unwrap().text;
    assert!(heard.split_whitespace().count() > 3, "{heard}");
    assert_eq!(v.voice_problem, "");
}

#[cfg(unix)]
#[test]
fn another_program_talks_to_the_toy_through_the_socket() {
    use std::io::{BufRead, BufReader};
    use std::os::unix::net::UnixStream;

    let dir = tempfile::tempdir().unwrap();
    let path = dir.path().join("s");
    let (mut s, r) = start(&dir.path().join("data"), None, None);
    let _control = toy_sim_rs::control::Control::open(
        &path,
        r.commands.clone(),
        std::sync::Arc::clone(&r.view),
    )
    .unwrap();
    until(&mut s, &r, "a quiet toy", |v| v.status.mode == "idle");
    let mut stream = UnixStream::connect(&path).unwrap();
    writeln!(stream, "{}", json!({"t": "say", "text": "Маша"})).unwrap();
    until(&mut s, &r, "the answer", |v| {
        v.lines
            .iter()
            .any(|l| l.who == Who::Toy && l.text.contains("Маша"))
    });
    stream
        .set_read_timeout(Some(Duration::from_secs(5)))
        .unwrap();
    let heard: Vec<serde_json::Value> = BufReader::new(stream)
        .lines()
        .map(|l| serde_json::from_str(&l.unwrap()).unwrap())
        .take(view(&r).lines.len())
        .collect();
    let has = |who: &str| {
        heard
            .iter()
            .any(|l| l["who"] == who && l["text"].as_str().unwrap().contains("Маша"))
    };
    assert!(has("child") && has("toy"), "{heard:?}");
}
