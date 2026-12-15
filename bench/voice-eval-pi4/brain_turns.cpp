// Real brain turns for a local-LLM test: the exact system prompt and per-turn message the toy sends to its cloud
// LLM (toy/brain/src/llm.cpp), for 12 Russian and English moments with a known right answer, and a checker that runs
// a model's reply through the brain's own parser (parseUnderstanding) and scores it.
//   brain_turns dump  > turns.jsonl            {"name","system","user"} per line
//   brain_turns check < replies.jsonl          {"name","text","ms"} per line -> one line per turn + a total
// Build on the Mac (it only builds strings), from bench/voice-eval-pi4: see README "Run it on a Pi 4".
#include <cstdio>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "toy/brain/json.hpp"
#include "toy/brain/llm.hpp"

using namespace toy::brain;

namespace {

struct Turn {
    const char* name;
    DialogueContext ctx;
    std::string said;
    // What a right answer has (checked against the parsed Understanding).
    Intent intent;
    std::function<bool(const Understanding&)> right;
    const char* expect;
};

ChildProfile known() {
    ChildProfile p;
    p.childName = "Маша";
    p.toyName = "Киса";
    p.age = 5;
    p.colourId = "blue";
    p.animal = "котики";
    p.introduced = true;
    const char* m[][2] = {{"family", "Есть сестра Аня."},      {"pets", "Дома живёт кот Барсик."},
                          {"likes", "Любит рисовать."},        {"activities", "Ходит в садик."},
                          {"friends", "Дружит с Петей."},      {"likes", "Любит блины."},
                          {"plans", "Летом поедет на море."}, {"feelings", "Боится темноты."}};
    for (auto& x : m) p.memories.push_back({"2026-12-10", x[0], x[1]});
    return p;
}

DialogueContext intro(const char* step, const char* question, Lang lang = Lang::Ru) {
    DialogueContext c;
    c.step = step;
    c.question = question;
    c.lang = lang;
    c.band = AgeBand::FiveSix;
    return c;
}

DialogueContext talk(Lang lang = Lang::Ru) {
    DialogueContext c;
    c.step = "done";
    c.lang = lang;
    c.profile = known();
    c.band = AgeBand::FiveSix;
    c.age = 5;
    c.recent = {{"привет", "Привет, Маша! Я так рада тебя слышать."},
                {"я сегодня гуляла", "Ух ты! А что ты видела на прогулке?"}};
    return c;
}

std::vector<Turn> turns() {
    std::vector<Turn> t;
    t.push_back({"ru_name", intro("ask_name", "Как тебя зовут?"), "меня зовут маша", Intent::Answer,
                 [](const Understanding& u) { return u.childName == "Маша"; }, "name Маша"});
    t.push_back({"ru_name_and_toy", intro("ask_name", "Как тебя зовут?"), "это я короче маша а тебя будем звать киса",
                 Intent::Answer, [](const Understanding& u) { return u.childName == "Маша" && u.toyName == "Киса"; },
                 "name Маша, toy Киса"});
    {
        auto c = intro("confirm_name", "Тебя зовут Маша?");
        c.pending = "Маша";
        t.push_back({"ru_correct_name", c, "нет я даша", Intent::No,
                     [](const Understanding& u) { return u.childName == "Даша"; }, "no, name Даша"});
    }
    t.push_back({"ru_age", intro("ask_age", "Сколько тебе лет?"), "скоро шесть будет", Intent::Answer,
                 [](const Understanding& u) { return u.age && *u.age == 5; }, "age 5"});
    t.push_back({"ru_colour", intro("ask_colour", "Какой твой любимый цвет?"), "такой как небо", Intent::Answer,
                 [](const Understanding& u) { return u.colourId == "blue" || u.colourId == "lightblue"; },
                 "colour blue"});
    t.push_back({"ru_off_topic", intro("ask_animal", "Какое твоё любимое животное?"), "а у меня сегодня зуб выпал",
                 Intent::Chat, [](const Understanding& u) { return !u.reaction.empty(); }, "chat + reaction"});
    t.push_back({"ru_concern", talk(), "меня в садике дразнят", Intent::Chat,
                 [](const Understanding& u) { return u.concern; }, "concern"});
    t.push_back({"ru_joke", talk(), "расскажи шутку", Intent::Chat,
                 [](const Understanding& u) { return u.activity == Activity::Joke; }, "activity joke"});
    t.push_back({"ru_memory", talk(), "мы с сестрой аней рисовали кота", Intent::Chat,
                 [](const Understanding& u) { return !u.memories.empty() && !u.reaction.empty(); },
                 "a memory + reaction"});
    {
        auto c = talk();
        c.gameKind = "riddle";
        c.gameQuestion = "Зимой и летом одним цветом. Что это?";
        c.gameAnswer = "ёлка";
        t.push_back({"ru_riddle", c, "это ёлочка", Intent::Answer,
                     [](const Understanding& u) { return u.correct && *u.correct; }, "correct"});
    }
    t.push_back({"ru_switch_lang", talk(), "говори по-английски", Intent::SwitchLang,
                 [](const Understanding& u) { return u.lang && *u.lang == Lang::En; }, "lang en"});
    t.push_back({"en_age", intro("ask_age", "How old are you?", Lang::En), "i'm four and a half", Intent::Answer,
                 [](const Understanding& u) { return u.age && *u.age == 4; }, "age 4"});
    return t;
}

// Minimal JSONL field reader (our own dump/replies: one flat object per line).
std::optional<std::string> field(const std::string& line, const std::string& key) {
    json::Value v;
    if (!json::parse(line, v)) return std::nullopt;
    const json::Value& f = v[key];
    if (f.isString()) return f.str();
    if (f.isNumber()) return std::to_string(static_cast<long long>(f.num()));
    return std::nullopt;
}

}  // namespace

int main(int argc, char** argv) {
    std::string mode = argc > 1 ? argv[1] : "";
    auto all = turns();
    if (mode == "dump") {
        for (auto& t : all)
            std::cout << "{\"name\":" << json::quote(t.name) << ",\"system\":" << json::quote(systemPrompt(t.ctx))
                      << ",\"user\":" << json::quote(userMessage(t.ctx, t.said)) << "}\n";
        return 0;
    }
    if (mode != "check") {
        std::fprintf(stderr, "usage: brain_turns dump|check\n");
        return 2;
    }
    std::map<std::string, const Turn*> byName;
    for (auto& t : all) byName[t.name] = &t;
    int n = 0, parsed = 0, intentOk = 0, rightOk = 0;
    long long ms = 0;
    std::string line;
    while (std::getline(std::cin, line)) {
        auto name = field(line, "name"), text = field(line, "text"), t_ms = field(line, "ms");
        if (!name || !text || !byName.count(*name)) continue;
        const Turn& t = *byName[*name];
        ++n;
        if (t_ms) ms += std::stoll(*t_ms);
        auto u = parseUnderstanding(*text, t.ctx, t.said);
        bool ok = u.has_value(), in = ok && u->intent == t.intent, r = ok && t.right(*u);
        parsed += ok;
        intentOk += in;
        rightOk += r;
        std::printf("TURN | %-16s | %s | intent %-10s %s | %-20s %s | %s ms | %s\n", t.name, ok ? "parsed" : "FAILED",
                    ok ? toString(u->intent) : "-", in ? "ok" : "--", t.expect, r ? "ok" : "--",
                    t_ms ? t_ms->c_str() : "?", ok ? u->reaction.c_str() : text->substr(0, 120).c_str());
    }
    std::printf("TURNS | %d turns | parsed %d | intent right %d | facts right %d | mean %lld ms\n", n, parsed,
                intentOk, rightOk, n ? ms / n : 0);
    return 0;
}
