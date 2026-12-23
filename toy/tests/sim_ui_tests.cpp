// Tests of the simulator window's logic that needs no window: the action
// table behind the F1 help, the menu and the keys (sim_actions.hpp), and the
// conversation log (sim_conversation.hpp).
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "sim_actions.hpp"
#include "sim_conversation.hpp"
#include "toy/brain/json.hpp"

using namespace toy;
using namespace toy::sim;

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

const ActionInfo* find(ActionId id) {
    for (const auto& a : simActions())
        if (a.id == id) return &a;
    return nullptr;
}

void testEveryActionOnce() {
    for (int i = static_cast<int>(ActionId::Squeeze); i <= static_cast<int>(ActionId::Quit); ++i) {
        int n = 0;
        for (const auto& a : simActions()) n += static_cast<int>(a.id) == i;
        if (n != 1) std::fprintf(stderr, "  action %d appears %d times\n", i, n);
        CHECK(n == 1);
    }
}

void testHelpGroupsInOrder() {
    const std::vector<std::string> want = {"TALK TO THE TOY", "GROWN-UP", "VOICE", "DEVICE",
                                           "FACE",            "SETTINGS", "WINDOW"};
    std::vector<std::string> got;
    for (const auto& a : simActions())
        if (got.empty() || got.back() != a.group) got.push_back(a.group);
    CHECK(got == want);  // each group once, contiguous, in this order
}

void testConversationRow() {
    const ActionInfo* a = find(ActionId::Conversation);
    CHECK(a && std::strcmp(a->keys, "L") == 0);
    CHECK(a && a->kind == ActionKind::View);
    CHECK(a && a->need == Need::Link);
}

void testAvailability() {
    const ActionContext none{};
    for (ActionId id : {ActionId::LaptopSpeaker, ActionId::Llm, ActionId::Conversation, ActionId::MarkLast, ActionId::CloudSync,
                        ActionId::NextVoice, ActionId::OpenTalk})
        CHECK(!available(*find(id), none));
    for (ActionId id : {ActionId::Mute, ActionId::Help}) CHECK(available(*find(id), none));
    const ActionContext all{true, true, true, true, true, true, true, true};
    for (const auto& a : simActions()) CHECK(available(a, all));
}

void testConversationOrderAndTrim() {
    Conversation c;
    c.add("child", "привет", "", 0);
    c.add("toy", "Привет!", "script", 1);
    c.add("child", "как дела", "", 0);
    c.add("toy", "Хорошо", "script", 2);
    CHECK(c.lines().size() == 4);
    CHECK(c.lines()[1].toy && c.lines()[1].saidId == 1);
    CHECK(!c.lines()[0].toy && c.lines()[0].text == "привет");
    c.trim(2);  // line 1 left the history: it and the child's line before it go
    CHECK(c.lines().size() == 2);
    CHECK(c.lines()[0].text == "как дела");
}

void testIgnoresOtherKinds() {
    Conversation c;
    c.add("llm", "intent=name", "", 0);
    c.add("mark", "marked", "", 0);
    CHECK(c.lines().empty());
}

void testSetMark() {
    Conversation c;
    c.add("toy", "Привет!", "script", 1);
    c.add("child", "привет", "", 0);
    c.add("toy", "Хорошо", "script", 2);
    c.setMark(2, brain::MarkReason::Scary);
    CHECK(c.lines()[2].mark && *c.lines()[2].mark == brain::MarkReason::Scary);
    CHECK(!c.lines()[0].mark);
    c.setMark(9, brain::MarkReason::Rude);  // unknown: nothing changes
    CHECK(!c.lines()[0].mark && !c.lines()[1].mark);
}

void testSelectionSurvivesTrim() {
    // The log selects a line by its said id, so trimming the front does not
    // move the selection to another line, and a trimmed line is reported gone.
    Conversation c;
    for (uint32_t id = 1; id <= 4; ++id) {
        c.add("child", "q" + std::to_string(id), "", 0);
        c.add("toy", "a" + std::to_string(id), "script", id);
    }
    CHECK(c.indexOf(3) == 5);
    c.trim(3);  // lines 1-2 go
    CHECK(c.indexOf(3) >= 0 && c.lines()[static_cast<size_t>(c.indexOf(3))].text == "a3");
    CHECK(c.indexOf(2) == -1);
    CHECK(c.indexOf(0) == -1);
    // Moving between toy lines by id.
    CHECK(c.nextToy(3, 1) == 4);
    CHECK(c.nextToy(4, 1) == 4);   // newest stays
    CHECK(c.nextToy(3, -1) == 3);  // oldest kept stays
    CHECK(c.nextToy(2, -1) == 3);  // a gone line: the oldest kept one
    CHECK(c.newestToy() == 4);
}

}  // namespace

void testTrail() {
    sim::Trail t;
    for (uint32_t i = 1; i <= 200; ++i) t.add("toy", "line \"" + std::to_string(i) + "\"", "script", i);
    brain::json::Value v;
    CHECK(brain::json::parse(t.json(50), v));
    CHECK(v.items().size() == 41 + 60);  // around line 50, and the last 60
    CHECK(v.items().front()["id"].num() == 20 && v.items().back()["id"].num() == 200);
    CHECK(brain::json::parse(t.json(0), v) && v.items().size() == 60);
}

int main() {
    struct Test {
        const char* name;
        void (*fn)();
    };
    const Test tests[] = {
        {"actions: each once", testEveryActionOnce},
        {"actions: help groups in order", testHelpGroupsInOrder},
        {"actions: conversation row", testConversationRow},
        {"actions: availability", testAvailability},
        {"conversation: order and trim", testConversationOrderAndTrim},
        {"conversation: only toy and child", testIgnoresOtherKinds},
        {"conversation: marks", testSetMark},
        {"trail around a line", testTrail},
        {"conversation: selection survives trim", testSelectionSurvivesTrim},
    };
    for (const auto& t : tests) {
        const int before = failures;
        t.fn();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }
    return failures ? 1 : 0;
}
