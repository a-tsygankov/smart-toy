#include "toy/brain/text.hpp"

namespace toy::brain {

const char* toString(Lang l) { return l == Lang::Ru ? "ru" : "en"; }

bool parseLang(const std::string& s, Lang& out) {
    if (s == "ru") out = Lang::Ru;
    else if (s == "en") out = Lang::En;
    else return false;
    return true;
}

std::u32string toU32(const std::string& s) {
    std::u32string out;
    for (size_t i = 0; i < s.size();) {
        const auto c = static_cast<uint8_t>(s[i]);
        const int extra = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
        if (extra < 0 || i + static_cast<size_t>(extra) >= s.size() + (extra == 0 ? 1 : 0)) {
            out.push_back(0xFFFD);
            ++i;
            continue;
        }
        char32_t cp = extra == 0 ? c : (c & (0x3F >> extra));
        bool ok = true;
        for (int k = 1; k <= extra; ++k) {
            const auto cc = static_cast<uint8_t>(s[i + k]);
            if ((cc & 0xC0) != 0x80) ok = false;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (!ok) {
            out.push_back(0xFFFD);
            ++i;
            continue;
        }
        out.push_back(cp);
        i += static_cast<size_t>(extra) + 1;
    }
    return out;
}

std::string toUtf8(const std::u32string& s) {
    std::string out;
    for (char32_t cp : s) {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    return out;
}

namespace {
char32_t lowerCp(char32_t c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    if (c >= 0x410 && c <= 0x42F) return c + 0x20;
    if (c >= 0x400 && c <= 0x40F) return c + 0x50;
    return c;
}
char32_t upperCp(char32_t c) {
    if (c >= 'a' && c <= 'z') return c - 32;
    if (c >= 0x430 && c <= 0x44F) return c - 0x20;
    if (c >= 0x450 && c <= 0x45F) return c - 0x50;
    return c;
}
bool isLetter(char32_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0x400 && c <= 0x4FF);
}
bool isDigit(char32_t c) { return c >= '0' && c <= '9'; }
}  // namespace

std::string lower(const std::string& s) {
    std::u32string u = toU32(s);
    for (auto& c : u) c = lowerCp(c);
    return toUtf8(u);
}

std::string matchKey(const std::string& s) {
    std::u32string u = toU32(s);
    for (auto& c : u) {
        c = lowerCp(c);
        if (c == 0x451) c = 0x435;  // ё -> е
    }
    return toUtf8(u);
}

std::string capitalizeWords(const std::string& s) {
    std::u32string u = toU32(lower(s));
    bool start = true;
    for (auto& c : u) {
        if (isLetter(c)) {
            if (start) c = upperCp(c);
            start = false;
        } else {
            start = true;
        }
    }
    return toUtf8(u);
}

std::vector<std::string> words(const std::string& s) {
    std::u32string u = toU32(matchKey(s));
    for (auto& c : u)
        if (c == 0x2019) c = '\'';
    std::vector<std::string> out;
    std::u32string cur;
    for (size_t i = 0; i < u.size(); ++i) {
        const char32_t c = u[i];
        const bool inner = (c == '-' || c == '\'') && !cur.empty() && i + 1 < u.size() && isLetter(u[i + 1]);
        if (isLetter(c) || isDigit(c) || inner) {
            cur.push_back(c);
        } else if (!cur.empty()) {
            out.push_back(toUtf8(cur));
            cur.clear();
        }
    }
    if (!cur.empty()) out.push_back(toUtf8(cur));
    return out;
}

ScriptCount countScripts(const std::string& s) {
    ScriptCount n;
    for (char32_t c : toU32(s)) {
        if (c >= 0x400 && c <= 0x4FF) ++n.cyrillic;
        else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) ++n.latin;
    }
    return n;
}

std::string fingerprint(const std::string& text) {
    uint64_t f = 1469598103934665603ULL;
    for (unsigned char c : text) f = (f ^ c) * 1099511628211ULL;
    char id[20];
    std::snprintf(id, sizeof id, "%016llx", static_cast<unsigned long long>(f));
    return id;
}

}  // namespace toy::brain
