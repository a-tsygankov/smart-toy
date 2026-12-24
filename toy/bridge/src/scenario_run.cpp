#include "toy/bridge/scenario_run.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <memory>
#include <optional>

#include "toy/bridge/diagnostics.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/memory.hpp"
#include "toy/brain/moment.hpp"
#include "toy/brain/text.hpp"

namespace toy::bridge {

namespace json = brain::json;
using json::quote;
using json::Value;

namespace {

constexpr size_t kMaxTurns = 60, kMaxStoryTurns = 600;
constexpr size_t kMaxRecord = 1700 * 1024;  // the server takes 1.8 MB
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
                                     "concern", "remembers", "imagines", "knows", "outdates", "asks", "lang", "intent", "activity", "wish", "correct",
                                     "remembersNot", "over", "talk"};

bool isStory(const Value& scenario) {
    const auto& turns = scenario["turns"].items();
    return std::any_of(turns.begin(), turns.end(), [](const Value& t) { return !t.getString("at").empty(); });
}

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
    bool must = false;               // what is added now has to hold for the story to go on
    std::vector<std::string> broken;  // what had to hold and did not
    void add(const std::string& what, bool ok, const std::string& got) {
        put(list, "{\"what\":" + quote(what) + ",\"ok\":" + flag(ok) + (must ? ",\"must\":true" : "") + (ok ? "" : ",\"got\":" + quote(got)) + "}");
        if (must && !ok) broken.push_back(what);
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
    std::string real, imagined, past, over, about;
    auto join = [](std::string& all, const std::string& s) { all += (all.empty() ? "" : "; ") + s; };
    for (const auto& m : p.memories) join(m.past ? past : m.world == brain::World::Real ? real : imagined, m.text);
    for (const auto& m : p.memories)
        if (brain::isOver(m, a.toy.context().today)) join(over, m.text);
    for (const auto& f : p.about) join(about, f.id + ": " + f.text);
    // A fact may be kept as a sentence or in a field: both are remembered.
    holds("remembers", "remembers: ", real + (real.empty() || about.empty() ? "" : "; ") + about);
    holds("imagines", "remembers as imaginary: ", imagined);
    holds("knows", "knows about the child: ", about);
    holds("outdates", "knows it is no longer true: ", past);
    holds("over", "keeps it as something that is over: ", over);
    if (const auto none = strings(expect["remembersNot"]); !none.empty()) {
        const std::string in = brain::matchKey(real + "; " + about);
        out.add("does not remember as real: " + joined(none),
                std::none_of(none.begin(), none.end(), [&](const auto& w) { return in.find(brain::matchKey(w)) != std::string::npos; }), real + "; " + about);
    }
    if (expect["talk"].isBool()) {
        const bool got = !a.toy.context().recent.empty();
        out.add(expect["talk"].boolean() ? "still has the last talk in mind" : "starts a new talk", got == expect["talk"].boolean(), got ? "the last talk" : "nothing of it");
    }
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

// The parts of what the toy knows that time changes, as they are at one moment.
struct Kept {
    std::string game;
    size_t talk = 0, fresh = 0, hard = 0;
    std::vector<std::string> over;
    int age = 0;
};
Kept keptNow(const brain::IntroductionScenario& toy) {
    const brain::DialogueContext c = toy.context();
    Kept k;
    k.game = c.gameKind == "choosing" || c.gameKind == "more" ? "" : c.gameKind;
    k.talk = c.recent.size();
    k.fresh = c.profile.fresh.size();
    k.hard = c.profile.practice.hard.size();
    k.age = c.age;
    for (const auto& m : c.profile.memories)
        if (brain::isOver(m, c.today)) k.over.push_back(m.text);
    return k;
}

// What the time that passed did: the toy's rules, not the story, decided it.
std::string passedJson(const Kept& before, const Kept& after, const brain::IntroductionScenario& toy) {
    std::string o = "\"game\":" + quote(before.game) + ",\"gameKept\":" + flag(!before.game.empty() && before.game == after.game) +
                    ",\"talk\":" + std::to_string(before.talk) + ",\"talkKept\":" + std::to_string(after.talk), over;
    for (const auto& t : after.over)
        if (std::find(before.over.begin(), before.over.end(), t) == before.over.end()) put(over, quote(t));
    o += ",\"over\":[" + over + "]";
    if (before.fresh > after.fresh) o += ",\"linesDropped\":" + std::to_string(before.fresh - after.fresh);
    if (before.hard > after.hard) o += ",\"sumsDropped\":" + std::to_string(before.hard - after.hard);
    if (before.age && before.age != after.age) o += ",\"age\":" + std::to_string(after.age);
    return o + ",\"facts\":" + std::to_string(toy.profile().memories.size() + toy.profile().about.size());
}

// The same story greets and jokes alike with every model, and not alike every day.
uint32_t seedOf(const std::string& id, size_t talk) {
    uint32_t h = 2166136261u;
    for (const char c : id + "#" + std::to_string(talk)) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
    return h ? h : 1;
}

int64_t msSince(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t).count();
}

}  // namespace

const char* toString(OffStory o) { return o == OffStory::Written ? "written" : o == OffStory::Ask ? "ask" : "mark"; }

bool parseOffStory(const std::string& s, OffStory& out) {
    for (const OffStory o : {OffStory::Mark, OffStory::Written, OffStory::Ask})
        if (s == toString(o)) {
            out = o;
            return true;
        }
    return false;
}

bool parseOffChoice(const Value& v, OffChoice& out) {
    const std::string c = v.getString("choice");
    out.text = v.getString("text");
    if (c == "go on") out.what = OffChoice::Do::GoOn;
    else if (c == "written") out.what = OffChoice::Do::Written;
    else if (c == "own" && !brain::words(out.text).empty()) out.what = OffChoice::Do::Own;
    else if (c == "again") out.what = OffChoice::Do::Again;
    else return false;
    return true;
}

std::string scenarioProblem(const Value& s) {
    if (!s.isObject()) return "not a scenario";
    if (s.getString("id").empty()) return "it has no id";
    brain::Lang lang;
    if (!brain::parseLang(s.getString("lang"), lang)) return "its language is not ru or en";
    const auto& turns = s["turns"].items();
    if (turns.empty()) return "it has no lines";
    const size_t most = isStory(s) ? kMaxStoryTurns : kMaxTurns;
    if (turns.size() > most) return "it has more than " + std::to_string(most) + " lines";
    if (isStory(s) && turns[0].getString("at").empty()) return "line 1 has no time, and later ones do";
    std::string clock;
    for (size_t i = 0; i < turns.size(); ++i) {
        const std::string where = "line " + std::to_string(i + 1);
        if (!turns[i]["child"].isString() && !turns[i]["silence"].boolean()) return where + " says nothing";
        if (turns[i].getString("child").size() > 2000) return where + " is too long";
        for (const char* list : {"expect", "must", "hello"})
            for (const auto& [k, v] : turns[i][list].fields())
                if (std::none_of(std::begin(kExpectations), std::end(kExpectations), [&k = k](const char* e) { return k == e; }))
                    return where + " expects something unknown: " + k;
        if (const std::string at = turns[i].getString("at"); !at.empty()) {
            // As long as the clock's own "2026-12-16T07:40", or days would be counted wrong.
            if (brain::addMinutes(at, 0) != at) return where + " has a time that cannot be read: " + at;
            if (!clock.empty() && brain::minutesBetween(clock, at) < 0) return where + " is earlier than the line before it";
            clock = at;
        } else if (!clock.empty()) {
            clock = brain::addMinutes(clock, 1);
        }
        if (const Value& right = turns[i]["right"]; right.isObject() && right.getString("reaction").empty()) return where + " has a right answer that says nothing";
    }
    return "";
}

namespace {

// The toy of a run, new each time. A turn can be taken back: the toy is set to
// where the talk began and hears the same lines with the same understanding.
class RunToy {
public:
    RunToy(brain::Lang lang, bool story, std::string id, std::string now) : now(std::move(now)), lang_(lang), story_(story), id_(std::move(id)) {}

    brain::MemoryProfileStore profile, talk;
    std::string now;  // the toy's local time

    brain::IntroductionScenario& operator*() const { return *toy_; }
    brain::IntroductionScenario* operator->() const { return toy_.get(); }

    // Switched on, with what is in the stores.
    brain::Reply wake() {
        ++talks_;
        done_.clear();
        began_ = now;
        profileThen_ = textOf(profile);
        talkThen_ = textOf(talk);
        return start();
    }
    brain::Reply hear(const std::string& child, bool silence, const std::optional<brain::Understanding>& u) {
        done_.push_back({now, child, silence, u});
        return silence ? toy_->noAnswer() : toy_->answer(child, u ? &*u : nullptr);
    }
    void takeBack() {
        const std::string at = now;
        auto lines = std::move(done_);
        lines.pop_back();
        done_.clear();
        put(profile, profileThen_);
        put(talk, talkThen_);
        now = began_;
        start();
        for (const auto& l : lines) {
            now = l.at;
            hear(l.child, l.silence, l.u);
        }
        now = at;
    }
    size_t talks() const { return talks_; }
    static std::string textOf(brain::MemoryProfileStore& s) {
        std::string t;
        s.load(t);
        return t;
    }

private:
    struct Line {
        std::string at, child;
        bool silence;
        std::optional<brain::Understanding> u;
    };
    static void put(brain::MemoryProfileStore& s, const std::string& t) {
        if (t.empty()) s.clear();
        else s.save(t);
    }
    brain::Reply start() {
        toy_ = std::make_unique<brain::IntroductionScenario>(profile, lang_);
        toy_->setClock([this] { return now; });
        if (story_) {
            toy_->setTalkStore(&talk);
            toy_->setSeed(seedOf(id_, talks_));
        }
        return toy_->start();
    }

    brain::Lang lang_;
    bool story_;
    std::string id_, began_, profileThen_, talkThen_;
    size_t talks_ = 0;
    std::vector<Line> done_;  // of this talk
    std::unique_ptr<brain::IntroductionScenario> toy_;
};

}  // namespace

std::string runScenario(const Value& scenario, const RunSettings& settings, RunHost& host) {
    const std::string startedAt = brain::isoUtcNow();
    const auto t0 = std::chrono::steady_clock::now();
    brain::Lang lang = brain::Lang::Ru;
    brain::parseLang(scenario.getString("lang"), lang);
    const auto& lines = scenario["turns"].items();
    const bool story = isStory(scenario);
    const bool patient = settings.patient || story;
    const std::string now = story ? lines[0].getString("at") : scenario.getString("now", "2026-12-23T10:00");

    // ---- the toy
    RunToy toy(lang, story, scenario.getString("id"), now);
    const brain::ChildProfile known = profileFrom(scenario["profile"], lang, now.substr(0, 10));
    if (scenario["profile"].isObject()) toy.profile.save(known.serialize());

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
            if (patient) p.timeoutMs = 60000;
            use.push_back(std::move(p));
        }
        if (!host.http || use.empty()) stopped = own ? "no model is set up" : settings.llm.provider + " is not set up";
        else {
            const bool local = !own && use.front().local;
            chain = std::make_unique<brain::LlmChain>(*host.http, std::move(use));
            if (patient) chain->setBudgetMs(60000, 60000);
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
    brain::Reply reply = toy.wake();
    const std::string opening = reply.say;
    struct Told {
        std::string turn, calls;  // the members of its JSON object, and its requests apart
        bool good;
    };
    std::vector<Told> turns;
    std::string usedModel;
    int asked = 0, answered = 0, dropped = 0, total = 0, passed = 0, off = 0, mended = 0;
    std::vector<int64_t> times;

    // One question to the model, with the waits a free quota asks for. False: the
    // run cannot go on, and the line was never judged.
    struct Heard {
        std::optional<brain::Understanding> u;
        std::string how, problem;
        int64_t ms = -1, waited = 0;
    };
    const auto ask = [&](const std::string& child, Heard& h) {
        const brain::DialogueContext before = toy->context();
        for (int tries = 0;; ++tries) {
            const auto from = std::chrono::steady_clock::now();
            h.u = chain->understand(before, child);
            h.ms = msSince(from);
            if (h.u || own) break;
            // One model under test: wait for its free quota per minute, and
            // give it every turn whatever happened in the last one.
            const auto health = chain->health().front();
            const bool limited = health.state == "resting" && health.why.find("rate-limited") != std::string::npos;
            if (health.state == "off" || (health.state == "resting" && health.restMs > kLongestWaitMs)) stopped = health.name + " " + health.why;
            if (!limited || !stopped.empty() || tries == 3) break;
            const int wait = static_cast<int>(health.restMs) + 500;
            h.waited += wait;
            if (host.pause && !host.pause(wait)) {
                stopped = "stopped by hand";
                break;
            }
            chain->wake();
        }
        if (!stopped.empty() && !h.u) return false;
        ++asked;
        if (!h.u) h.problem = chain->lastProblem();
        if (!own) chain->wake();
        h.how = h.u ? "answered" : "no answer";
        if (h.u) {
            ++answered;
            times.push_back(h.ms);
            if (h.u->noReaction.rfind("dropped", 0) == 0) ++dropped;
            usedModel = h.u->source.substr(0, h.u->source.rfind(' ', h.u->source.rfind(' ') - 1));
        }
        return true;
    };

    for (const Value& turn : lines) {
        if (!stopped.empty()) break;
        if (host.pause && !host.pause(0)) {
            stopped = "stopped by hand";
            break;
        }
        calls.clear();

        // ---- the clock
        std::string wakes;
        Checks checks;
        if (const std::string at = turn.getString("at"); !at.empty() && !turns.empty()) {
            const bool on = turn["awake"].boolean();  // nobody switched it off
            // Nobody waits while the child is away: spare lines are written now,
            // as the toy does while it is listened to (ADR 0012).
            if (chain && !on && toy->step() == brain::Step::Done)
                if (const auto orders = toy->wantedLines(); !orders.empty()) toy->addLines(chain->write(toy->context(), orders));
            const Kept before = keptNow(*toy);
            const std::string left = toy.now;
            toy.now = at;
            if (!on) reply = toy.wake();
            wakes = ",\"wakes\":{\"away\":" + std::to_string(brain::minutesBetween(left, at)) + ",\"on\":" + flag(on) +
                    ",\"toy\":" + quote(on ? "" : reply.say) + "," + passedJson(before, keptNow(*toy), *toy) + "}";
        } else if (story && !turns.empty()) {
            toy.now = brain::addMinutes(toy.now, 1);
        }
        check(turn["hello"], {*toy, reply, std::nullopt, false}, checks);

        // ---- the line
        const brain::DialogueContext before = toy->context();
        const bool silence = turn["silence"].boolean();
        std::string child = turn.getString("child");
        // The right answer to the toy's riddle, whichever it asked.
        if (const size_t at = child.find("{answer}"); at != std::string::npos)
            child.replace(at, 8, !before.gameAnswer.empty() ? before.gameAnswer : before.lang == brain::Lang::Ru ? "не знаю" : "I don't know");
        const bool nothing = silence || brain::words(child).empty();

        const Checks greeted = checks;
        Heard h;
        int again = 0;
        bool judged = true;
        std::string said, did, whyJson;
        for (;;) {
            h = {};
            h.how = script ? "off" : nothing ? "nothing said" : "not needed";
            if (!nothing && chain && (settings.everyTurn || toy->wantsUnderstanding(child)) && !ask(child, h)) {
                judged = false;
                break;
            }
            reply = toy.hear(child, silence, h.u);
            checks = greeted;
            const After after{*toy, reply, h.u, h.how == "answered" || h.how == "no answer"};
            check(turn["expect"], after, checks);
            checks.must = true;
            check(turn["must"], after, checks);
            checks.must = false;

            // ---- off the story?
            const bool look = host.look && host.look();
            if (checks.broken.empty() && !look) break;
            const Value& right = turn["right"];
            OffChoice choice;
            if (host.onOff && (look || settings.offStory == OffStory::Ask)) {
                whyJson.clear();
                for (const auto& w : checks.broken) put(whyJson, quote(w));
                choice = host.onOff("\"turn\":{\"n\":" + std::to_string(turns.size() + 1) + ",\"at\":" + quote(story ? toy.now : "") +
                                    ",\"child\":" + quote(child) + ",\"toy\":" + quote(reply.say) + "},\"why\":[" + whyJson + "],\"written\":" +
                                    quote(right.getString("reaction")));
            } else if (settings.offStory == OffStory::Written && right.isObject()) {
                choice.what = OffChoice::Do::Written;
            }
            if (choice.what == OffChoice::Do::Stop) stopped = "stopped by hand";
            if (choice.what == OffChoice::Do::Again && !nothing && chain) {
                toy.takeBack();
                ++again;
                continue;
            }
            const bool takes = choice.what == OffChoice::Do::Own || (choice.what == OffChoice::Do::Written && right.isObject());
            if (checks.broken.empty() && !takes) break;  // looked at, and it was fine
            ++off;
            did = "went on";
            if (takes) {
                // The right answer is one a model could have given: it goes
                // through the same checks, and is remembered the same way.
                std::optional<brain::Understanding> u;
                toy.takeBack();
                if (right.isObject()) u = brain::parseUnderstanding(json::write(right), toy->context(), child);
                if (choice.what == OffChoice::Do::Own) {
                    if (!u) u = h.u ? *h.u : brain::Understanding{};
                    if (!right.isObject() && !h.u) u->intent = brain::Intent::Chat;
                    u->reaction = choice.text;
                }
                if (u) u->source = "written";
                said = reply.say;
                reply = toy.hear(child, silence, u);
                did = choice.what == OffChoice::Do::Own ? "own" : "written";
                ++mended;
            }
            break;
        }
        if (!judged) break;
        total += checks.total;
        passed += checks.passed;

        whyJson.clear();
        for (const auto& w : checks.broken) put(whyJson, quote(w));
        const std::string offJson = did.empty() && !again ? "" : ",\"off\":{\"why\":[" + whyJson + "],\"did\":" + quote(did.empty() ? "again" : did) +
                                    ",\"again\":" + std::to_string(again) + ",\"said\":" + quote(said) + "}";
        const auto& u = h.u;
        const brain::DialogueContext after = toy->context();
        std::string o = "\"n\":" + std::to_string(turns.size() + 1) + (story ? ",\"at\":" + quote(toy.now) : "") + wakes + ",\"child\":" + quote(child) + ",\"silence\":" + flag(silence) +
                        ",\"note\":" + quote(turn.getString("note")) + ",\"step\":" + quote(before.step) + ",\"game\":" + quote(before.gameKind) +
                        ",\"question\":" + quote(before.question) + ",\"toy\":" + quote(reply.say) + ",\"source\":" + quote(reply.source) +
                        ",\"asks\":" + flag(reply.expectAnswer) + ",\"sings\":" + flag(!reply.perform.empty()) +
                        ",\"mood\":" + quote(toString(brain::guessMood(reply, u ? &*u : nullptr))) + ",\"concern\":" + flag(reply.concern) +
                        ",\"stepAfter\":" + quote(after.step) + ",\"gameAfter\":" + quote(after.gameKind) + ",\"llm\":" + quote(h.how) +
                        ",\"llmMs\":" + std::to_string(h.ms) + ",\"waitedMs\":" + std::to_string(h.waited) + ",\"llmSource\":" + quote(u ? u->source : "") +
                        ",\"problem\":" + quote(h.problem) + ",\"understood\":" + (u ? understoodJson(*u) : "null") + offJson + ",\"checks\":[" + checks.list + "]";
        turns.push_back({o, calls, checks.passed == checks.total && offJson.empty()});
        if (host.onTurn) host.onTurn("{" + o + ",\"calls\":[" + calls + "]}");
    }

    std::sort(times.begin(), times.end());
    const int64_t median = times.empty() ? -1 : times[(times.size() - 1) / 2], slowest = times.empty() ? -1 : times.back();
    const int64_t days = story ? brain::minutesBetween(now.substr(0, 10) + "T00:00", toy.now.substr(0, 10) + "T00:00") / 1440 + 1 : 0;
    std::string head =
        "{\"id\":" + quote(settings.id) + ",\"at\":" + quote(startedAt) + ",\"batch\":" + quote(settings.batch) + ",\"origin\":" +
        quote(settings.origin) + ",\"build\":" + quote(settings.build) + ",\"scenario\":{\"id\":" + quote(scenario.getString("id")) +
        ",\"title\":" + quote(scenario.getString("title")) + ",\"lang\":" + quote(scenario.getString("lang")) + ",\"version\":" +
        quote(brain::fingerprint(json::write(scenario["turns"]) + json::write(scenario["profile"]) + now)) + "},\"llm\":{\"id\":" +
        quote(settings.llm.id()) + ",\"provider\":" + quote(settings.llm.provider) + ",\"model\":" + quote(settings.llm.model) +
        ",\"used\":" + quote(usedModel) + "},\"everyTurn\":" + flag(settings.everyTurn) + ",\"patient\":" + flag(patient) +
        ",\"attempt\":" + std::to_string(settings.attempt) + ",\"stopped\":" + quote(stopped) + ",\"turns\":" + std::to_string(turns.size()) +
        ",\"checks\":" + std::to_string(total) + ",\"passed\":" + std::to_string(passed) + ",\"asked\":" + std::to_string(asked) +
        ",\"answered\":" + std::to_string(answered) + ",\"dropped\":" + std::to_string(dropped) + ",\"medianMs\":" + std::to_string(median) +
        ",\"slowestMs\":" + std::to_string(slowest) + ",\"promptTokens\":" + std::to_string(promptTokens) + ",\"completionTokens\":" +
        std::to_string(completionTokens) + ",\"ms\":" + std::to_string(msSince(t0));
    if (story || off)
        head += ",\"days\":" + std::to_string(days) + ",\"talks\":" + std::to_string(toy.talks()) + ",\"offStory\":" + quote(toString(settings.offStory)) +
                ",\"off\":" + std::to_string(off) + ",\"mended\":" + std::to_string(mended);

    std::string tail = "\"scenario\":" + json::write(scenario) + ",\"opening\":" + quote(opening);
    std::string end = "],\"prompts\":{" + prompts + "},\"profile\":" + profileJson(toy->profile(), toString(toy->band()));
    if (story)
        end += ",\"state\":{\"at\":" + quote(toy.now) + ",\"profile\":" + quote(RunToy::textOf(toy.profile)) + ",\"talk\":" + quote(RunToy::textOf(toy.talk)) + "}";
    // A long story: requests of lines that went well are left out, the oldest first.
    size_t size = head.size() + tail.size() + end.size();
    for (const auto& t : turns) size += t.turn.size() + t.calls.size() + 16;
    int thinned = 0;
    for (const bool bad : {false, true})
        for (auto& t : turns) {
            if (size <= kMaxRecord) break;
            if (t.calls.empty() || t.good == bad) continue;
            size -= t.calls.size();
            t.calls.clear();
            ++thinned;
        }
    if (thinned) head += ",\"thinned\":" + std::to_string(thinned);
    std::string all;
    for (const auto& t : turns) put(all, "{" + t.turn + ",\"calls\":[" + t.calls + "]}");
    return "{\"format\":1,\"head\":" + head + "}," + tail + ",\"turns\":[" + all + end + "}";
}

}  // namespace toy::bridge
