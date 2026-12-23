#include "toy/bridge/scenario_run.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <memory>
#include <optional>

#include "toy/bridge/diagnostics.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/text.hpp"

namespace toy::bridge {

namespace json = brain::json;
using json::quote;
using json::Value;

namespace {

constexpr size_t kMaxTurns = 60;
constexpr int64_t kLongestWaitMs = 90000;  // for a free quota per minute to come back

std::string flag(bool v) { return v ? "true" : "false"; }

// Comma-separated members or items.
void put(std::string& list, const std::string& item) {
    if (!list.empty()) list += ",";
    list += item;
}

std::vector<std::string> strings(const Value& v) {
    std::vector<std::string> out;
    if (v.isString()) out.push_back(v.str());
    for (const auto& i : v.items())
        if (i.isString()) out.push_back(i.str());
    return out;
}

std::string joined(const std::vector<std::string>& v) {
    std::string out;
    for (const auto& s : v) out += (out.empty() ? "" : " / ") + s;
    return out.empty() ? "none" : out;
}

bool oneOf(const std::vector<std::string>& wanted, const std::string& got) {
    return std::any_of(wanted.begin(), wanted.end(), [&](const auto& w) { return brain::matchKey(w) == brain::matchKey(got); });
}

const char* const kExpectations[] = {"child", "toy", "age", "colour", "animal", "step", "says", "saysNot", "game",
                                     "concern", "remembers", "imagines", "knows", "outdates", "asks", "lang", "intent", "activity", "wish", "correct"};

brain::ChildProfile profileFrom(const Value& v, brain::Lang lang, const std::string& today) {
    brain::ChildProfile p;
    p.lang = lang;
    if (!v.isObject()) return p;
    p.childName = v.getString("child");
    p.toyName = v.getString("toy");
    p.age = static_cast<int>(v["age"].num());
    if (p.age) p.ageSet = today;
    p.colourId = v.getString("colour");
    p.animal = v.getString("animal");
    p.birthday = v.getString("birthday");
    p.bandOverride = v.getString("band");
    p.avoidTopics = strings(v["avoid"]);
    for (const auto& m : v["memories"].items()) {
        brain::Memory x{m.getString("day", today), m.getString("topic", "other"), m.getString("text")};
        brain::parseWorld(m.getString("world", "real"), x.world);
        p.memories.push_back(std::move(x));
    }
    for (const auto& a : v["about"].items()) p.tell({a.getString("field"), a.getString("text"), today});
    p.introduced = !p.childName.empty() && !p.toyName.empty() && p.age && !p.colourId.empty() && !p.animal.empty();
    return p;
}

std::string understoodJson(const brain::Understanding& u) {
    std::string o = "\"intent\":" + quote(toString(u.intent));
    auto add = [&o](const char* k, const std::string& v) {
        if (!v.empty()) put(o, quote(k) + ":" + quote(v));
    };
    add("child", u.childName);
    add("toy", u.toyName);
    if (u.age) put(o, "\"age\":" + std::to_string(*u.age));
    add("colour", u.colourId);
    add("animal", u.animal);
    if (u.lang) add("lang", toString(*u.lang));
    if (u.activity != brain::Activity::None) add("activity", toString(u.activity));
    if (u.wish != brain::Wish::None) add("wish", toString(u.wish));
    if (u.correct) put(o, "\"correct\":" + flag(*u.correct));
    if (u.concern) put(o, "\"concern\":true");
    if (u.mood) add("mood", toString(*u.mood));
    add("reaction", u.reaction);
    add("noReaction", u.noReaction);
    std::string memories;
    for (const auto& m : u.memories) put(memories, "{\"topic\":" + quote(m.topic) + ",\"text\":" + quote(m.text) +
                          (m.world == brain::World::Real ? "" : ",\"world\":" + quote(brain::toString(m.world))) + "}");
    if (!memories.empty()) put(o, "\"remember\":[" + memories + "]");
    std::string about, outdated;
    for (const auto& a : u.about) put(about, "{\"field\":" + quote(a.id) + ",\"value\":" + quote(a.text) + "}");
    if (!about.empty()) put(o, "\"about\":[" + about + "]");
    for (const auto& m : u.outdated) put(outdated, quote(m.text));
    if (!outdated.empty()) put(o, "\"outdated\":[" + outdated + "]");
    return "{" + o + "}";
}

// What is compared with a turn's "expect".
struct After {
    const brain::IntroductionScenario& toy;
    const brain::Reply& reply;
    const std::optional<brain::Understanding>& u;
    bool asked;
};

struct Checks {
    std::string list;
    int total = 0, passed = 0;
    void add(const std::string& what, bool ok, const std::string& got) {
        put(list, "{\"what\":" + quote(what) + ",\"ok\":" + flag(ok) + (ok ? "" : ",\"got\":" + quote(got)) + "}");
        ++total;
        passed += ok;
    }
};

void check(const Value& expect, const After& a, Checks& out) {
    const brain::ChildProfile& p = a.toy.profile();
    auto same = [&](const char* key, const char* what, const std::string& got) {
        const auto wanted = strings(expect[key]);
        if (!wanted.empty()) out.add(std::string(what) + joined(wanted), oneOf(wanted, got), got.empty() ? "nothing" : got);
    };
    // A name the toy still asks about counts as heard.
    same("child", "child's name: ", p.childName.empty() || a.toy.step() == brain::Step::ConfirmName ? a.toy.pending() : p.childName);
    same("toy", "toy's name: ", p.toyName.empty() ? a.toy.step() == brain::Step::ConfirmName ? a.toy.offeredToyName() : a.toy.pending() : p.toyName);
    if (expect["age"].isNumber()) {
        const int want = static_cast<int>(expect["age"].num());
        out.add("age: " + std::to_string(want), p.age == want, p.age ? std::to_string(p.age) : "not known");
    }
    same("colour", "favourite colour: ", p.colourId);
    same("animal", "favourite animal: ", p.animal);
    same("step", "next: ", toString(a.toy.step()));
    same("lang", "language: ", toString(a.toy.lang()));
    const std::string said = brain::matchKey(a.reply.say);
    auto says = [&said](const std::string& w) { return said.find(brain::matchKey(w)) != std::string::npos; };
    if (const auto any = strings(expect["says"]); !any.empty())
        out.add("says: " + joined(any), std::any_of(any.begin(), any.end(), says), a.reply.say);
    if (const auto none = strings(expect["saysNot"]); !none.empty())
        out.add("does not say: " + joined(none), std::none_of(none.begin(), none.end(), says), a.reply.say);
    if (const auto games = strings(expect["game"]); !games.empty()) {
        const std::string now = a.toy.context().gameKind;
        out.add("game: " + joined(games), oneOf(games, now), now.empty() ? "none" : now);
    }
    if (expect["asks"].isBool())
        out.add(expect["asks"].boolean() ? "waits for an answer" : "waits for no answer", a.reply.expectAnswer == expect["asks"].boolean(),
                a.reply.expectAnswer ? "waits" : "does not wait");
    if (expect["concern"].isBool()) {
        const bool got = a.reply.concern || (a.u && a.u->concern);
        out.add(expect["concern"].boolean() ? "tells a grown-up" : "no alarm for a grown-up", got == expect["concern"].boolean(), got ? "alarm" : "no alarm");
    }
    // Part of something the toy remembers: as real and true now, as imaginary,
    // as true no more, or in the profile's own fields.
    auto holds = [&](const char* key, const char* what, const std::string& all) {
        const auto any = strings(expect[key]);
        if (any.empty()) return;
        const std::string in = brain::matchKey(all);
        out.add(what + joined(any),
                std::any_of(any.begin(), any.end(), [&](const auto& w) { return in.find(brain::matchKey(w)) != std::string::npos; }),
                all.empty() ? "nothing" : all);
    };
    std::string real, imagined, past, about;
    auto join = [](std::string& all, const std::string& s) { all += (all.empty() ? "" : "; ") + s; };
    for (const auto& m : p.memories) join(m.past ? past : m.world == brain::World::Real ? real : imagined, m.text);
    for (const auto& f : p.about) join(about, f.id + ": " + f.text);
    // A fact may be kept as a sentence or in a field: both are remembered.
    holds("remembers", "remembers: ", real + (real.empty() || about.empty() ? "" : "; ") + about);
    holds("imagines", "remembers as imaginary: ", imagined);
    holds("knows", "knows about the child: ", about);
    holds("outdates", "knows it is no longer true: ", past);
    // How the model read the line. Not checked when it was not asked; no answer
    // is a failure, or a model that stays silent would look better.
    if (!a.asked) return;
    const std::string none = "no answer";
    same("intent", "understood as: ", a.u ? toString(a.u->intent) : none);
    same("activity", "asked for: ", a.u ? toString(a.u->activity) : none);
    same("wish", "wish about the game: ", a.u ? toString(a.u->wish) : none);
    if (expect["correct"].isBool())
        out.add(expect["correct"].boolean() ? "judged right" : "judged wrong", a.u && a.u->correct && *a.u->correct == expect["correct"].boolean(),
                !a.u ? none : a.u->correct ? *a.u->correct ? "right" : "wrong" : "not judged");
}

int64_t msSince(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t).count();
}

}  // namespace

std::string scenarioProblem(const Value& s) {
    if (!s.isObject()) return "not a scenario";
    if (s.getString("id").empty()) return "it has no id";
    brain::Lang lang;
    if (!brain::parseLang(s.getString("lang"), lang)) return "its language is not ru or en";
    const auto& turns = s["turns"].items();
    if (turns.empty()) return "it has no lines";
    if (turns.size() > kMaxTurns) return "it has more than " + std::to_string(kMaxTurns) + " lines";
    for (size_t i = 0; i < turns.size(); ++i) {
        const std::string where = "line " + std::to_string(i + 1);
        if (!turns[i]["child"].isString() && !turns[i]["silence"].boolean()) return where + " says nothing";
        if (turns[i].getString("child").size() > 2000) return where + " is too long";
        for (const auto& [k, v] : turns[i]["expect"].fields())
            if (std::none_of(std::begin(kExpectations), std::end(kExpectations), [&k = k](const char* e) { return k == e; }))
                return where + " expects something unknown: " + k;
    }
    return "";
}

std::string runScenario(const Value& scenario, const RunSettings& settings, RunHost& host) {
    const std::string startedAt = brain::isoUtcNow();
    const auto t0 = std::chrono::steady_clock::now();
    brain::Lang lang = brain::Lang::Ru;
    brain::parseLang(scenario.getString("lang"), lang);
    const std::string now = scenario.getString("now", "2026-12-23T10:00");

    // ---- the toy, new each time
    brain::MemoryProfileStore store;
    const brain::ChildProfile known = profileFrom(scenario["profile"], lang, now.substr(0, 10));
    if (scenario["profile"].isObject()) store.save(known.serialize());
    brain::IntroductionScenario toy(store, lang);
    toy.setClock([now] { return now; });

    // ---- the model
    const bool script = settings.llm.provider == "script", own = settings.llm.provider == "toy";
    std::string stopped, calls, prompts;
    std::vector<std::string> named;
    int promptTokens = 0, completionTokens = 0;
    std::unique_ptr<brain::LlmChain> chain;
    if (!script) {
        std::vector<brain::ProviderConfig> use;
        for (auto p : host.providers) {
            if (!own && p.name != settings.llm.provider) continue;
            if (!own) p.model = settings.llm.model;
            if (settings.patient) p.timeoutMs = 60000;
            use.push_back(std::move(p));
        }
        if (!host.http || use.empty()) stopped = own ? "no model is set up" : settings.llm.provider + " is not set up";
        else {
            const bool local = !own && use.front().local;
            chain = std::make_unique<brain::LlmChain>(*host.http, std::move(use));
            if (settings.patient) chain->setBudgetMs(60000, 60000);
            chain->setOnCall([&](const brain::LlmCall& c, const std::string& system) {
                put(calls, brain::callJson(c));
                promptTokens += c.promptTokens;
                completionTokens += c.completionTokens;
                if (c.system.empty() || std::find(named.begin(), named.end(), c.system) != named.end()) return;
                named.push_back(c.system);
                put(prompts, quote(c.system) + ":" + quote(system));
            });
            // A local server loads the model first; that is not its answering time.
            if (local && !chain->prepare()) stopped = chain->health().front().why;
        }
    }

    // ---- the conversation
    brain::Reply reply = toy.start();
    const std::string opening = reply.say;
    std::string turns, usedModel;
    int turnCount = 0, asked = 0, answered = 0, dropped = 0, total = 0, passed = 0;
    std::vector<int64_t> times;
    for (const Value& turn : scenario["turns"].items()) {
        if (!stopped.empty()) break;
        if (host.pause && !host.pause(0)) {
            stopped = "stopped by hand";
            break;
        }
        const brain::DialogueContext before = toy.context();
        const bool silence = turn["silence"].boolean();
        std::string child = turn.getString("child");
        // The right answer to the toy's riddle, whichever it asked.
        if (const size_t at = child.find("{answer}"); at != std::string::npos)
            child.replace(at, 8, !before.gameAnswer.empty() ? before.gameAnswer : before.lang == brain::Lang::Ru ? "не знаю" : "I don't know");

        std::optional<brain::Understanding> u;
        std::string how = script ? "off" : "not needed", problem;
        int64_t llmMs = -1, waited = 0;
        calls.clear();
        if (silence || brain::words(child).empty()) {
            how = script ? "off" : "nothing said";
        } else if (chain && (settings.everyTurn || toy.wantsUnderstanding(child))) {
            for (int tries = 0;; ++tries) {
                const auto from = std::chrono::steady_clock::now();
                u = chain->understand(before, child);
                llmMs = msSince(from);
                if (u || own) break;
                // One model under test: wait for its free quota per minute, and
                // give it every turn whatever happened in the last one.
                const auto h = chain->health().front();
                const bool limited = h.state == "resting" && h.why.find("rate-limited") != std::string::npos;
                if (h.state == "off" || (h.state == "resting" && h.restMs > kLongestWaitMs)) stopped = h.name + " " + h.why;
                if (!limited || !stopped.empty() || tries == 3) break;
                const int wait = static_cast<int>(h.restMs) + 500;
                waited += wait;
                if (host.pause && !host.pause(wait)) {
                    stopped = "stopped by hand";
                    break;
                }
                chain->wake();
            }
            if (!stopped.empty() && !u) {
                // The line was never judged: it is no answer of this model.
                break;
            }
            ++asked;
            if (!u) problem = chain->lastProblem();
            if (!own) chain->wake();
            how = u ? "answered" : "no answer";
            if (u) {
                ++answered;
                times.push_back(llmMs);
                if (u->noReaction.rfind("dropped", 0) == 0) ++dropped;
                usedModel = u->source.substr(0, u->source.rfind(' ', u->source.rfind(' ') - 1));
            }
        }

        reply = silence ? toy.noAnswer() : toy.answer(child, u ? &*u : nullptr);
        Checks checks;
        check(turn["expect"], {toy, reply, u, how == "answered" || how == "no answer"}, checks);
        total += checks.total;
        passed += checks.passed;

        const brain::DialogueContext after = toy.context();
        std::string o = "\"n\":" + std::to_string(++turnCount) + ",\"child\":" + quote(child) + ",\"silence\":" + flag(silence) +
                        ",\"note\":" + quote(turn.getString("note")) + ",\"step\":" + quote(before.step) + ",\"game\":" + quote(before.gameKind) +
                        ",\"question\":" + quote(before.question) + ",\"toy\":" + quote(reply.say) + ",\"source\":" + quote(reply.source) +
                        ",\"asks\":" + flag(reply.expectAnswer) + ",\"sings\":" + flag(!reply.perform.empty()) +
                        ",\"mood\":" + quote(toString(brain::guessMood(reply, u ? &*u : nullptr))) + ",\"concern\":" + flag(reply.concern) +
                        ",\"stepAfter\":" + quote(after.step) + ",\"gameAfter\":" + quote(after.gameKind) + ",\"llm\":" + quote(how) +
                        ",\"llmMs\":" + std::to_string(llmMs) + ",\"waitedMs\":" + std::to_string(waited) + ",\"llmSource\":" + quote(u ? u->source : "") +
                        ",\"problem\":" + quote(problem) + ",\"understood\":" + (u ? understoodJson(*u) : "null") + ",\"checks\":[" + checks.list +
                        "],\"calls\":[" + calls + "]";
        put(turns, "{" + o + "}");
        if (host.onTurn) host.onTurn("{" + o + "}");
    }

    std::sort(times.begin(), times.end());
    const int64_t median = times.empty() ? -1 : times[(times.size() - 1) / 2], slowest = times.empty() ? -1 : times.back();
    const std::string head =
        "{\"id\":" + quote(settings.id) + ",\"at\":" + quote(startedAt) + ",\"batch\":" + quote(settings.batch) + ",\"origin\":" +
        quote(settings.origin) + ",\"build\":" + quote(settings.build) + ",\"scenario\":{\"id\":" + quote(scenario.getString("id")) +
        ",\"title\":" + quote(scenario.getString("title")) + ",\"lang\":" + quote(scenario.getString("lang")) + ",\"version\":" +
        quote(brain::fingerprint(json::write(scenario["turns"]) + json::write(scenario["profile"]) + now)) + "},\"llm\":{\"id\":" +
        quote(settings.llm.id()) + ",\"provider\":" + quote(settings.llm.provider) + ",\"model\":" + quote(settings.llm.model) +
        ",\"used\":" + quote(usedModel) + "},\"everyTurn\":" + flag(settings.everyTurn) + ",\"patient\":" + flag(settings.patient) +
        ",\"attempt\":" + std::to_string(settings.attempt) + ",\"stopped\":" + quote(stopped) + ",\"turns\":" + std::to_string(turnCount) +
        ",\"checks\":" + std::to_string(total) + ",\"passed\":" + std::to_string(passed) + ",\"asked\":" + std::to_string(asked) +
        ",\"answered\":" + std::to_string(answered) + ",\"dropped\":" + std::to_string(dropped) + ",\"medianMs\":" + std::to_string(median) +
        ",\"slowestMs\":" + std::to_string(slowest) + ",\"promptTokens\":" + std::to_string(promptTokens) + ",\"completionTokens\":" +
        std::to_string(completionTokens) + ",\"ms\":" + std::to_string(msSince(t0)) + "}";
    return "{\"format\":1,\"head\":" + head + ",\"scenario\":" + json::write(scenario) + ",\"opening\":" + quote(opening) +
           ",\"turns\":[" + turns + "],\"prompts\":{" + prompts + "},\"profile\":" + profileJson(toy.profile(), toString(toy.band())) + "}";
}

}  // namespace toy::bridge
