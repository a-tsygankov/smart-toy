// The PC side of the LLM understanding: HTTPS (WinHTTP on Windows, libcurl
// on Linux) and API keys read from a local secrets file.
//
// Keys come from environment variables first, then from lines like
//     GROQ_API_KEY = '...'
// in setup-secrets.local.ps1 (found next to the working folder or above it,
// or given with --secrets). The file is read as text, never executed, and no
// key is ever printed: only provider names, models and HTTP status codes.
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
    // explicitPath: --secrets; otherwise TOY_SECRETS, then
    // setup-secrets.local.ps1 in the working folder or up to five folders up.
    static Secrets load(const std::string& explicitPath);
    // Environment variable first, then the file; "" if missing or a placeholder.
    std::string get(const std::string& name) const;
    const std::string& path() const { return path_; }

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
    std::string path_;
    std::map<std::string, std::string> values_;
};

}  // namespace toy::sim
