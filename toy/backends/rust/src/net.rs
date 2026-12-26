//! Requests to language models. The toy names the provider's address and never
//! sees a key; this file adds it, and refuses every other address.

use std::io::ErrorKind;
use std::time::Duration;

use ureq::http::Uri;

use crate::host::{HttpReply, HttpRequest};
use crate::secrets::{Provider, Secrets};

/// The toy's name for the model server on this computer (`kOwnServer`).
const LOCAL: &str = "my-server";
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
    local: Option<String>,
}

impl Net {
    /// `local`: address of a model server on this computer, if any.
    #[must_use]
    pub fn new(secrets: Secrets, local: Option<String>) -> Self {
        let agent = ureq::Agent::config_builder()
            .http_status_as_error(false)
            // A redirect could carry the key to another host.
            .max_redirects(0)
            .build()
            .new_agent();
        let local = local.map(|l| l.trim_end_matches('/').trim_end_matches("/v1").to_owned());
        Self {
            agent,
            secrets,
            local,
        }
    }

    #[must_use]
    pub fn secrets(&self) -> &Secrets {
        &self.secrets
    }

    /// The names the toy starts with, for example `gemini,local`.
    #[must_use]
    pub fn providers(&self) -> String {
        let mut names: Vec<_> = self.secrets.providers().map(Provider::id).collect();
        if self.local.is_some() {
            names.push("local");
        }
        names.join(",")
    }

    fn route(&self, url: &str) -> Result<Route, &'static str> {
        let uri: Uri = url.parse().map_err(|_| "bad address")?;
        let host = uri.host().ok_or("bad address")?;
        let path = uri.path_and_query().map_or("/", |p| p.as_str());
        if host == LOCAL {
            let base = self
                .local
                .as_ref()
                .ok_or("no model server on this computer")?;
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
        let route = match self.route(&request.url) {
            Ok(route) => route,
            Err(why) => {
                return HttpReply {
                    body: why.to_owned(),
                    ..HttpReply::default()
                };
            }
        };
        self.ask(request, &route).unwrap_or_else(|e| HttpReply {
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
