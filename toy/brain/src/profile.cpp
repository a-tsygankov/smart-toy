#include "toy/brain/profile.hpp"

#include <algorithm>
#include <cstdlib>
#include <sstream>

#include "toy/brain/memory.hpp"

namespace toy::brain {
namespace {
std::string clean(const std::string& v) {
    std::string out;
    for (char c : v) out += (c == '\n' || c == '\r') ? ' ' : c;
    return out;
}
}  // namespace

const std::vector<const char*>& memoryTopics() {
    static const std::vector<const char*> k = {"family", "friends", "pets",     "likes", "dislikes",
                                                 "activities", "plans", "feelings", "other"};
    return k;
}

bool isMemoryTopic(const std::string& topic) {
    for (const char* t : memoryTopics())
        if (topic == t) return true;
    return false;
}

const char* toString(World w) {
    switch (w) {
        case World::Real: return "real";
        case World::Pretend: return "pretend";
        case World::Story: return "story";
        case World::Dream: return "dream";
        case World::Unsure: return "unsure";
    }
    return "real";
}

bool parseWorld(const std::string& s, World& out) {
    for (const World w : {World::Real, World::Pretend, World::Story, World::Dream, World::Unsure})
        if (s == toString(w)) {
            out = w;
            return true;
        }
    return false;
}

const std::vector<AboutField>& aboutFields() {
    static const std::vector<AboutField> k = {
        {"fav_food", "favourite food", false, true},
        {"fav_toy", "favourite toy", false, true},
        {"fav_book", "favourite book or fairy tale", false, true},
        {"fav_character", "favourite cartoon or hero", false, true},
        {"fav_song", "favourite song", false, true},
        {"fav_game", "favourite game away from this toy", false, true},
        {"fav_activity", "what they love doing most", false, true},
        {"fav_place", "favourite place", false, true},
        {"dream_job", "what they want to be when they grow up", false, true},
        {"sleeps_with", "what they take to bed", false, false},
        {"family", "people in the family", true, false},
        {"friends", "friends", true, false},
        {"pets", "pets", true, true},
        {"learning", "what they are learning to do", true, true},
        {"dislikes", "what they do not like", true, false},
        {"afraid_of", "what they are afraid of", true, false},
    };
    return k;
}

const AboutField* findAboutField(const std::string& id) {
    for (const auto& f : aboutFields())
        if (id == f.id) return &f;
    return nullptr;
}

namespace {
bool holds(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }

// What goes first when the list is full.
int worth(const Memory& m) {
    if (m.topic == "concern") return 4;
    if (m.kept) return 3;
    if (m.past) return 0;
    return m.world == World::Real ? 2 : 1;
}
}  // namespace

bool ChildProfile::remember(const Memory& m) {
    if (m.text.empty()) return false;
    const bool concern = m.topic == "concern";
    if (!concern && holds(forgotten, factPrint(m.text))) return false;
    const std::string key = matchKey(m.text);
    for (auto& old : memories) {
        if (old.topic != m.topic) continue;
        const std::string k = matchKey(old.text);
        if (k == key && old.world != m.world) {
            // Said again as real life: now it is known. Never the other way round.
            if (old.world == World::Unsure || (m.world == World::Real && !old.kept)) {
                old.world = m.world;
                old.day = m.day;
                return true;
            }
            return false;
        }
        if (old.world != m.world) continue;
        if (k == key && old.past) {  // true again
            old.past = false;
            old.day = m.day;
            return true;
        }
        if (old.past) continue;
        // "Has a dog" vs "Has a dog called Rex": keep the longer one.
        if (k == key || k.find(key) != std::string::npos) return false;
        if (!old.kept && key.find(k) != std::string::npos) {
            old.text = m.text;
            old.day = m.day;
            return true;
        }
    }
    if (memories.size() >= kMaxMemories)
        memories.erase(std::min_element(memories.begin(), memories.end(),
                                        [](const Memory& a, const Memory& b) { return worth(a) < worth(b); }));
    memories.push_back(m);
    return true;
}

bool ChildProfile::outdate(const Memory& m) {
    for (auto it = memories.begin(); it != memories.end(); ++it) {
        if (it->topic != m.topic || it->text != m.text || it->world != m.world) continue;
        if (it->kept || it->past || it->topic == "concern") return false;
        if (it->world == World::Real) it->past = true;
        else memories.erase(it);
        return true;
    }
    return false;
}

bool ChildProfile::tell(const About& a) {
    const AboutField* f = findAboutField(a.id);
    if (!f || a.text.empty() || holds(forgotten, factPrint(a.text))) return false;
    const std::string key = matchKey(a.text);
    size_t count = 0;
    for (auto& old : about) {
        if (old.id != a.id) continue;
        ++count;
        const std::string k = matchKey(old.text);
        if (k == key) return false;
        if (old.kept && !f->list) return false;
        if (!f->list) {
            old = a;
            return true;
        }
        // "Рекс" and "собака Рекс" are one pet.
        if (k.find(key) != std::string::npos) return false;
        if (!old.kept && key.find(k) != std::string::npos) {
            old = a;
            return true;
        }
    }
    if (count >= kMaxAboutList) {
        const auto it = std::find_if(about.begin(), about.end(), [&](const About& o) { return o.id == a.id && !o.kept; });
        if (it == about.end()) return false;
        about.erase(it);
    }
    about.push_back(a);
    return true;
}

std::vector<std::string> ChildProfile::aboutOf(const std::string& id) const {
    std::vector<std::string> v;
    for (const auto& a : about)
        if (a.id == id) v.push_back(a.text);
    return v;
}

void ChildProfile::played(const std::string& game, const std::string& day) {
    if (game.empty()) return;
    for (auto& g : games)
        if (g.id == game) {
            if (g.times < 100000) ++g.times;
            g.day = day;
            return;
        }
    if (games.size() < 64) games.push_back({game, 1, day});
}

std::vector<std::string> ChildProfile::likedGames(size_t max) const {
    std::vector<GamePlayed> v;
    for (const auto& g : games)
        if (g.times >= 2) v.push_back(g);
    std::stable_sort(v.begin(), v.end(), [](const GamePlayed& a, const GamePlayed& b) { return a.times > b.times; });
    std::vector<std::string> out;
    for (size_t i = 0; i < v.size() && i < max; ++i) out.push_back(v[i].id);
    return out;
}

bool ChildProfile::isLocked(const std::string& key) const { return holds(locked, key); }

std::string ChildProfile::serialize() const {
    std::ostringstream o;
    o << "version=2\n"
      << "lang=" << toString(lang) << "\n"
      << "child_name=" << clean(childName) << "\n"
      << "toy_name=" << clean(toyName) << "\n"
      << "age=" << age << "\n"
      << "age_set=" << clean(ageSet) << "\n"
      << "band=" << clean(bandOverride) << "\n"
      << "colour=" << clean(colourId) << "\n"
      << "animal=" << clean(animal) << "\n"
      << "introduced=" << (introduced ? 1 : 0) << "\n"
      << "birthday=" << clean(birthday) << "\n";
    for (const auto& t : avoidTopics)
        if (!t.empty()) o << "avoid=" << clean(t) << "\n";
    for (const auto& k : locked) o << "locked=" << clean(k) << "\n";
    // about=<id>|<day>|<0 or 1: set by a grown-up>|<text>
    for (const auto& a : about)
        o << "about=" << clean(a.id) << "|" << clean(a.day) << "|" << (a.kept ? 1 : 0) << "|" << clean(a.text) << "\n";
    for (const auto& g : games) o << "played=" << clean(g.id) << "|" << g.times << "|" << clean(g.day) << "\n";
    o << practice.serialize();
    // One per line, oldest first. "memory" is what it always was, a real fact
    // the child told: an older reader takes nothing imaginary or outdated for one.
    //   memory=<day>|<topic>|<text>, kept= (a grown-up confirmed it) and was=
    //   (no longer true) alike; imagined=<world>|<day>|<topic>|<text>.
    for (const auto& m : memories) {
        if (m.world != World::Real) o << "imagined=" << toString(m.world) << (m.kept ? "+" : "") << "|";
        else o << (m.kept ? "kept=" : m.past ? "was=" : "memory=");
        o << clean(m.day) << "|" << clean(m.topic) << "|" << clean(m.text) << "\n";
    }
    for (const auto& f : forgotten) o << "forgot=" << clean(f) << "\n";
    if (!lastTalk.empty()) o << "last_talk=" << clean(lastTalk) << "\n";
    // fresh=<id>|<lang>|<day>|<text>
    for (const auto& f : fresh)
        o << "fresh=" << clean(f.id) << "|" << toString(f.lang) << "|" << clean(f.day) << "|" << clean(f.text) << "\n";
    return o.str();
}

ChildProfile ChildProfile::parse(const std::string& text) {
    ChildProfile p;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "lang") parseLang(v, p.lang);
        else if (k == "child_name") p.childName = v;
        else if (k == "toy_name") p.toyName = v;
        else if (k == "age") p.age = std::atoi(v.c_str());
        else if (k == "age_set") p.ageSet = v;
        else if (k == "band") p.bandOverride = v;
        else if (k == "colour") p.colourId = v;
        else if (k == "animal") p.animal = v;
        else if (k == "introduced") p.introduced = v == "1";
        else if (k == "birthday") p.birthday = v;
        else if (k == "last_talk") p.lastTalk = v;
        else if (k == "fresh") {
            const auto a = v.find('|');
            const auto b = a == std::string::npos ? a : v.find('|', a + 1);
            const auto c = b == std::string::npos ? b : v.find('|', b + 1);
            FreshLine f;
            if (c != std::string::npos && p.fresh.size() < kMaxFresh && parseLang(v.substr(a + 1, b - a - 1), f.lang)) {
                f.id = v.substr(0, a);
                f.day = v.substr(b + 1, c - b - 1);
                f.text = v.substr(c + 1);
                p.fresh.push_back(std::move(f));
            }
        }
        else if (k == "avoid") {
            if (!v.empty() && p.avoidTopics.size() < kMaxAvoidTopics) p.avoidTopics.push_back(v);
        }
        else if (k == "memory" || k == "kept" || k == "was" || k == "imagined") {
            Memory m;
            std::string rest = v;
            if (k == "imagined") {
                const auto bar = v.find('|');
                std::string world = v.substr(0, bar);
                if (bar == std::string::npos) continue;
                if (!world.empty() && world.back() == '+') {
                    m.kept = true;
                    world.pop_back();
                }
                if (!parseWorld(world, m.world)) m.world = World::Unsure;  // a newer toy's: not real, for all we know
                rest = v.substr(bar + 1);
            }
            m.kept = m.kept || k == "kept";
            m.past = k == "was";
            const auto a = rest.find('|');
            const auto b = a == std::string::npos ? a : rest.find('|', a + 1);
            if (b == std::string::npos) continue;
            m.day = rest.substr(0, a);
            m.topic = rest.substr(a + 1, b - a - 1);
            m.text = rest.substr(b + 1);
            p.memories.push_back(std::move(m));
        }
        else if (k == "about") {
            const auto a = v.find('|');
            const auto b = a == std::string::npos ? a : v.find('|', a + 1);
            const auto c = b == std::string::npos ? b : v.find('|', b + 1);
            if (c != std::string::npos && findAboutField(v.substr(0, a)) && c + 1 < v.size())
                p.about.push_back({v.substr(0, a), v.substr(c + 1), v.substr(a + 1, b - a - 1), v.substr(b + 1, c - b - 1) == "1"});
        }
        else if (k == "played") {
            const auto a = v.find('|');
            const auto b = a == std::string::npos ? a : v.find('|', a + 1);
            if (b != std::string::npos) p.games.push_back({v.substr(0, a), std::atoi(v.substr(a + 1, b - a - 1).c_str()), v.substr(b + 1)});
        }
        else if (p.practice.read(k, v)) continue;
        else if (k == "locked") p.locked.push_back(v);
        else if (k == "forgot") {
            if (p.forgotten.size() >= kMaxForgotten) p.forgotten.erase(p.forgotten.begin());
            p.forgotten.push_back(v);
        }
    }
    return p;
}

}  // namespace toy::brain
