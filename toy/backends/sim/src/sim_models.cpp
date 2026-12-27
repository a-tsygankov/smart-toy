#include "sim_models.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

#include "toy/brain/json.hpp"

namespace toy::sim {

namespace fs = std::filesystem;
namespace json = brain::json;

namespace {

// The chain knows only this name, so its log, its status and a mark's context
// cannot show the address or the key.
constexpr const char* kStandIn = "http://my-server";

void hide(std::string& s, const std::string& what) {
    if (what.empty()) return;
    for (size_t at = 0; (at = s.find(what, at)) != std::string::npos; ++at) s.replace(at, what.size(), "…");
}

class OwnServer : public brain::HttpClient {
public:
    OwnServer(brain::HttpClient& http, ModelChoice c) : http_(http), c_(std::move(c)) {}
    brain::HttpResponse request(const std::string& method, const std::string& url, const Headers& headers,
                                const std::string& body, int timeoutMs) override {
        const std::string standIn = kStandIn;
        if (url.compare(0, standIn.size(), standIn) != 0) return {};
        Headers h = headers;
        if (!c_.key.empty()) h.emplace_back("Authorization", "Bearer " + c_.key);
        brain::HttpResponse r = http_.request(method, c_.base + url.substr(standIn.size()), h, body, timeoutMs);
        // What a server says about a refusal can name the key, its address or
        // where it moved, and would go to the log and into marks.
        if (r.status != 0 && r.status != 200) r.body.clear();
        for (std::string* s : {&r.body, &r.error}) {
            hide(*s, c_.key);
            hide(*s, c_.base);
        }
        return r;
    }

private:
    brain::HttpClient& http_;
    ModelChoice c_;
};

bool printable(const std::string& s) {
    return std::none_of(s.begin(), s.end(), [](unsigned char c) { return c < 32 || c == 127; });
}

bool dropEnd(std::string& s, const std::string& end) {
    if (s.size() < end.size() || s.compare(s.size() - end.size(), end.size(), end) != 0) return false;
    s.resize(s.size() - end.size());
    return true;
}

template <class T>
bool ready(const std::future<T>& f) {
    return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

}  // namespace

bool cleanChoice(ModelChoice& c) {
    if (!printable(c.base) || !printable(c.model) || !printable(c.key) || !printable(c.firstModel)) return false;
    while (dropEnd(c.base, "/")) {}
    dropEnd(c.base, "/v1");
    while (dropEnd(c.base, "/")) {}
    const size_t start = c.base.rfind("http://", 0) == 0 ? 7 : c.base.rfind("https://", 0) == 0 ? 8 : 0;
    if (!start || c.base.size() == start || c.base[start] == '/') return false;
    // No spaces, no name:password@, nothing after the path.
    return c.base.find_first_of(" @?#\\") == std::string::npos;
}

ModelChoice loadChoice(const std::string& path) {
    std::ifstream in(fs::u8path(path), std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    json::Value v;
    if (text.empty() || !json::parse(text, v) || !v.isObject()) return {};
    ModelChoice c;
    c.own = v.getString("use") == "own";
    c.base = v.getString("base");
    c.model = v.getString("model");
    c.key = v.getString("key");
    c.first = v.getString("first");
    c.firstModel = v.getString("firstModel");
    // An address is needed only for an own server.
    if (!cleanChoice(c) && (c.own || !c.base.empty())) return {};
    return c;
}

bool saveChoice(const std::string& path, const ModelChoice& c) {
    const fs::path to = fs::u8path(path), part = fs::u8path(path + ".part");
    std::error_code ec;
    if (to.has_parent_path()) fs::create_directories(to.parent_path(), ec);
    fs::remove(part, ec);
    {
        std::ofstream out(part, std::ios::binary);
        if (!out) return false;
        // Closed to others before the key is in it.
        fs::permissions(part, fs::perms::owner_read | fs::perms::owner_write, ec);
        if (ec) return false;
        out << "{\"use\":" << json::quote(c.own ? "own" : "online") << ",\"base\":" << json::quote(c.base)
            << ",\"model\":" << json::quote(c.model) << ",\"key\":" << json::quote(c.key) << ",\"first\":" << json::quote(c.first)
            << ",\"firstModel\":" << json::quote(c.firstModel) << "}\n";
        out.flush();
        if (!out) return false;
    }
    fs::rename(part, to, ec);
    return !ec;
}

ModelSwitch::ModelSwitch(brain::HttpClient& http, std::vector<brain::ProviderConfig> defaults, brain::LlmChain::Log log,
                         std::string path, OnCall onCall)
    : http_(http), defaults_(std::move(defaults)), log_(std::move(log)), onCall_(std::move(onCall)), path_(std::move(path)) {
    take({});
}

std::string ModelSwitch::choiceJson() const {
    return "{\"use\":" + json::quote(choice_.own ? "own" : "online") + ",\"base\":" + json::quote(choice_.base) +
           ",\"model\":" + json::quote(choice_.model) + ",\"first\":" + json::quote(choice_.first) +
           ",\"firstModel\":" + json::quote(choice_.firstModel) + ",\"hasKey\":" + (choice_.key.empty() ? "false" : "true") + "}";
}

std::string ModelSwitch::defaultsJson() const {
    return default_ ? default_->healthJson() : "{\"state\":\"none\",\"providers\":[]}";
}

brain::LlmChain* ModelSwitch::add(brain::HttpClient& http, std::vector<brain::ProviderConfig> list) {
    chains_.push_back(std::make_unique<brain::LlmChain>(http, std::move(list), log_));
    chains_.back()->setOnCall(onCall_);
    return chains_.back().get();
}

brain::LlmChain* ModelSwitch::defaultsWith(const std::string& first, const std::string& model) {
    if (defaults_.empty()) return nullptr;
    brain::LlmChain*& chain = byFirst_[first + "/" + model];
    if (!chain) {
        auto list = defaults_;
        std::stable_partition(list.begin(), list.end(), [&first](const auto& p) { return p.name == first; });
        if (!model.empty() && list.front().name == first) list.front().model = model;
        chain = add(http_, std::move(list));
    }
    return chain;
}

void ModelSwitch::take(const ModelChoice& c) {
    choice_ = c;
    // One that is no longer set up means the usual order.
    if (std::none_of(defaults_.begin(), defaults_.end(), [&c](const auto& p) { return p.name == c.first; })) choice_.first.clear();
    if (choice_.first.empty()) choice_.firstModel.clear();
    default_ = defaultsWith(choice_.first, choice_.firstModel);
    if (!c.own) {
        now_ = default_;
        return;
    }
    auto list = brain::knownProviders([&c](const std::string& name) -> std::string {
        if (name == "TOY_LLAMACPP_URL") return kStandIn;
        if (name == "TOY_LOCAL_LLM_MODEL") return c.model;
        // Shorter than the core's own patience (CoreConfig::thinkingTimeoutMs).
        if (name == "TOY_LOCAL_LLM_TIMEOUT_MS") return "15000";
        return "";
    });
    for (auto& p : list) p.name = "my server";
    clients_.push_back(std::make_unique<OwnServer>(http_, c));
    now_ = add(*clients_.back(), std::move(list));
}

void ModelSwitch::restore(bool keepDefaults) {
    if (path_.empty()) return;
    ModelChoice c = loadChoice(path_);
    if (keepDefaults) {
        c.own = false;
        c.first.clear();
        c.firstModel.clear();
    }
    take(c);
}

bool ModelSwitch::use(ModelChoice c, std::string& message) {
    // Back to the default models: an address that was never typed is fine.
    if (!cleanChoice(c) && (c.own || !c.base.empty())) {
        message = "That is not a server's address.";
        return false;
    }
    take(c);
    message = c.own ? "The toy now asks your own server." : "The toy now asks the default models" + (choice_.first.empty() ? "." : ", " + choice_.first + (choice_.firstModel.empty() ? "" : "/" + choice_.firstModel) + " first.");
    if (!path_.empty() && !saveChoice(path_, choice_)) message += " It could not be saved for next time.";
    prepare();
    return true;
}

std::string ModelSwitch::keyFor(const std::string& base, const std::string& given, bool keepSaved) const {
    if (!given.empty() || !keepSaved) return given;
    ModelChoice asked;
    asked.base = base;
    return cleanChoice(asked) && asked.base == choice_.base ? choice_.key : "";
}

void ModelSwitch::prepare() {
    if (!now_) return;
    warming_.erase(std::remove_if(warming_.begin(), warming_.end(), [](const auto& f) { return ready(f); }), warming_.end());
    warming_.push_back(std::async(std::launch::async, [chain = now_] { chain->prepare(); }));
}

void ModelSwitch::check() {
    if (!now_ || (checking_.valid() && !ready(checking_))) return;
    checking_ = std::async(std::launch::async, [chain = now_] { chain->check(); });
}

void ModelSwitch::checkDefaults() {
    if (!default_ || (checkingDefaults_.valid() && !ready(checkingDefaults_))) return;
    checkingDefaults_ = std::async(std::launch::async, [chain = default_] { chain->check(); });
}

void ModelSwitch::test(int request, ModelChoice c) {
    if (!cleanChoice(c)) {
        std::promise<brain::HttpResponse> no;
        brain::HttpResponse r;
        r.error = "that is not a server's address";
        no.set_value(r);
        testing_.emplace_back(request, no.get_future());
        return;
    }
    testing_.emplace_back(request, std::async(std::launch::async, [this, c] {
        return OwnServer(http_, c).request("GET", std::string(kStandIn) + "/v1/models", {{"Content-Type", "application/json"}}, "", 10000);
    }));
}

std::vector<ModelSwitch::Tested> ModelSwitch::takeTested() {
    std::vector<Tested> done;
    for (auto it = testing_.begin(); it != testing_.end();) {
        if (!ready(it->second)) {
            ++it;
            continue;
        }
        done.push_back({it->first, it->second.get()});
        it = testing_.erase(it);
    }
    return done;
}

}  // namespace toy::sim
