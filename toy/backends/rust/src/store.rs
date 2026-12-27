//! What the simulator keeps, in a folder of its own (`.toy-sim-rs`): the toy's
//! memories, comments, runs of written conversations and the performance log.

use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};

use anyhow::{Context, Result, bail};
use serde_json::Value;

const SUFFIX: &str = ".bin";

pub struct Store {
    dir: PathBuf,
}

impl Store {
    /// # Errors
    ///
    /// When the folder cannot be made.
    pub fn open(dir: &Path) -> Result<Self> {
        fs::create_dir_all(dir.join("runs"))
            .with_context(|| format!("cannot make {}", dir.display()))?;
        Ok(Self {
            dir: dir.to_owned(),
        })
    }

    /// Only the brain's own keys become file names.
    fn blob(&self, key: &str) -> Result<PathBuf> {
        let rest = key.strip_prefix("brain.").unwrap_or_default();
        let plain =
            |c: char| c.is_ascii_lowercase() || c.is_ascii_digit() || matches!(c, '_' | '.' | '-');
        if rest.is_empty() || rest.len() > 40 || !rest.chars().all(plain) {
            bail!("not a memory of the toy: {key:?}");
        }
        Ok(self.dir.join(format!("{key}{SUFFIX}")))
    }

    /// Replaces the memory as a whole: a crash leaves the old one or the new one.
    ///
    /// # Errors
    ///
    /// When the disk refuses, or `key` is not a memory of the toy.
    pub fn put(&self, key: &str, value: &[u8]) -> Result<()> {
        replace(&self.blob(key)?, value)
    }

    /// # Errors
    ///
    /// When it exists and cannot be removed.
    pub fn remove(&self, key: &str) -> Result<()> {
        match fs::remove_file(self.blob(key)?) {
            Err(e) if e.kind() != std::io::ErrorKind::NotFound => Err(e.into()),
            _ => Ok(()),
        }
    }

    /// Everything the toy remembers.
    ///
    /// # Errors
    ///
    /// When a file cannot be read: the toy must not start as if it had forgotten.
    pub fn all(&self) -> Result<Vec<(String, Vec<u8>)>> {
        let mut out = Vec::new();
        for entry in fs::read_dir(&self.dir)? {
            let path = entry?.path();
            let Some(key) = path
                .file_name()
                .and_then(|n| n.to_str())
                .and_then(|n| n.strip_suffix(SUFFIX))
            else {
                continue;
            };
            if self.blob(key).is_ok() {
                out.push((
                    key.to_owned(),
                    fs::read(&path).with_context(|| format!("cannot read {}", path.display()))?,
                ));
            }
        }
        Ok(out)
    }

    /// Adds a line to a log, for example `comments`.
    ///
    /// # Errors
    ///
    /// When the disk refuses.
    pub fn append(&self, log: &str, row: &Value) -> Result<()> {
        let mut f = fs::OpenOptions::new()
            .create(true)
            .append(true)
            .open(self.dir.join(format!("{log}.jsonl")))?;
        f.write_all(format!("{row}\n").as_bytes())?;
        Ok(())
    }

    fn run(&self, id: &str) -> Result<PathBuf> {
        if id.is_empty()
            || id.len() > 100
            || !id
                .chars()
                .all(|c| c.is_ascii_alphanumeric() || matches!(c, '-' | '_'))
        {
            bail!("not the id of a run: {id:?}");
        }
        Ok(self.dir.join("runs").join(format!("{id}.json")))
    }

    /// Keeps a run of a written conversation.
    ///
    /// # Errors
    ///
    /// When the record has no id or the disk refuses.
    pub fn keep_run(&self, record: &Value) -> Result<()> {
        let id = record["head"]["id"]
            .as_str()
            .context("a run without an id")?;
        replace(&self.run(id)?, record.to_string().as_bytes())
    }

    /// The saved runs, newest first; files that are not runs are left out.
    ///
    /// # Errors
    ///
    /// When the folder cannot be read.
    pub fn runs(&self, most: usize) -> Result<Vec<Value>> {
        let mut found: Vec<Value> = fs::read_dir(self.dir.join("runs"))?
            .filter_map(|e| serde_json::from_slice(&fs::read(e.ok()?.path()).ok()?).ok())
            .filter(|r: &Value| r["head"]["id"].is_string())
            .collect();
        found.sort_by(|a, b| b["head"]["at"].as_str().cmp(&a["head"]["at"].as_str()));
        found.truncate(most);
        Ok(found)
    }

    /// # Errors
    ///
    /// When it is not there or cannot be removed.
    pub fn forget_run(&self, id: &str) -> Result<()> {
        Ok(fs::remove_file(self.run(id)?)?)
    }

    /// # Errors
    ///
    /// When the disk refuses.
    pub fn save_settings(&self, json: &str) -> Result<()> {
        replace(&self.dir.join("settings.json"), json.as_bytes())
    }

    /// Keeps which models to ask, readable by this user only: it may hold a key.
    ///
    /// # Errors
    ///
    /// When the disk refuses.
    pub fn save_models(&self, json: &str) -> Result<()> {
        replace(&self.dir.join("llm.json"), json.as_bytes())
    }

    #[must_use]
    pub fn models(&self) -> Option<String> {
        fs::read_to_string(self.dir.join("llm.json")).ok()
    }

    #[must_use]
    pub fn settings(&self) -> Option<String> {
        fs::read_to_string(self.dir.join("settings.json")).ok()
    }
}

fn replace(path: &Path, bytes: &[u8]) -> Result<()> {
    let mut new = path.as_os_str().to_owned();
    new.push(".tmp");
    let new = PathBuf::from(new);
    // One left by a crash would keep its own permissions.
    let _ = fs::remove_file(&new);
    let mut options = fs::OpenOptions::new();
    options.write(true).create_new(true);
    #[cfg(unix)]
    std::os::unix::fs::OpenOptionsExt::mode(&mut options, 0o600);
    let mut f = options
        .open(&new)
        .with_context(|| format!("cannot write {}", new.display()))?;
    f.write_all(bytes)?;
    f.sync_all()?;
    fs::rename(&new, path).with_context(|| format!("cannot replace {}", path.display()))
}

#[cfg(test)]
mod tests {
    use serde_json::json;

    use super::*;

    fn store() -> (tempfile::TempDir, Store) {
        let dir = tempfile::tempdir().expect("a temporary folder");
        let store = Store::open(dir.path()).expect("opens");
        (dir, store)
    }

    #[test]
    fn a_memory_comes_back_and_can_be_removed() {
        let (_dir, s) = store();
        s.put("brain.profile", b"old").expect("saved");
        s.put("brain.profile", b"name=\xd0\x9c").expect("saved");
        assert_eq!(
            s.all().expect("read"),
            [("brain.profile".to_owned(), b"name=\xd0\x9c".to_vec())]
        );
        s.remove("brain.profile").expect("removed");
        s.remove("brain.profile").expect("removing twice is fine");
        assert!(s.all().expect("read").is_empty());
    }

    #[test]
    fn a_key_cannot_leave_the_folder() {
        let (_dir, s) = store();
        for key in [
            "brain./../x",
            "../x",
            "brain.",
            "core.turns",
            "brain.A",
            "brain.a/b",
        ] {
            assert!(s.put(key, b"").is_err(), "{key}");
        }
    }

    #[test]
    fn runs_are_newest_first_and_need_a_plain_id() {
        let (_dir, s) = store();
        for (id, at) in [("a", "2026-01-01"), ("b", "2026-01-02")] {
            s.keep_run(&json!({"head": {"id": id, "at": at}}))
                .expect("kept");
        }
        assert!(s.keep_run(&json!({"head": {"id": "../x"}})).is_err());
        let ids: Vec<_> = s
            .runs(9)
            .expect("read")
            .iter()
            .map(|r| r["head"]["id"].to_string())
            .collect();
        assert_eq!(ids, ["\"b\"", "\"a\""]);
        s.forget_run("b").expect("forgotten");
        assert_eq!(s.runs(9).expect("read").len(), 1);
    }
}
