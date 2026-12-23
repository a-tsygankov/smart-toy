#include "sim_llm.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

#include "sim_cloud_marks.hpp"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#elif defined(TOY_SIM_HAS_CURL)
#include <curl/curl.h>
#endif

namespace toy::sim {

// ------------------------------------------------------------------- HTTPS
#if defined(_WIN32)
namespace {
std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

struct Handle {
    HINTERNET h = nullptr;
    explicit Handle(HINTERNET x) : h(x) {}
    ~Handle() {
        if (h) WinHttpCloseHandle(h);
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};

class WinHttpClient : public brain::HttpClient {
public:
    WinHttpClient()
        : session_(WinHttpOpen(L"smart-toy-sim/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                               WINHTTP_NO_PROXY_BYPASS, 0)) {}
    bool ok() const { return session_.h != nullptr; }

    brain::HttpResponse request(const std::string& method, const std::string& url, const Headers& headers,
                                const std::string& body, int timeoutMs) override {
        brain::HttpResponse out;
        const std::wstring wurl = widen(url);
        URL_COMPONENTS uc{};
        uc.dwStructSize = sizeof uc;
        wchar_t host[256] = {};
        wchar_t path[2048] = {};
        uc.lpszHostName = host;
        uc.dwHostNameLength = 255;
        uc.lpszUrlPath = path;
        uc.dwUrlPathLength = 2047;
        wchar_t extra[2048] = {};
        uc.lpszExtraInfo = extra;
        uc.dwExtraInfoLength = 2047;
        if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) {
            out.error = "bad URL";
            return out;
        }
        Handle connect(WinHttpConnect(session_.h, host, uc.nPort, 0));
        if (!connect.h) {
            out.error = "connect failed (" + std::to_string(GetLastError()) + ")";
            return out;
        }
        const std::wstring object = std::wstring(path) + extra;
        Handle req(WinHttpOpenRequest(connect.h, widen(method).c_str(), object.c_str(), nullptr, WINHTTP_NO_REFERER,
                                      WINHTTP_DEFAULT_ACCEPT_TYPES,
                                      uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0));
        if (!req.h) {
            out.error = "request failed (" + std::to_string(GetLastError()) + ")";
            return out;
        }
        // As with libcurl below: a key must not follow a redirect to another host.
        DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(req.h, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof never);
        WinHttpSetTimeouts(req.h, timeoutMs, timeoutMs, timeoutMs, timeoutMs);
        std::wstring hdr;
        for (const auto& [k, v] : headers) hdr += widen(k) + L": " + widen(v) + L"\r\n";
        const BOOL sent = WinHttpSendRequest(req.h, hdr.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : hdr.c_str(),
                                             hdr.empty() ? 0 : static_cast<DWORD>(-1L),
                                             body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(body.data()),
                                             static_cast<DWORD>(body.size()), static_cast<DWORD>(body.size()), 0);
        if (!sent || !WinHttpReceiveResponse(req.h, nullptr)) {
            const DWORD e = GetLastError();
            out.error = e == ERROR_WINHTTP_TIMEOUT ? "timeout" : "network error " + std::to_string(e);
            return out;
        }
        DWORD status = 0, size = sizeof status;
        WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &status, &size, WINHTTP_NO_HEADER_INDEX);
        DWORD retry = 0;
        size = sizeof retry;
        if (WinHttpQueryHeaders(req.h, WINHTTP_QUERY_RETRY_AFTER | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &retry, &size, WINHTTP_NO_HEADER_INDEX))
            out.retryAfterSec = static_cast<int>(retry);
        for (;;) {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(req.h, &avail) || avail == 0) break;
            std::string chunk(avail, '\0');
            DWORD read = 0;
            if (!WinHttpReadData(req.h, chunk.data(), avail, &read) || read == 0) break;
            out.body.append(chunk.data(), read);
            if (out.body.size() > (8u << 20)) break;
        }
        out.status = static_cast<int>(status);
        return out;
    }

private:
    Handle session_;
};
}  // namespace

std::unique_ptr<brain::HttpClient> makeHttpClient() {
    auto c = std::make_unique<WinHttpClient>();
    if (!c->ok()) return nullptr;
    return c;
}

#elif defined(TOY_SIM_HAS_CURL)
namespace {
size_t onBody(char* p, size_t n, size_t m, void* user) {
    static_cast<std::string*>(user)->append(p, n * m);
    return n * m;
}

class CurlHttpClient : public brain::HttpClient {
public:
    CurlHttpClient() { curl_global_init(CURL_GLOBAL_DEFAULT); }
    ~CurlHttpClient() override { curl_global_cleanup(); }

    brain::HttpResponse request(const std::string& method, const std::string& url, const Headers& headers,
                                const std::string& body, int timeoutMs) override {
        brain::HttpResponse out;
        CURL* c = curl_easy_init();
        if (!c) {
            out.error = "curl init failed";
            return out;
        }
        curl_slist* list = nullptr;
        for (const auto& [k, v] : headers) list = curl_slist_append(list, (k + ": " + v).c_str());
        curl_easy_setopt(c, CURLOPT_URL, url.c_str());
        curl_easy_setopt(c, CURLOPT_NOPROXY, "127.0.0.1,localhost,::1");  // local model servers
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, list);
        curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, static_cast<long>(timeoutMs));
        curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, onBody);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &out.body);
        if (method == "POST") {
            curl_easy_setopt(c, CURLOPT_POSTFIELDS, body.c_str());
            curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, static_cast<long>(body.size()));
        }
        const CURLcode rc = curl_easy_perform(c);
        if (rc == CURLE_OK) {
            long status = 0;
            curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
            out.status = static_cast<int>(status);
#if LIBCURL_VERSION_NUM >= 0x074200
            curl_off_t retry = 0;
            if (curl_easy_getinfo(c, CURLINFO_RETRY_AFTER, &retry) == CURLE_OK) out.retryAfterSec = static_cast<int>(retry);
#endif
        } else {
            out.error = rc == CURLE_OPERATION_TIMEDOUT ? "timeout" : curl_easy_strerror(rc);
        }
        curl_slist_free_all(list);
        curl_easy_cleanup(c);
        return out;
    }
};
}  // namespace

std::unique_ptr<brain::HttpClient> makeHttpClient() { return std::make_unique<CurlHttpClient>(); }

#else
std::unique_ptr<brain::HttpClient> makeHttpClient() { return nullptr; }
#endif

// ----------------------------------------------------------------- secrets
namespace {
std::string envVar(const char* name);
}

std::map<std::string, std::string> Secrets::parse(const std::string& text) {
    std::map<std::string, std::string> out;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        size_t i = 0;
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        if (i < line.size() && line[i] == '$') ++i;  // $NAME = '...'
        if (i < line.size() && line.compare(i, 4, "env:") == 0) i += 4;  // $env:NAME = '...'
        const size_t nameStart = i;
        while (i < line.size() && ((line[i] >= 'A' && line[i] <= 'Z') || (line[i] >= '0' && line[i] <= '9') ||
                                   line[i] == '_'))
            ++i;
        if (i == nameStart || line[nameStart] < 'A' || line[nameStart] > 'Z') continue;
        const std::string name = line.substr(nameStart, i - nameStart);
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        if (i >= line.size() || line[i] != '=') continue;
        ++i;
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        if (i >= line.size() || (line[i] != '\'' && line[i] != '"')) continue;
        const char q = line[i++];
        const size_t end = line.find(q, i);
        if (end == std::string::npos) continue;
        std::string value = line.substr(i, end - i);
        if (value.empty() || (value.front() == '<' && value.back() == '>') || value == "GENERATE") continue;
        out[name] = value;
    }
    return out;
}

namespace {
// Both kinds of lines: NAME = 'value' of a .ps1, NAME=value of anything else.
std::map<std::string, std::string> readSecrets(const std::filesystem::path& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::stringstream buf;
    buf << f.rdbuf();
    std::string text = buf.str();
    if (text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);  // Notepad's byte order mark
    return path.extension() == ".ps1" ? Secrets::parse(text) : parseEnvFile(text);
}

// The names a provider's key can have, the first one present is used.
std::vector<const char*> keyNames(const std::string& provider) {
    if (provider == "groq") return {"GROQ_API_KEY"};
    if (provider == "cloudflare") return {"CLOUDFLARE_AI_TOKEN", "CLOUDFLARE_API_KEY"};
    if (provider == "openrouter") return {"OPENROUTER_API_KEY"};
    if (provider == "gemini") return {"GEMINI_API_KEY", "GOOGLE_API_KEY"};
    return {};
}

std::filesystem::path findUpwards(const char* name) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path dir = fs::current_path(ec);
    for (int up = 0; up <= 5 && !ec && !dir.empty(); ++up) {
        if (fs::exists(dir / name, ec)) return dir / name;
        if (!dir.has_parent_path() || dir.parent_path() == dir) break;
        dir = dir.parent_path();
    }
    return {};
}
}  // namespace

Secrets Secrets::load(const std::string& explicitPath, const std::string& cloudPath) {
    namespace fs = std::filesystem;
    Secrets s;
    const std::string only = explicitPath.empty() ? envVar("TOY_SECRETS") : explicitPath;
    const fs::path base = only.empty() ? findUpwards("setup-secrets.local.ps1") : fs::path(only);
    if (!base.empty())
        for (const auto& [name, value] : readSecrets(base)) s.values_[name] = {value, base.filename().string()};
    if (!only.empty() || cloudPath.empty()) return s;

    const fs::path cloud(cloudPath);
    const auto values = readSecrets(cloud);
    for (const char* provider : {"groq", "cloudflare", "openrouter", "gemini"}) {
        // A key goes with the other names of its own file: another file's
        // token must not meet this file's Cloudflare account.
        std::vector<const char*> names = keyNames(provider);
        if (std::none_of(names.begin(), names.end(), [&](const char* n) { return values.count(n) > 0; })) continue;
        if (std::string(provider) == "cloudflare") {
            if (!values.count("CLOUDFLARE_ACCOUNT_ID")) continue;
            names.push_back("CLOUDFLARE_ACCOUNT_ID");
        }
        for (const char* n : names) {
            s.values_.erase(n);
            if (const auto it = values.find(n); it != values.end()) s.values_[n] = {it->second, cloud.filename().string()};
        }
    }
    return s;
}

namespace {
std::string envVar(const char* name) {
#if defined(_MSC_VER)
    char* v = nullptr;
    size_t n = 0;
    std::string out;
    if (_dupenv_s(&v, &n, name) == 0 && v) out = v;
    std::free(v);
    return out;
#else
    const char* v = std::getenv(name);
    return v ? v : "";
#endif
}
}  // namespace

std::function<std::string(const std::string&)> Secrets::lookup(const std::string& local) const {
    return [this, local](const std::string& name) -> std::string {
        const bool llamacpp = name == "TOY_LLAMACPP_URL", ollama = name == "TOY_OLLAMA_URL";
        if (!llamacpp && !ollama) return get(name);
        if (local == "off") return "";
        if (local != "auto") return llamacpp ? local : get(name);
        if (std::string v = get(name); !v.empty()) return v;
        return llamacpp ? brain::kLlamaCppUrl : brain::kOllamaUrl;
    };
}

std::string Secrets::get(const std::string& name) const {
    if (std::string env = envVar(name.c_str()); !env.empty()) return env;
    auto it = values_.find(name);
    return it == values_.end() ? "" : it->second.text;
}

std::string Secrets::keySource(const std::string& provider) const {
    for (const char* name : keyNames(provider)) {
        if (!envVar(name).empty()) return "environment";
        if (const auto it = values_.find(name); it != values_.end()) return it->second.file;
    }
    return "";
}

}  // namespace toy::sim
