// Which language model the toy asks, changeable while it runs: the default
// ones (keys, llama-server, Ollama) or a grown-up's own server with the
// OpenAI-style API. Chosen in the page, saved in <storage>/llm.json.
#pragma once

#include <functional>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "toy/brain/llm.hpp"

namespace toy::sim {

struct ModelChoice {
    bool own = false;
    std::string base;   // "http://192.168.1.20:11434", without /v1
    std::string model;  // "": the toy picks one
    std::string key;
    std::string first;  // the default provider to ask first; "": the usual order
    std::string firstModel;  // its model by name; "": the best of its list
};

// Cleans the address (no trailing / or /v1). False when it is not a plain
// http(s) address or a field holds control characters.
bool cleanChoice(ModelChoice& c);
// Anything missing or broken means the default models.
ModelChoice loadChoice(const std::string& path);
// Readable by its owner only: it may hold a key. False when it cannot be written.
bool saveChoice(const std::string& path, const ModelChoice& c);

class ModelSwitch {
public:
    // Told of every request to any of the models, on its thread (LlmChain::setOnCall).
    using OnCall = std::function<void(const brain::LlmCall&, const std::string& system)>;
    // path: "" keeps the choice in memory only.
    ModelSwitch(brain::HttpClient& http, std::vector<brain::ProviderConfig> defaults, brain::LlmChain::Log log,
                std::string path, OnCall onCall = {});

    // Null when the default models are chosen and there are none.
    brain::LlmChain* chain() const { return now_; }
    const ModelChoice& choice() const { return choice_; }
    // {"use":"own|online","base":"…","model":"…","first":"…","firstModel":"…","hasKey":true}: never the key.
    std::string choiceJson() const;
    // LlmChain::healthJson of the default models, whichever ones answer now.
    std::string defaultsJson() const;

    // Reads the saved choice and takes it. keepDefaults: the command line named
    // the models for this run, so only the boxes are filled in.
    void restore(bool keepDefaults = false);
    // Takes the choice from the next turn on and saves it. False with a message
    // when it cannot be used; true with a message when it was only not saved.
    bool use(ModelChoice c, std::string& message);
    // The key to use with this address: the given one, or the saved one when
    // asked for and the address is the one it was saved with.
    std::string keyFor(const std::string& base, const std::string& given, bool keepSaved) const;

    void prepare();  // on a thread: warms the models up
    void check();    // on a thread, one at a time
    void checkDefaults();  // the same for the default models: only their model lists are asked
    // The server's model list, on a thread; poll takes the answers.
    void test(int request, ModelChoice c);
    struct Tested {
        int request = 0;
        brain::HttpResponse answer;
    };
    std::vector<Tested> takeTested();

private:
    void take(const ModelChoice& c);
    brain::LlmChain* add(brain::HttpClient& http, std::vector<brain::ProviderConfig> list);
    // The default models with this one first; null when there are none.
    brain::LlmChain* defaultsWith(const std::string& first, const std::string& model);

    brain::HttpClient& http_;
    std::vector<brain::ProviderConfig> defaults_;
    brain::LlmChain::Log log_;
    OnCall onCall_;
    std::string path_;
    ModelChoice choice_;
    // Every client and chain of this run: a turn may still wait on a replaced one.
    std::vector<std::unique_ptr<brain::HttpClient>> clients_;
    std::vector<std::unique_ptr<brain::LlmChain>> chains_;
    std::map<std::string, brain::LlmChain*> byFirst_;
    brain::LlmChain* default_ = nullptr;
    brain::LlmChain* now_ = nullptr;
    // Last, so that their threads end before what they use.
    std::future<void> checking_, checkingDefaults_;
    std::vector<std::future<void>> warming_;
    std::vector<std::pair<int, std::future<brain::HttpResponse>>> testing_;
};

}  // namespace toy::sim
