// The toy's songs and what a child says to ask for one
// (docs/research/singing-games.md). The games themselves run in Companion.
//
// Every song here is public domain or written for the toy (own words, own
// tunes); the licence note says which. Add new songs at the END of a list:
// grown-ups' marks refer to "song.<lang>.<position>".
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "toy/brain/music.hpp"
#include "toy/brain/text.hpp"

namespace toy::brain {

// What a song is good for (bits).
enum SongUse : uint8_t {
    kSongGaps = 1,      // finish the line: lines carry "*" gaps
    kSongEcho = 2,      // echo: the child sings each line back
    kSongLullaby = 4,   // sung softly, the toy falls asleep after
    kSongBirthday = 8,  // has a {name} slot, for a birthday
    kSongName = 16,     // has a {name} slot, the child's own song
    kSongGuess = 32,    // its tune is hummed in "guess the toy's tune"
};

struct Song {
    const char* title;               // as the toy says it
    std::vector<const char*> stems;  // words a child uses to name it
    std::vector<const char*> lines;  // one sung line each, in music.hpp notation
    float bpm = 100.0f;
    int transpose = 0;
    uint8_t uses = 0;
    int minAge = 2;
    int maxAge = 99;
    const char* licence = "";
};

const std::vector<Song>& songs(Lang lang);

// The notes of one line, parsed.
std::vector<Note> songLine(const Song& s, size_t line);

// Pieces of a line the games sing: the notes before the gap, the gap and
// what follows it, the first words (a hint). Gap marks are cleared.
std::vector<Note> beforeGap(const std::vector<Note>& line);
std::vector<Note> gapOf(const std::vector<Note>& line);
std::vector<Note> firstWords(const std::vector<Note>& line);
// Everything the song games may sing of a song apart from a child's name:
// each line whole and in those pieces (to sing ahead of time).
std::vector<std::vector<Note>> songPieces(const Song& s);

// What the child asked for.
enum class SongAsk : uint8_t { None, Any, Lullaby, Birthday, NameSong, Echo, GuessTune, Title };
struct SongRequest {
    SongAsk ask = SongAsk::None;
    int song = -1;        // for Title
    std::string forWhom;    // "мама", "Dad": a birthday song for someone else
    std::string forWhomTo;  // the same, said "to" them: "маме", "Mom"
    bool together = false;  // "споём вместе", "sing with me": the whole song together (ADR 0009)
};
SongRequest songRequest(const std::string& utterance, Lang lang);

// The song the words name (title words, a first line, a well-known other
// name for the same tune), or -1.
int songNamed(const std::string& utterance, Lang lang);

// The child's words contain the gap's words (any word of 3+ letters that
// starts like one of them).
bool sangGap(const std::string& utterance, const std::vector<Note>& line);

}  // namespace toy::brain
