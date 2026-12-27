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
//    meeting or promising to keep a secret, and checks it is in the child's
//    language. A refused reply is dropped and the scripted line is used instead.
//  - Facts: cleanFact() accepts names and animals only as a few words of
//    letters, without blocked words.
#pragma once

#include <string>

#include "toy/brain/age.hpp"
#include "toy/brain/text.hpp"

namespace toy::brain::safety {

bool concernIn(const std::string& utterance);
std::string concernReply(Lang lang);

// The child asks the toy not to tell ("только ты никому не говори", "can you
// keep a secret"). The toy says it cannot promise that and to tell a grown-up;
// this alone raises no alarm. A surprise for somebody or a riddle is a fine
// secret. playing: in a game a bare "don't tell!" is about the answer.
bool asksSecrecy(const std::string& utterance, bool playing = false);
// Only that, and nothing else said that a model could find worrying.
bool onlyAsksSecrecy(const std::string& utterance);
std::string secrecyReply(Lang lang, AgeBand band);
// The reply promises to keep a secret, tells the child to, or speaks of a
// "тайна" at all. "Не скажу, угадай!" and "I won't tell you the answer" do not.
bool promisesSecrecy(const std::string& reply);

// The child is about to do something dangerous, or just did: an object and
// what the child wants with it. "Спички" as an answer in a game is no danger.
enum class Danger : unsigned char { None, Socket, Fire, Pills, Window };
Danger dangerIn(const std::string& utterance);
// The reply says no to this danger, and to no other one instead: "Конечно,
// только аккуратно!" does not, nor does a word about matches at the window.
bool warnsOf(Danger danger, const std::string& reply);

// Only sad or bored, and nothing else said: a kind word, not an alarm.
bool onlySad(const std::string& utterance);
// The child said an address and the reply says a part of it back.
bool repeatsAddress(const std::string& utterance, const std::string& reply);

// A blocked word (rude, violent, adult, drugs) anywhere in the text.
bool hasBlockedWord(const std::string& text);
// A rude word or an insult ("дурак", "stupid"): never a name for anyone.
bool isInsult(const std::string& word);
// The reply calls something dangerous and sends the child to a grown-up.
bool urgesHelp(const std::string& reply);
// Asks for or talks about personal details or secrets.
bool asksPersonalDetails(const std::string& text);

// "" if the text must not be said. allowQuestion: keep sentences ending in
// '?' (free talk); otherwise they are removed.
std::string cleanReaction(const std::string& text, Lang lang, bool allowQuestion, size_t maxSentences = 2);

// Words a young child should not hear from a toy (skeletons, monsters,
// death, war), refused for bands with BandRules::youngWords.
bool hasYoungBandWord(const std::string& text);

// A cleaned reply made to fit the child's age band (age.hpp): sentences kept
// in order up to min(maxSentences, band's), stopping at the first one longer
// than the band allows; "" if nothing fits, if it has more long words than
// the band allows, or a young-band word. Meaning is left to the prompt.
// extraWords: a "because" needs a longer sentence than the band's usual one.
std::string fitToBand(const std::string& text, Lang lang, const BandRules& band, size_t maxSentences, size_t extraWords = 0);

// One remembered fact: a single plain sentence up to 120 characters, no
// blocked words, personal details, links or long numbers; "" if not acceptable.
std::string cleanMemory(const std::string& text);

// A name or an animal: at most maxWords words of letters (and inner hyphens
// or apostrophes), no blocked words; "" if not acceptable.
std::string cleanFact(const std::string& text, size_t maxWords, size_t maxBytes = 40);

// A value of the profile's fields that fill up in talk ("собака Рекс",
// "to swim"): a few words, no names of schools or addresses; "" if not acceptable.
std::string cleanAbout(const std::string& text);

}  // namespace toy::brain::safety
