// Small UTF-8 helpers for Russian and English text (no locale, no ICU).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace toy::brain {

enum class Lang : uint8_t { Ru, En };

const char* toString(Lang l);
bool parseLang(const std::string& s, Lang& out);

std::u32string toU32(const std::string& utf8);
std::string toUtf8(const std::u32string& s);

// Lower case for ASCII and Cyrillic. matchKey() also folds ё to е.
std::string lower(const std::string& utf8);
std::string matchKey(const std::string& utf8);
// "маша" -> "Маша", "анна-мария" -> "Анна-Мария".
std::string capitalizeWords(const std::string& utf8);

// Words in lower case (matchKey), split on anything that is not a letter,
// digit, apostrophe or inner hyphen.
std::vector<std::string> words(const std::string& utf8);

// 16 hex digits that tell texts apart (FNV-1a); not for security.
std::string fingerprint(const std::string& text);

// Counts letters by script.
struct ScriptCount {
    int cyrillic = 0;
    int latin = 0;
};
ScriptCount countScripts(const std::string& utf8);

}  // namespace toy::brain
