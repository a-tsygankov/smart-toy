// How well the toy finds the right memory (ADR 0017): the memory before it
// (at most 60 facts, the newest 20 sent) against the one now, on a made-up
// year of a made-up child. No model is asked: this measures only whether the
// fact a question is about gets into what a model would read.
//
//   toy_memory_bench            print the tables
//   toy_memory_bench --dump     the facts and what was found, for bench/memory
//   toy_memory_bench --check    also fail when it got worse than the limits below
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "toy/brain/llm.hpp"
#include "toy/brain/memory.hpp"

using namespace toy;
using brain::ChildProfile;
using brain::Memory;
using brain::World;

namespace {

enum class Kind { SameRu, SameEn, Across, Word };
struct Case {
    Kind kind;           // Word: asked with another word for it (пёсик / собака)
    const char* topic;
    const char* fact;
    const char* asked;
};
// Facts and what a child might say months later. Written before the search
// was run on them.
const std::vector<Case>& cases() {
    static const std::vector<Case> k = {
        {Kind::SameRu, "pets", "Есть игрушечный динозавр Боб.", "а помнишь моего динозавра?"},
        {Kind::SameRu, "pets", "Собаку зовут Рекс, она рыжая.", "как зовут мою собаку?"},
        {Kind::SameRu, "family", "Бабушка Нина печёт пироги с вишней.", "мы завтра едем к бабушке Нине"},
        {Kind::SameRu, "friends", "Подружка Лиза живёт в соседнем подъезде.", "я сегодня играла с Лизой"},
        {Kind::SameRu, "activities", "Ходит на гимнастику по средам.", "мне надо на гимнастику"},
        {Kind::SameRu, "likes", "Любит собирать ракушки.", "смотри какая ракушка"},
        {Kind::SameRu, "family", "Папа чинит самолёты.", "папа на работе, там самолёты"},
        {Kind::SameRu, "plans", "Хочет построить домик на дереве.", "а домик на дереве мы построим?"},
        {Kind::SameRu, "feelings", "Боится грозы.", "там гроза на улице"},
        {Kind::SameRu, "other", "Потерялась красная варежка.", "мама нашла мою варежку!"},
        {Kind::SameRu, "pets", "У соседей живёт черепаха Тортилла.", "я кормила черепаху"},
        {Kind::SameRu, "activities", "Учится кататься на коньках.", "я упала на коньках"},
        {Kind::SameEn, "pets", "Has a hamster called Biscuit.", "what's my hamster called?"},
        {Kind::SameEn, "family", "Uncle Tom drives a fire engine.", "I saw a fire engine today"},
        {Kind::SameEn, "likes", "Likes jumping in puddles.", "there are puddles outside"},
        {Kind::SameEn, "friends", "Best friend Mia moved to Canada.", "I miss Mia"},
        {Kind::SameEn, "activities", "Goes to swimming lessons on Mondays.", "I went swimming"},
        {Kind::SameEn, "plans", "Wants a treehouse for the summer.", "can we have a treehouse?"},
        {Kind::SameEn, "other", "Lost a tooth and hid it under the pillow.", "my tooth is wobbly"},
        {Kind::SameEn, "dislikes", "Does not like broccoli.", "we have broccoli for lunch"},
        {Kind::SameEn, "family", "Little sister Emma is learning to walk.", "Emma took my crayons"},
        {Kind::SameEn, "likes", "Loves pancakes with honey.", "dad is making pancakes"},
        {Kind::Across, "pets", "Есть кролик Пушок.", "I want to feed my rabbit"},
        {Kind::Across, "family", "Старший брат Петя играет в футбол.", "my brother scored a goal"},
        {Kind::Across, "friends", "Дружит с Максом из садика.", "Max is coming over"},
        {Kind::Across, "likes", "Любит рисовать космические ракеты.", "I drew a rocket"},
        {Kind::Across, "pets", "Has a parrot called Kiki.", "мой попугай умеет говорить"},
        {Kind::Across, "family", "Granny Rosa lives by the sea.", "бабушка приехала"},
        {Kind::Across, "friends", "Plays with Oscar after school.", "Оскар подарил мне машинку"},
        {Kind::Across, "activities", "Rides a red bike in the park.", "я катался на велосипеде"},
        {Kind::Across, "plans", "Поедет летом на море.", "are we going to the beach?"},
        {Kind::Across, "other", "Got a kite for the holiday.", "мой воздушный змей улетел"},
        {Kind::Word, "pets", "Есть щенок Бублик.", "мой пёсик опять грызёт тапки"},
        {Kind::Word, "pets", "Живёт кошка Маркиза.", "а котик спит на диване"},
        {Kind::Word, "family", "Дедушка Коля ловит рыбу.", "дедуля взял меня на рыбалку"},
        {Kind::Word, "likes", "Любит мороженое с клубникой.", "купи мне пломбир"},
        {Kind::Word, "activities", "Ходит в бассейн с мамой.", "я сегодня плавала"},
        {Kind::Word, "pets", "Has a puppy called Waffle.", "my dog ate my sock"},
        {Kind::Word, "family", "Mum is a doctor.", "mummy went to the hospital to work"},
        {Kind::Word, "plans", "Going to the zoo on Saturday.", "will I see lions?"},
    };
    return k;
}

// Everyday facts around them, all different, with words the questions use too.
std::string everyday(size_t i, std::string& topic) {
    static const char* const who[] = {"мамой", "папой", "бабушкой", "братом", "няней", "Катей", "Димой", "Соней"};
    static const char* const did[] = {"Ходил в магазин с",  "Пекли печенье с",    "Гуляли в парке с", "Смотрели мультик с",
                                      "Строили башню с",     "Читали книжку с",    "Ездил на автобусе с", "Кормили уток с"};
    static const char* const like[] = {"blue trucks", "tall towers", "warm bread", "loud drums", "red boots", "soft blankets",
                                       "long walks", "funny hats", "big trees", "apple juice", "snowy days", "paper boats"};
    static const char* const when[] = {"in the morning", "after lunch", "at the park", "at home", "on rainy days", "with friends",
                                       "before bed"};
    if (i % 2) {
        topic = "activities";
        return std::string(did[(i / 2) % 8]) + " " + who[(i / 16) % 8] + (i / 128 ? " ещё раз, номер " + std::to_string(i / 128) : "") + ".";
    }
    topic = "likes";
    return std::string("Likes ") + like[(i / 2) % 12] + " " + when[(i / 24) % 7] + (i / 168 ? " number " + std::to_string(i / 168) : "") + ".";
}

std::string dayOf(size_t i, size_t n) {
    const size_t d = i * 360 / (n ? n : 1);
    char b[16];
    std::snprintf(b, sizeof b, "2026-%02d-%02d", static_cast<int>(d / 30 % 12) + 1, static_cast<int>(d % 30) + 1);
    return b;
}

// The memory before: 60 facts, then the oldest is deleted; the newest 20 sent.
struct Before {
    std::vector<Memory> all;
    void remember(const Memory& m) {
        if (all.size() >= 60) all.erase(all.begin());
        all.push_back(m);
    }
    std::vector<Memory> shown() const { return {all.size() > 20 ? all.end() - 20 : all.begin(), all.end()}; }
};

bool holds(const std::vector<Memory>& v, const std::string& text) {
    for (const auto& m : v)
        if (m.text == text) return true;
    return false;
}

struct Score {
    int hit = 0, of = 0;
    double part() const { return of ? static_cast<double>(hit) / of : 0; }
};

struct Result {
    Score before, all60, now, top5, byKind[4];
    double msTypical = 0, msSlowest = 0;
    size_t chars = 0, charsBefore = 0;
    std::vector<std::string> missed;
};

// A year of facts; the asked-about ones are spread evenly over it.
std::vector<Memory> history(size_t size) {
    const auto& cs = cases();
    std::vector<Memory> list;
    for (size_t i = 0, c = 0, e = 0; i < size; ++i) {
        if (c < cs.size() && i * cs.size() >= c * size) {
            list.push_back({dayOf(i, size), cs[c].topic, cs[c].fact});
            ++c;
        } else {
            std::string topic;
            const std::string text = everyday(e++, topic);
            list.push_back({dayOf(i, size), topic, text});
        }
    }
    return list;
}

// The facts, and for each question what the search found, best first, for
// comparing it with other ways of searching (bench/memory).
void dump() {
    ChildProfile p;
    for (const auto& m : history(ChildProfile::kMaxMemories)) p.remember(m);
    for (const auto& m : p.memories) std::printf("fact\t%s\n", m.text.c_str());
    for (const Case& c : cases()) {
        brain::RecallQuery q;
        q.said = c.asked;
        std::printf("question\t%d\t%s\t%s", static_cast<int>(c.kind), c.asked, c.fact);
        for (const size_t i : brain::relevantMemories(p, q, brain::kMemoriesShown, true)) std::printf("\t%zu", i);
        std::printf("\n");
    }
}

Result run(size_t size) {
    const auto& cs = cases();
    Before before;
    ChildProfile now;
    const std::vector<Memory> list = history(size);
    for (const auto& m : list) {
        before.remember(m);
        now.remember(m);
    }
    Result r;
    std::vector<double> ms;
    for (const Case& c : cs) {
        brain::RecallQuery q;
        q.said = c.asked;
        const auto t0 = std::chrono::steady_clock::now();
        const auto found = brain::relevantMemories(now, q);
        ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        std::vector<Memory> shown;
        for (const size_t i : found) shown.push_back(now.memories[i]);
        const bool hit = holds(shown, c.fact);
        if (!hit) r.missed.push_back(std::string(c.asked) + " -> " + c.fact);
        if (shown.size() > 5) shown.resize(5);
        auto add = [](Score& s, bool ok) {
            ++s.of;
            s.hit += ok;
        };
        add(r.before, holds(before.shown(), c.fact));
        add(r.all60, holds(before.all, c.fact));
        add(r.now, hit);
        add(r.top5, holds(shown, c.fact));
        add(r.byKind[static_cast<size_t>(c.kind)], hit);
        for (const size_t i : found) r.chars += brain::toU32(brain::describeMemory(now.memories[i])).size();
        for (const Memory& m : before.shown()) r.charsBefore += brain::toU32(m.topic + ": " + m.text).size();
    }
    std::sort(ms.begin(), ms.end());
    r.msTypical = ms[ms.size() / 2];
    r.msSlowest = ms.back();
    r.chars /= cs.size();
    r.charsBefore /= cs.size();
    return r;
}

}  // namespace

int main(int argc, char** argv) {
    const bool check = argc > 1 && !std::strcmp(argv[1], "--check");
    if (argc > 1 && !std::strcmp(argv[1], "--dump")) {
        dump();
        return 0;
    }
    std::printf("%zu questions about facts spread over a year. Share whose fact a model gets to read:\n\n", cases().size());
    std::printf("| facts told | before (newest 20 of 60) | all 60 kept before | now (20 of 300) | now, in the first 5 | search, typical / slowest ms | characters sent, before / now |\n");
    std::printf("|---:|---:|---:|---:|---:|---:|---:|\n");
    Result at300;
    for (const size_t n : {60, 150, 300, 600}) {
        const Result r = run(n);
        std::printf("| %zu | %.0f%% | %.0f%% | %.0f%% | %.0f%% | %.2f / %.2f | %zu / %zu |\n", n, 100 * r.before.part(),
                    100 * r.all60.part(), 100 * r.now.part(), 100 * r.top5.part(), r.msTypical, r.msSlowest, r.charsBefore, r.chars);
        if (n == 300) at300 = r;
    }
    static const char* const names[] = {"same words, Russian", "same words, English", "told in one language, asked in the other",
                                        "asked with another word"};
    std::printf("\nWith 300 facts:\n\n| question | found |\n|---|---:|\n");
    for (size_t k = 0; k < 4; ++k) std::printf("| %s | %d of %d |\n", names[k], at300.byKind[k].hit, at300.byKind[k].of);
    std::printf("\nNot found:\n");
    for (const auto& m : at300.missed) std::printf("- %s\n", m.c_str());
    if (check && (at300.now.part() < 0.9 || at300.byKind[0].part() < 1.0 || at300.byKind[1].part() < 1.0)) {
        std::printf("\nWorse than the limits.\n");
        return 1;
    }
    return 0;
}
