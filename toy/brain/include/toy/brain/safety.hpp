// Child-safety checks around the LLM, applied on the toy's side whatever the
// provider promises: nothing a model says reaches the child unchecked.
//
//  - Input: concernIn() spots a child saying they are hurt, scared or that
//    someone harms them (offline keyword list, RU and EN; the LLM adds its own
//    judgement). The toy then answers with concernReply() and logs a flag for
//    the parent; it does not interrogate the child.
//  - Output: cleanReaction() keeps a reply short (two sentences), strips
//    markup, emoji and links, refuses rude, violent, adult or drug words and
//    anything asking for an address, phone, password, photo, secret or a
//    meeting, and checks it is in the child's language. A refused reply is
//    dropped and the scripted line is used instead.
//  - Facts: cleanFact() accepts names and animals only as a few words of
//    letters, without blocked words.
#pragma once

#include <string>

#include "toy/brain/text.hpp"

namespace toy::brain::safety {

bool concernIn(const std::string& utterance);
std::string concernReply(Lang lang);

// A blocked word (rude, violent, adult, drugs) anywhere in the text.
bool hasBlockedWord(const std::string& text);
// Asks for or talks about personal details or secrets.
bool asksPersonalDetails(const std::string& text);

// "" if the text must not be said. allowQuestion: keep sentences ending in
// '?' (free talk); otherwise they are removed.
std::string cleanReaction(const std::string& text, Lang lang, bool allowQuestion, size_t maxSentences = 2);

// One remembered fact: a single plain sentence up to 120 characters, no
// blocked words, personal details, links or long numbers; "" if not acceptable.
std::string cleanMemory(const std::string& text);

// A name or an animal: at most maxWords words of letters (and inner hyphens
// or apostrophes), no blocked words; "" if not acceptable.
std::string cleanFact(const std::string& text, size_t maxWords);

}  // namespace toy::brain::safety
