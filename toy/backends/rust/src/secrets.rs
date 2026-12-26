//! Keys for the language models: from the environment, then
//! `cloud-secrets.local.env`, then `setup-secrets.local.ps1`, like `toy-sim`.
//! Values never appear in messages.

use std::collections::HashMap;
use std::fmt;
use std::path::Path;

const CLOUD_FILE: &str = "cloud-secrets.local.env";
const SETUP_FILE: &str = "setup-secrets.local.ps1";

/// An online provider of language models.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash)]
pub enum Provider {
    Groq,
    Cloudflare,
    OpenRouter,
    Gemini,
}

impl Provider {
    pub const ALL: [Self; 4] = [Self::Groq, Self::Cloudflare, Self::OpenRouter, Self::Gemini];

    /// The brain's name for it.
    #[must_use]
    pub fn id(self) -> &'static str {
        match self {
            Self::Groq => "groq",
            Self::Cloudflare => "cloudflare",
            Self::OpenRouter => "openrouter",
            Self::Gemini => "gemini",
        }
    }

    fn key_names(self) -> &'static [&'static str] {
        match self {
            Self::Groq => &["GROQ_API_KEY"],
            Self::Cloudflare => &["CLOUDFLARE_AI_TOKEN", "CLOUDFLARE_API_KEY"],
            Self::OpenRouter => &["OPENROUTER_API_KEY"],
            Self::Gemini => &["GEMINI_API_KEY", "GOOGLE_API_KEY"],
        }
    }
}

/// A key. Its `Debug` form hides it.
#[derive(Clone)]
pub struct Key {
    pub token: String,
    /// Cloudflare's account, empty for the others.
    pub account: String,
    /// Where it was found, for people to read.
    pub source: String,
}

impl fmt::Debug for Key {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "Key(from {})", self.source)
    }
}

/// The keys found at the start.
#[derive(Debug, Default)]
pub struct Secrets {
    keys: HashMap<Provider, Key>,
    /// What a person should know, such as a 1Password reference in place of a key.
    pub problems: Vec<String>,
}

impl Secrets {
    /// Looks in the environment, then in the two files in `dir` or above it.
    #[must_use]
    pub fn load(dir: &Path) -> Self {
        let mut sources = vec![(
            "environment".to_owned(),
            std::env::vars().collect::<HashMap<_, _>>(),
        )];
        for (name, parse) in [
            (CLOUD_FILE, parse_env as fn(&str) -> _),
            (SETUP_FILE, parse_ps1),
        ] {
            if let Some(path) = find_upwards(dir, name)
                && let Ok(text) = std::fs::read_to_string(&path)
            {
                sources.push((name.to_owned(), parse(text.trim_start_matches('\u{feff}'))));
            }
        }
        Self::from_sources(&sources)
    }

    fn from_sources(sources: &[(String, HashMap<String, String>)]) -> Self {
        let mut found = Self::default();
        for provider in Provider::ALL {
            for (source, values) in sources {
                let Some((name, token)) = provider
                    .key_names()
                    .iter()
                    .find_map(|n| values.get(*n).filter(|v| !v.is_empty()).map(|v| (n, v)))
                else {
                    continue;
                };
                if token.starts_with("op://") {
                    found.problems.push(format!(
                        "{name} ({source}) is a 1Password reference, not a key: start with op run --env-file=.env.local"
                    ));
                    continue;
                }
                // A token goes with the account of its own source: another
                // one's account is a different Cloudflare customer.
                let account = values
                    .get("CLOUDFLARE_ACCOUNT_ID")
                    .cloned()
                    .unwrap_or_default();
                if provider == Provider::Cloudflare && account.is_empty() {
                    continue;
                }
                found.keys.insert(
                    provider,
                    Key {
                        token: token.clone(),
                        account,
                        source: source.clone(),
                    },
                );
                break;
            }
        }
        found
    }

    #[must_use]
    pub fn key(&self, provider: Provider) -> Option<&Key> {
        self.keys.get(&provider)
    }

    /// The providers with a key, in the order the brain tries them.
    pub fn providers(&self) -> impl Iterator<Item = Provider> + '_ {
        Provider::ALL
            .into_iter()
            .filter(|p| self.keys.contains_key(p))
    }
}

/// The file in `dir` or up to five folders above it.
#[must_use]
pub fn find_upwards(dir: &Path, name: &str) -> Option<std::path::PathBuf> {
    dir.ancestors()
        .take(6)
        .map(|d| d.join(name))
        .find(|p| p.exists())
}

fn is_placeholder(value: &str) -> bool {
    value.is_empty() || value == "GENERATE" || (value.starts_with('<') && value.ends_with('>'))
}

fn unquote(value: &str) -> Option<&str> {
    let quote = value.chars().next().filter(|c| matches!(c, '"' | '\''))?;
    value[1..].split_once(quote).map(|(inside, _)| inside)
}

/// `NAME=value` lines, with optional quotes, `export` and comments.
fn parse_env(text: &str) -> HashMap<String, String> {
    let mut out = HashMap::new();
    for line in text.lines().map(str::trim).filter(|l| !l.starts_with('#')) {
        let line = line.strip_prefix("export ").unwrap_or(line);
        let Some((name, value)) = line.split_once('=') else {
            continue;
        };
        let value = value.trim();
        let value =
            unquote(value).unwrap_or_else(|| value.split(" #").next().unwrap_or(value).trim());
        if !is_placeholder(value) {
            out.insert(name.trim().to_owned(), value.to_owned());
        }
    }
    out
}

/// `NAME = 'value'`, `$NAME = 'value'` and `$env:NAME = 'value'` lines.
fn parse_ps1(text: &str) -> HashMap<String, String> {
    let mut out = HashMap::new();
    for line in text.lines().map(str::trim) {
        let line = line.strip_prefix('$').unwrap_or(line);
        let line = line.strip_prefix("env:").unwrap_or(line);
        let Some((name, value)) = line.split_once('=') else {
            continue;
        };
        let name = name.trim();
        if !name.starts_with(|c: char| c.is_ascii_uppercase())
            || !name
                .chars()
                .all(|c| c.is_ascii_uppercase() || c.is_ascii_digit() || c == '_')
        {
            continue;
        }
        if let Some(value) = unquote(value.trim())
            && !is_placeholder(value)
        {
            out.insert(name.to_owned(), value.to_owned());
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    fn source(name: &str, values: &[(&str, &str)]) -> (String, HashMap<String, String>) {
        (
            name.to_owned(),
            values
                .iter()
                .map(|(k, v)| ((*k).to_owned(), (*v).to_owned()))
                .collect(),
        )
    }

    #[test]
    fn env_file_understands_quotes_comments_and_placeholders() {
        let v = parse_env(
            "# note\nexport A=one # why\nB = \"two # not a comment\"\nC=<your key>\nD=\n",
        );
        assert_eq!(v.get("A").map(String::as_str), Some("one"));
        assert_eq!(v.get("B").map(String::as_str), Some("two # not a comment"));
        assert_eq!(v.len(), 2);
    }

    #[test]
    fn ps1_file_takes_only_quoted_values_of_upper_case_names() {
        let v = parse_ps1(
            "$env:GROQ_API_KEY = 'abc'\n$other = 'x'\nGEMINI_API_KEY = \"def\"\n$X = Get-Thing\n",
        );
        assert_eq!(v.get("GROQ_API_KEY").map(String::as_str), Some("abc"));
        assert_eq!(v.get("GEMINI_API_KEY").map(String::as_str), Some("def"));
        assert_eq!(v.len(), 2);
    }

    #[test]
    fn the_first_source_wins() {
        let s = Secrets::from_sources(&[
            source("environment", &[("GEMINI_API_KEY", "first")]),
            source(
                "file",
                &[("GEMINI_API_KEY", "second"), ("GROQ_API_KEY", "g")],
            ),
        ]);
        assert_eq!(
            s.key(Provider::Gemini).map(|k| k.token.as_str()),
            Some("first")
        );
        assert_eq!(
            s.providers().collect::<Vec<_>>(),
            [Provider::Groq, Provider::Gemini]
        );
    }

    #[test]
    fn a_cloudflare_token_never_meets_the_account_of_another_source() {
        let s = Secrets::from_sources(&[
            source("environment", &[("CLOUDFLARE_AI_TOKEN", "t")]),
            source("file", &[("CLOUDFLARE_ACCOUNT_ID", "a")]),
        ]);
        assert!(s.key(Provider::Cloudflare).is_none());
    }

    #[test]
    fn a_one_password_reference_is_reported_and_not_used() {
        let s = Secrets::from_sources(&[source(
            "environment",
            &[("GEMINI_API_KEY", "op://vault/item/key")],
        )]);
        assert!(s.key(Provider::Gemini).is_none());
        assert_eq!(s.problems.len(), 1);
        assert!(!s.problems[0].contains("vault"));
    }

    #[test]
    fn debug_output_hides_the_key() {
        let s = Secrets::from_sources(&[source("environment", &[("GROQ_API_KEY", "very-secret")])]);
        assert!(!format!("{s:?}").contains("very-secret"));
    }
}
