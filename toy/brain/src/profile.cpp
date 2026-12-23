#include "toy/brain/profile.hpp"

#include <cstdlib>
#include <sstream>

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

bool ChildProfile::remember(const Memory& m) {
    if (m.text.empty()) return false;
    const std::string key = matchKey(m.text);
    for (auto& old : memories) {
        if (old.topic != m.topic) continue;
        const std::string k = matchKey(old.text);
        // "Has a dog" vs "Has a dog called Rex": keep the longer one.
        if (k == key || k.find(key) != std::string::npos) return false;
        if (key.find(k) != std::string::npos) {
            old.text = m.text;
            old.day = m.day;
            return true;
        }
    }
    if (memories.size() >= kMaxMemories) {
        auto it = memories.begin();
        while (it != memories.end() && it->topic == "concern") ++it;
        if (it == memories.end()) it = memories.begin();
        memories.erase(it);
    }
    memories.push_back(m);
    return true;
}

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
    // memory=<day>|<topic>|<text>, one per line, oldest first.
    for (const auto& m : memories) o << "memory=" << clean(m.day) << "|" << clean(m.topic) << "|" << clean(m.text) << "\n";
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
        else if (k == "memory") {
            const auto a = v.find('|');
            const auto b = a == std::string::npos ? a : v.find('|', a + 1);
            if (b != std::string::npos) p.memories.push_back({v.substr(0, a), v.substr(a + 1, b - a - 1), v.substr(b + 1)});
        }
    }
    return p;
}

}  // namespace toy::brain
