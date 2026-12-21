// Words to phonemes for a singing synthesizer (DiffSinger, docs/research/singing-voice.md).
//
// The phoneme names are those of the multilingual DiffSinger voicebanks for
// OpenUtau: "ru/a" (stressed а), "ru/A" (unstressed а or о), "ru/E"
// (unstressed е or и), "ru/tj" (soft т), "en/ih", and the shared "SP" (rest)
// and "hh" (English h). Russian comes from spelling rules with stress from a
// small word list (the songs' words, common names) and a guess otherwise;
// English from a word list with simple spelling rules as the fallback. Song
// words are all in the lists, so only a child's name may need the guess.
#pragma once

#include <string>
#include <vector>

#include "toy/brain/music.hpp"
#include "toy/brain/text.hpp"

namespace toy::brain {

// One word's phonemes. A word with no vowel ("в", "с") gives its consonants
// as written; sungNotes() joins them to the next word.
std::vector<std::string> wordPhonemes(const std::string& word, Lang lang);

// Russian word stress: index of the stressed vowel (0 = first), from ё, the
// word list, or the guess (a name ending in a vowel: the one before last;
// otherwise the last). -1 for a word without vowels.
int russianStress(const std::string& word);

bool isSungVowel(const std::string& phoneme);

// A phrase's notes (indices into notes, as phrases() gives them) as sung
// notes: words found from the syllables, each word's vowels put on its
// notes in turn.
std::vector<SungNote> sungNotes(const std::vector<Note>& notes, const std::vector<size_t>& idx, Lang lang, float bpm,
                                int transpose);

}  // namespace toy::brain
