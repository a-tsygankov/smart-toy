//! Lets another program on this computer talk to the toy: `--control PATH`.
//!
//! A Unix socket, one JSON object a line, with the names of the page's
//! messages (`docs/protocols/sim-ui-v1.md`): `say`, `talk` and `stop` in, `line`
//! and `error` out. A socket file and not a port, because any web page can send
//! to a port of this computer.

use std::io::{BufRead, BufReader, Read, Write};
use std::os::unix::fs::{FileTypeExt, PermissionsExt};
use std::os::unix::net::{UnixListener, UnixStream};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::Sender;
use std::sync::{Arc, Mutex, PoisonError};
use std::time::Duration;

use anyhow::{Context, Result, bail};
use serde_json::{Value, json};

use crate::session::{Command, View, Who};

const LINE_MAX: u64 = 64 * 1024;
const LOOK_EVERY: Duration = Duration::from_millis(50);

/// The open socket; its file goes when this does.
pub struct Control {
    path: PathBuf,
}

impl Control {
    /// Listens at `path`, for this user only.
    ///
    /// # Errors
    ///
    /// When something else is at `path`, or another program listens there.
    pub fn open(path: &Path, commands: Sender<Command>, view: Arc<Mutex<View>>) -> Result<Self> {
        clear(path)?;
        let listener =
            UnixListener::bind(path).with_context(|| format!("cannot open {}", path.display()))?;
        let control = Self {
            path: path.to_owned(),
        };
        std::fs::set_permissions(path, PermissionsExt::from_mode(0o600))?;
        std::thread::Builder::new()
            .name("control".into())
            .spawn(move || {
                for stream in listener.incoming().flatten() {
                    let (commands, view) = (commands.clone(), Arc::clone(&view));
                    // A program that leaves is no trouble of the toy's.
                    std::thread::spawn(move || drop(serve(&stream, &commands, &view)));
                }
            })?;
        Ok(control)
    }
}

impl Drop for Control {
    fn drop(&mut self) {
        let _ = std::fs::remove_file(&self.path);
    }
}

/// Removes the socket of a simulator that ended without tidying up.
fn clear(path: &Path) -> Result<()> {
    let Ok(there) = std::fs::symlink_metadata(path) else {
        return Ok(());
    };
    if !there.file_type().is_socket() {
        bail!("{} is there already and is not a socket", path.display());
    }
    if UnixStream::connect(path).is_ok() {
        bail!("another simulator listens at {}", path.display());
    }
    std::fs::remove_file(path).with_context(|| format!("cannot remove {}", path.display()))
}

fn serve(stream: &UnixStream, commands: &Sender<Command>, view: &Mutex<View>) -> Result<()> {
    let gone = AtomicBool::new(false);
    let out = Mutex::new(stream);
    let mut talking = false;
    let result = std::thread::scope(|s| {
        s.spawn(|| tell(&out, view, &gone));
        let result = listen(stream, &out, commands, &mut talking);
        gone.store(true, Ordering::Relaxed);
        result
    });
    if talking {
        // Nobody is left to let go of the paw.
        commands.send(Command::Release)?;
    }
    result
}

fn listen(
    stream: &UnixStream,
    out: &Mutex<&UnixStream>,
    commands: &Sender<Command>,
    talking: &mut bool,
) -> Result<()> {
    let mut input = BufReader::new(stream);
    loop {
        let mut line = Vec::new();
        input.by_ref().take(LINE_MAX).read_until(b'\n', &mut line)?;
        if line.is_empty() {
            return Ok(());
        }
        let whole = line.ends_with(b"\n") || (line.len() as u64) < LINE_MAX;
        let command = if whole {
            parse(&line)
        } else {
            Err(anyhow::anyhow!("the line is too long"))
        };
        match command {
            Ok(command) => {
                match command {
                    Command::Squeeze => *talking = true,
                    Command::Release | Command::Stop => *talking = false,
                    _ => {}
                }
                commands.send(command)?;
            }
            Err(e) => write(out, &json!({"t": "error", "text": format!("{e:#}")}))?,
        }
        if !whole {
            return Ok(());
        }
    }
}

/// Sends every line of the conversation so far, then the new ones.
fn tell(out: &Mutex<&UnixStream>, view: &Mutex<View>, gone: &AtomicBool) {
    let mut told = 0;
    while !gone.load(Ordering::Relaxed) {
        let lines = Arc::clone(&view.lock().unwrap_or_else(PoisonError::into_inner).lines);
        for l in lines.iter().filter(|l| l.n > told) {
            let who = match l.who {
                Who::Toy => "toy",
                Who::Child => "child",
                Who::Brain => "llm",
            };
            let line = json!({"t": "line", "n": l.n, "who": who, "text": l.text});
            if write(out, &line).is_err() {
                return;
            }
        }
        told = lines.last().map_or(told, |l| l.n);
        std::thread::sleep(LOOK_EVERY);
    }
}

fn write(out: &Mutex<&UnixStream>, message: &Value) -> Result<()> {
    let mut stream = *out.lock().unwrap_or_else(PoisonError::into_inner);
    stream.write_all(format!("{message}\n").as_bytes())?;
    Ok(())
}

fn parse(line: &[u8]) -> Result<Command> {
    let m: Value = serde_json::from_slice(line).context("not JSON")?;
    Ok(match m["t"].as_str().unwrap_or_default() {
        "say" => match m["text"].as_str().map(str::trim) {
            Some(text) if !text.is_empty() => Command::Say(text.to_owned()),
            _ => bail!("say needs a text"),
        },
        "talk" => match m["on"].as_bool() {
            Some(true) => Command::Squeeze,
            Some(false) => Command::Release,
            None => bail!("talk needs on: true or false"),
        },
        "stop" => Command::Stop,
        _ => bail!("t must be say, talk or stop"),
    })
}

#[cfg(test)]
mod tests {
    use std::sync::mpsc::{Receiver, channel};

    use super::*;
    use crate::session::Line;

    const SOON: Duration = Duration::from_secs(5);

    fn open(path: &Path) -> (Control, Receiver<Command>, Arc<Mutex<View>>) {
        let (sender, commands) = channel();
        let view = Arc::new(Mutex::new(View::default()));
        let control = Control::open(path, sender, Arc::clone(&view)).unwrap();
        (control, commands, view)
    }

    fn answer(stream: &UnixStream) -> Value {
        stream.set_read_timeout(Some(SOON)).unwrap();
        let mut line = String::new();
        BufReader::new(stream).read_line(&mut line).unwrap();
        serde_json::from_str(&line).unwrap()
    }

    #[test]
    fn messages_become_commands_and_mistakes_are_answered() {
        let dir = tempfile::tempdir().unwrap();
        let path = dir.path().join("s");
        let (_control, commands, _view) = open(&path);
        let mut stream = UnixStream::connect(&path).unwrap();
        for bad in [
            "hello",
            r#"{"t":"say","text":" "}"#,
            r#"{"t":"talk"}"#,
            r#"{"t":"quit"}"#,
        ] {
            writeln!(stream, "{bad}").unwrap();
            assert_eq!(answer(&stream)["t"], "error", "{bad}");
        }
        writeln!(stream, r#"{{"t":"say","text":"Привет"}}"#).unwrap();
        writeln!(stream, r#"{{"t":"stop"}}"#).unwrap();
        assert!(matches!(commands.recv_timeout(SOON), Ok(Command::Say(t)) if t == "Привет"));
        assert!(matches!(commands.recv_timeout(SOON), Ok(Command::Stop)));
    }

    #[test]
    fn a_program_that_leaves_lets_go_of_the_paw() {
        let dir = tempfile::tempdir().unwrap();
        let path = dir.path().join("s");
        let (_control, commands, _view) = open(&path);
        let mut stream = UnixStream::connect(&path).unwrap();
        writeln!(stream, r#"{{"t":"talk","on":true}}"#).unwrap();
        assert!(matches!(commands.recv_timeout(SOON), Ok(Command::Squeeze)));
        drop(stream);
        assert!(matches!(commands.recv_timeout(SOON), Ok(Command::Release)));
    }

    #[test]
    fn the_conversation_comes_back() {
        let dir = tempfile::tempdir().unwrap();
        let path = dir.path().join("s");
        let (_control, _commands, view) = open(&path);
        Arc::make_mut(&mut view.lock().unwrap().lines).push(Line {
            n: 1,
            text: "Привет!".into(),
            ..Line::default()
        });
        let line = answer(&UnixStream::connect(&path).unwrap());
        assert_eq!(
            line,
            json!({"t": "line", "n": 1, "who": "toy", "text": "Привет!"})
        );
    }

    #[test]
    fn only_this_user_may_connect_and_other_files_are_left_alone() {
        let dir = tempfile::tempdir().unwrap();
        let path = dir.path().join("s");
        let (control, _commands, view) = open(&path);
        let mode = std::fs::metadata(&path).unwrap().permissions().mode();
        assert_eq!(mode & 0o777, 0o600);
        assert!(Control::open(&path, channel().0, Arc::clone(&view)).is_err());
        drop(control);
        assert!(!path.exists());

        // One left behind by a simulator that crashed.
        drop(UnixListener::bind(&path).unwrap());
        drop(Control::open(&path, channel().0, Arc::clone(&view)).unwrap());

        std::fs::write(&path, "a letter").unwrap();
        assert!(Control::open(&path, channel().0, view).is_err());
        assert_eq!(std::fs::read_to_string(&path).unwrap(), "a letter");
    }
}
