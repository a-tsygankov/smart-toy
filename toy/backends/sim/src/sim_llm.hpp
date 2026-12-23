// The PC side of the LLM understanding: HTTPS (WinHTTP on Windows, libcurl
// on Linux) and API keys read from a local secrets file.
//
// Keys come from environment variables first, then from NAME=value lines of
// cloud-secrets.local.env, then from lines like
//     GROQ_API_KEY = '...'
// in setup-secrets.local.ps1 (found next to the working folder or above it).
// --secrets names one file to read instead of both. Files are read as text,
// never executed, and no key is ever printed: only where it came from,
// provider names, models and HTTP status codes.
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>

#include "toy/brain/llm.hpp"

namespace toy::sim {

// Null when this build has no HTTPS transport (Linux without libcurl).
std::unique_ptr<brain::HttpClient> makeHttpClient();

class Secrets {
public:
    // explicitPath: --secrets, else TOY_SECRETS: the only file read. Without
    // one: the language model keys of cloudPath (cloud-secrets.local.env), then
    // setup-secrets.local.ps1 in the working folder or up to five folders up.
    static Secrets load(const std::string& explicitPath, const std::string& cloudPath = "");
    // Environment variable first, then the files; "" if missing or a placeholder.
    std::string get(const std::string& name) const;
    // Where the key of a provider ("gemini") comes from: "environment", the
    // file's name, or "" when it has none. Never the key.
    std::string keySource(const std::string& provider) const;

    // NAME = 'value' / NAME = "value" lines of PowerShell-style text.
    static std::map<std::string, std::string> parse(const std::string& text);

    // What brain::knownProviders reads: the keys, plus the local model
    // servers' addresses. local = --llm-local: "auto" fills in the default
    // addresses (llama-server :8080, Ollama :11434) unless TOY_LLAMACPP_URL /
    // TOY_OLLAMA_URL are set; "off" leaves the local servers out; a URL is
    // used for the "llamacpp" provider (any OpenAI-compatible server) and
    // Ollama is then left out unless TOY_OLLAMA_URL is set.
    std::function<std::string(const std::string&)> lookup(const std::string& local) const;

private:
    struct Value {
        std::string text, file;
    };
    std::map<std::string, Value> values_;
};

}  // namespace toy::sim
