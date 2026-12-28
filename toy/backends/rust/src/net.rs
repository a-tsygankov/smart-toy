//! Requests to language models. The toy names the provider's address and never
//! sees a key; this file adds it, and refuses every other address.

use std::io::ErrorKind;
use std::sync::{Mutex, PoisonError};
use std::time::Duration;

use serde_json::Value;
use ureq::http::Uri;

use crate::host::{HttpReply, HttpRequest};
use crate::models::{Choice, Tested};
use crate::secrets::{Provider, Secrets};

/// The toy's names for the model servers on this computer (`kOwnServer`,
/// `kOllamaServer`).
const LLAMACPP: &str = "my-server";
const OLLAMA: &str = "my-ollama";
/// And for a grown-up's own server, followed by its number: a turn that still
/// waits for a replaced server must not reach the next one.
const OWN: &str = "own-server-";
/// The account in the toy's Cloudflare addresses, replaced with the real one.
const ACCOUNT: &str = "/client/v4/accounts/proxy/";
const MAX_ANSWER: u64 = 4 * 1024 * 1024;

/// Where one request goes.
#[derive(Debug, PartialEq, Eq)]
struct Route {
    url: String,
    bearer: Option<String>,
}

/// Sends the brain's requests.
pub struct Net {
    agent: ureq::Agent,
    secrets: Secrets,
    llamacpp: Option<String>,
    ollama: Option<String>,
    /// Every own server of this run.
    own: Mutex<Vec<Choice>>,
}

fn base(address: &str) -> String {
    let address = address.trim_end_matches('/');
    address.strip_suffix("/v1").unwrap_or(address).to_owned()
}

impl Net {
    /// `llamacpp`: address of a llama.cpp server on this computer, if any.
    #[must_use]
    pub fn new(secrets: Secrets, llamacpp: Option<String>) -> Self {
        let agent = ureq::Agent::config_builder()
            .http_status_as_error(false)
            // A redirect could carry the key to another host.
            .max_redirects(0)
            .build()
            .new_agent();
        Self {
            agent,
            secrets,
            llamacpp: llamacpp.as_deref().map(base),
            ollama: None,
            own: Mutex::default(),
        }
    }

    /// Also asks Ollama at this address.
    #[must_use]
    pub fn with_ollama(mut self, address: Option<&str>) -> Self {
        self.ollama = address.map(base);
        self
    }

    /// Lets the toy ask this server; returns the name to give to the toy.
    pub fn add_own(&self, choice: Choice) -> String {
        let mut own = self.own.lock().unwrap_or_else(PoisonError::into_inner);
        own.push(choice);
        format!("http://{OWN}{}", own.len() - 1)
    }

    /// Puts the real addresses of the servers on this computer in what the
    /// brain says about them.
    #[must_use]
    pub fn readable(&self, mut health: Value) -> Value {
        let names = [(LLAMACPP, &self.llamacpp), (OLLAMA, &self.ollama)];
        for p in health["providers"].as_array_mut().into_iter().flatten() {
            for (name, base) in names {
                if let (Some(why), Some(base)) = (p["why"].as_str(), base) {
                    p["why"] = why.replace(&format!("http://{name}"), base).into();
                }
            }
        }
        health
    }

    fn own(&self, host: &str) -> Option<Choice> {
        let n: usize = host.strip_prefix(OWN)?.parse().ok()?;
        let own = self.own.lock().unwrap_or_else(PoisonError::into_inner);
        own.get(n).cloned()
    }

    /// Asks a server for its models. Waits ten seconds at most.
    #[must_use]
    pub fn test(&self, choice: &Choice) -> Tested {
        let request = HttpRequest {
            method: "GET".into(),
            url: String::new(),
            body: None,
            timeout_ms: 10_000,
        };
        Tested::read(&self.ask_own(&request, choice, "/v1/models"), &choice.model)
    }

    fn ask_own(&self, request: &HttpRequest, choice: &Choice, path: &str) -> HttpReply {
        let route = Route {
            url: format!("{}{path}", choice.base),
            bearer: Some(choice.key.clone()).filter(|k| !k.is_empty()),
        };
        let mut reply = self.reply(request, &route);
        // What a server says about a refusal can name the key, its address or
        // where it moved, and would go to the log and into marks.
        if reply.status != 0 && reply.status != 200 {
            reply.body.clear();
        }
        for secret in [&choice.key, &choice.base] {
            if !secret.is_empty() && reply.body.contains(secret.as_str()) {
                reply.body = reply.body.replace(secret.as_str(), "…");
            }
        }
        reply
    }

    #[must_use]
    pub fn secrets(&self) -> &Secrets {
        &self.secrets
    }

    /// The names the toy starts with, for example `gemini,llamacpp`.
    #[must_use]
    pub fn providers(&self) -> String {
        let mut names: Vec<_> = self.secrets.providers().map(Provider::id).collect();
        if self.llamacpp.is_some() {
            names.push("llamacpp");
        }
        if self.ollama.is_some() {
            names.push("ollama");
        }
        names.join(",")
    }

    fn route(&self, url: &str) -> Result<Route, &'static str> {
        let uri: Uri = url.parse().map_err(|_| "bad address")?;
        let host = uri.host().ok_or("bad address")?;
        let path = uri.path_and_query().map_or("/", |p| p.as_str());
        if host == LLAMACPP || host == OLLAMA {
            let base = if host == OLLAMA {
                &self.ollama
            } else {
                &self.llamacpp
            };
            let base = base.as_ref().ok_or("no model server on this computer")?;
            return Ok(Route {
                url: format!("{base}{path}"),
                bearer: None,
            });
        }
        if uri.scheme_str() != Some("https") || uri.port().is_some() || url.contains('@') {
            return Err("only the providers' own https addresses are allowed");
        }
        let provider = match host {
            "api.groq.com" => Provider::Groq,
            "api.cloudflare.com" => Provider::Cloudflare,
            "openrouter.ai" => Provider::OpenRouter,
            "generativelanguage.googleapis.com" => Provider::Gemini,
            _ => return Err("this address is not allowed"),
        };
        let key = self
            .secrets
            .key(provider)
            .ok_or("no key for this provider")?;
        let path = if provider == Provider::Cloudflare {
            // The token may do more than run models; the toy may not.
            let rest = path
                .strip_prefix(ACCOUNT)
                .filter(|r| r.starts_with("ai/"))
                .ok_or("this address is not allowed")?;
            format!("/client/v4/accounts/{}/{rest}", key.account)
        } else {
            path.to_owned()
        };
        Ok(Route {
            url: format!("https://{host}{path}"),
            bearer: Some(key.token.clone()),
        })
    }

    /// Sends a request and waits for the answer.
    #[must_use]
    pub fn send(&self, request: &HttpRequest) -> HttpReply {
        if let Ok(uri) = request.url.parse::<Uri>()
            && let Some(choice) = uri.host().and_then(|h| self.own(h))
        {
            let path = uri.path_and_query().map_or("/", |p| p.as_str());
            return self.ask_own(request, &choice, path);
        }
        let route = match self.route(&request.url) {
            Ok(route) => route,
            Err(why) => {
                return HttpReply {
                    body: why.to_owned(),
                    ..HttpReply::default()
                };
            }
        };
        self.reply(request, &route)
    }

    fn reply(&self, request: &HttpRequest, route: &Route) -> HttpReply {
        self.ask(request, route).unwrap_or_else(|e| HttpReply {
            body: describe(&e),
            ..HttpReply::default()
        })
    }

    fn ask(&self, request: &HttpRequest, route: &Route) -> Result<HttpReply, ureq::Error> {
        let timeout = Some(Duration::from_millis(if request.timeout_ms == 0 {
            30_000
        } else {
            request.timeout_ms
        }));
        let mut response = if request.method == "GET" {
            let mut r = self.agent.get(&route.url);
            if let Some(token) = &route.bearer {
                r = r.header("authorization", format!("Bearer {token}"));
            }
            r.config().timeout_global(timeout).build().call()?
        } else {
            let mut r = self
                .agent
                .post(&route.url)
                .header("content-type", "application/json");
            if let Some(token) = &route.bearer {
                r = r.header("authorization", format!("Bearer {token}"));
            }
            r.config()
                .timeout_global(timeout)
                .build()
                .send(request.body.as_deref().unwrap_or(""))?
        };
        let retry_after_s = response
            .headers()
            .get("retry-after")
            .and_then(|v| v.to_str().ok())
            .and_then(|v| v.parse().ok())
            .unwrap_or(0);
        let status = response.status().as_u16();
        let body = response
            .body_mut()
            .with_config()
            .limit(MAX_ANSWER)
            .read_to_string()?;
        Ok(HttpReply {
            status,
            body,
            retry_after_s,
        })
    }
}

/// Why it failed, without the address (it holds the account).
fn describe(e: &ureq::Error) -> String {
    match e {
        ureq::Error::Timeout(_) => "no answer in time".to_owned(),
        ureq::Error::HostNotFound => "the host was not found (offline?)".to_owned(),
        ureq::Error::ConnectionFailed => "could not connect".to_owned(),
        ureq::Error::Io(io) if io.kind() == ErrorKind::ConnectionRefused => {
            "nothing answers at this address".to_owned()
        }
        ureq::Error::Io(io) => format!("network: {}", io.kind()),
        _ => "the request failed".to_owned(),
    }
}

#[cfg(test)]
mod tests {
    use std::io::{Read, Write};
    use std::net::TcpListener;

    use super::*;

    fn net(vars: &str) -> Net {
        let dir = tempfile::tempdir().expect("a temporary folder");
        std::fs::write(dir.path().join("cloud-secrets.local.env"), vars).expect("written");
        Net::new(
            Secrets::load(dir.path()),
            Some("http://127.0.0.1:9/v1/".into()),
        )
    }

    #[test]
    fn the_cloudflare_account_is_filled_in() {
        let n = net("CLOUDFLARE_AI_TOKEN=t\nCLOUDFLARE_ACCOUNT_ID=acc\n");
        let r = n
            .route(
                "https://api.cloudflare.com/client/v4/accounts/proxy/ai/models/search?per_page=1",
            )
            .expect("allowed");
        assert_eq!(
            r.url,
            "https://api.cloudflare.com/client/v4/accounts/acc/ai/models/search?per_page=1"
        );
        assert_eq!(r.bearer.as_deref(), Some("t"));
    }

    #[test]
    fn other_addresses_are_refused() {
        let n = net("CLOUDFLARE_AI_TOKEN=t\nCLOUDFLARE_ACCOUNT_ID=acc\nGROQ_API_KEY=g\n");
        for url in [
            "https://example.com/",
            "http://api.groq.com/openai/v1/models",
            "https://api.groq.com.example.com/",
            "https://api.groq.com:8443/",
            "https://api.groq.com@example.com/",
            "https://api.cloudflare.com/client/v4/accounts/proxy/workers/scripts",
            "https://api.cloudflare.com/client/v4/user/tokens",
            "http://127.0.0.1:22/",
            "file:///etc/passwd",
        ] {
            assert!(n.route(url).is_err(), "{url}");
        }
    }

    #[test]
    fn the_local_server_gets_no_key() {
        let r = net("GROQ_API_KEY=g\n")
            .route("http://my-server/v1/models")
            .expect("allowed");
        assert_eq!(
            r,
            Route {
                url: "http://127.0.0.1:9/v1/models".into(),
                bearer: None
            }
        );
    }

    #[test]
    fn a_missing_server_is_named_by_its_address() {
        let health = serde_json::json!({ "providers": [
            { "why": "is not running at http://my-server (x)" }, { "state": "ready" },
        ] });
        let shown = net("").readable(health);
        assert_eq!(
            shown["providers"][0]["why"],
            "is not running at http://127.0.0.1:9 (x)"
        );
        assert_eq!(
            shown["providers"][1].as_object().map(serde_json::Map::len),
            Some(1)
        );
    }

    #[test]
    fn a_redirect_is_not_followed_and_a_status_is_not_an_error() {
        let server = TcpListener::bind("127.0.0.1:0").expect("a port");
        let at = server.local_addr().expect("an address");
        let served = std::thread::spawn(move || {
            let (mut s, _) = server.accept().expect("a request");
            let mut seen = [0u8; 2048];
            let n = s.read(&mut seen).expect("readable");
            s.write_all(b"HTTP/1.1 302 Found\r\nlocation: http://example.com/\r\nretry-after: 7\r\ncontent-length: 2\r\n\r\nno")
                .expect("writable");
            String::from_utf8_lossy(&seen[..n]).into_owned()
        });
        let n = Net::new(Secrets::default(), Some(format!("http://{at}")));
        let reply = n.send(&HttpRequest {
            method: "GET".into(),
            url: "http://my-server/v1/models".into(),
            body: None,
            timeout_ms: 2000,
        });
        assert_eq!(
            reply,
            HttpReply {
                status: 302,
                body: "no".into(),
                retry_after_s: 7
            }
        );
        assert!(
            !served
                .join()
                .expect("served")
                .to_lowercase()
                .contains("authorization")
        );
    }

    /// Answers every request with this; returns its address and what was asked.
    fn server(answer: &'static str) -> (String, std::sync::mpsc::Receiver<String>) {
        let server = TcpListener::bind("127.0.0.1:0").expect("a port");
        let at = format!("http://{}", server.local_addr().expect("an address"));
        let (asked, seen) = std::sync::mpsc::channel();
        std::thread::spawn(move || {
            for stream in server.incoming() {
                let mut stream = stream.expect("a request");
                let mut buffer = [0u8; 4096];
                let n = stream.read(&mut buffer).expect("readable");
                stream.write_all(answer.as_bytes()).expect("writable");
                if asked
                    .send(String::from_utf8_lossy(&buffer[..n]).into_owned())
                    .is_err()
                {
                    break;
                }
            }
        });
        (at, seen)
    }

    #[test]
    fn an_own_server_gets_its_key_and_cannot_tell_it_to_the_toy() {
        let (at, seen) = server(
            "HTTP/1.1 200 OK\r\ncontent-length: 14\r\nconnection: close\r\n\r\nyou sent k-123",
        );
        let n = net("");
        let own = |base: &str| Choice {
            base: base.into(),
            key: "k-123".into(),
            ..Choice::default()
        };
        let first = n.add_own(own(&at));
        // One chosen later has another name.
        let second = n.add_own(own("http://127.0.0.1:9"));
        assert_ne!(first, second);
        let ask = |url: &str| {
            n.send(&HttpRequest {
                method: "GET".into(),
                url: format!("{url}/v1/models"),
                body: None,
                timeout_ms: 2000,
            })
        };
        assert_eq!(ask(&first).body, "you sent …");
        let request = seen.recv().expect("asked").to_lowercase();
        assert!(request.starts_with("get /v1/models "), "{request}");
        assert!(request.contains("authorization: bearer k-123"), "{request}");
        assert_eq!(ask(&second).status, 0);
        assert_eq!(ask("http://own-server-7").status, 0);

        let (at, _seen) =
            server("HTTP/1.1 401 No\r\ncontent-length: 9\r\nconnection: close\r\n\r\nbad k-123");
        let refused = n.add_own(own(&at));
        assert_eq!(
            (ask(&refused).status, ask(&refused).body),
            (401, String::new())
        );
        assert!(n.test(&own(&at)).message.contains("Check the API key"));
    }

    #[test]
    fn a_dead_server_is_status_zero_with_a_reason() {
        let reply = net("").send(&HttpRequest {
            method: "GET".into(),
            url: "http://my-server/v1/models".into(),
            body: None,
            timeout_ms: 1000,
        });
        assert_eq!(reply.status, 0);
        assert!(!reply.body.is_empty());
    }
}
