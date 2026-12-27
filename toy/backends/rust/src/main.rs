use std::path::PathBuf;
#[cfg(unix)]
use std::sync::Arc;
use std::time::{Duration, Instant};

use anyhow::{Context, Result, bail};
use clap::Parser;
use toy_sim_rs::app;
#[cfg(unix)]
use toy_sim_rs::control::Control;
use toy_sim_rs::net::Net;
use toy_sim_rs::secrets::Secrets;
use toy_sim_rs::session::{Command, Options, Remote, Session, Switch, Who};
use toy_sim_rs::sherpa::find_models;
use toy_sim_rs::voice::read_wav;

/// The smart toy's simulator in Rust: the toy's WebAssembly in a native window.
#[derive(Parser)]
#[command(version)]
struct Args {
    /// Where the toy's memories are kept
    #[arg(long, default_value = ".toy-sim-rs")]
    data: PathBuf,
    /// Folder with recognition and voices (default: .toy-sim here or above)
    #[arg(long)]
    models: Option<PathBuf>,
    /// Model servers on this computer: auto (llama.cpp and Ollama), off, or an address
    #[arg(long, default_value = "auto")]
    local_llm: String,
    /// Model name for them (default: the best they have)
    #[arg(long, default_value = "")]
    local_model: String,
    /// Follow the script only: no language model at all
    #[arg(long)]
    offline: bool,
    /// No window: say this to the toy and print the talk (repeat for more turns)
    #[arg(long, value_name = "WORDS")]
    say: Vec<String>,
    /// No window: let the toy hear this WAV file (16 kHz, mono, 16-bit)
    #[arg(long, value_name = "FILE")]
    hear: Vec<PathBuf>,
    /// Let other programs of this user talk to the toy through a socket at this path
    #[cfg(unix)]
    #[arg(long, value_name = "PATH")]
    control: Option<PathBuf>,
}

fn main() -> Result<()> {
    let args = Args::parse();
    let here = std::env::current_dir()?;
    let set = |name| std::env::var(name).ok().filter(|v| !v.is_empty());
    let ollama = set("TOY_OLLAMA_URL");
    // As in `toy-sim`: one named server leaves Ollama out unless it is set.
    let (llamacpp, ollama) = match args.local_llm.as_str() {
        _ if args.offline => (None, None),
        "off" => (None, None),
        "auto" => (
            set("TOY_LLAMACPP_URL").or_else(|| Some("http://127.0.0.1:8080".into())),
            ollama.or_else(|| Some("http://127.0.0.1:11434".into())),
        ),
        url if url.starts_with("http://") || url.starts_with("https://") => {
            (Some(url.to_owned()), ollama)
        }
        other => bail!("--local-llm takes auto, off or an address, not {other:?}"),
    };
    let secrets = if args.offline {
        Secrets::default()
    } else {
        Secrets::load(&here)
    };
    let scripted = !args.say.is_empty() || !args.hear.is_empty();
    let options = Options {
        data: args.data,
        models: args.models.or_else(|| find_models(&here)),
        switch: if args.offline || scripted {
            Switch::Off
        } else if args.local_llm == "auto" {
            Switch::Saved
        } else {
            Switch::ThisRun
        },
        local_model: args.local_model,
        silent: scripted,
        seed: None,
    };
    let net = Net::new(secrets, llamacpp).with_ollama(ollama.as_deref());
    let (session, remote) = Session::start(options, net)?;
    #[cfg(unix)]
    let _control = args
        .control
        .map(|path| Control::open(&path, remote.commands.clone(), Arc::clone(&remote.view)))
        .transpose()?;
    if scripted {
        talk(session, &remote, &args.say, &args.hear)
    } else {
        app::run(session, remote)
    }
}

/// A talk without a window, printed line by line.
fn talk(mut session: Session, remote: &Remote, say: &[String], hear: &[PathBuf]) -> Result<()> {
    let mut printed = 0;
    settle(&mut session, remote, &mut printed)?;
    for words in say {
        remote.send(Command::Say(words.clone()));
        settle(&mut session, remote, &mut printed)?;
    }
    for file in hear {
        let bytes =
            std::fs::read(file).with_context(|| format!("cannot read {}", file.display()))?;
        let (pcm, rate) = read_wav(&bytes)?;
        if rate != 16_000 {
            bail!("{} has {rate} samples a second, not 16000", file.display());
        }
        session.hear(&pcm)?;
        settle(&mut session, remote, &mut printed)?;
    }
    // The toy's threads may still wait for a model; nothing is left to save.
    std::process::exit(0)
}

/// Ticks until the toy has been idle for a moment, printing what is new.
fn settle(session: &mut Session, remote: &Remote, printed: &mut u64) -> Result<()> {
    let began = Instant::now();
    let mut quiet = Instant::now();
    while quiet.elapsed() < Duration::from_millis(1500) {
        if began.elapsed() > Duration::from_secs(120) {
            bail!("the toy did not finish in two minutes");
        }
        session.step()?;
        let view = remote
            .view
            .lock()
            .map_err(|_| anyhow::anyhow!("the view is damaged"))?;
        for line in view.lines.iter().filter(|l| l.n > *printed) {
            let who = match line.who {
                Who::Toy => "Toy",
                Who::Child => "Child",
                Who::Brain => "Brain",
            };
            println!("{who}: {}", line.text);
        }
        *printed = view.lines.last().map_or(*printed, |l| l.n);
        // Ready is waiting; Listening after a question is the toy's own patience.
        if !matches!(view.status.mode.to_lowercase().as_str(), "idle" | "resting") {
            quiet = Instant::now();
        }
        drop(view);
        std::thread::sleep(Duration::from_millis(10));
    }
    Ok(())
}
