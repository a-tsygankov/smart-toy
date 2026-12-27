// The toy's own lines in more than one wording (ADR 0012).
//
// Every scripted line has an id and several wordings per language, written
// separately for Russian and English. say() picks one that was not used
// lately; the first wording of each line is the plain one, and the only one
// used until setSeed() turns variety on (tests and headless runs stay
// repeatable).
//
// Two more sources of variety meet here:
//  - fresh lines: written ahead of time by a model for this child and moment
//    (Understander::write), checked by the scenario, said once and dropped;
//  - a grown-up's marks: a wording found in a marked line is not said again
//    while another one is left.
//
// Rules for new wordings: no past tense about the toy and no gendered words
// about the child in Russian; a line used after "…, а " (the facts questions)
// must not start with a name; keep them short, because the youngest hear only
// the ones about as short as the first. A wording that mentions the paw is only
// for squeeze-to-talk, one starting with '*' only for talking without a squeeze.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "toy/brain/profile.hpp"
#include "toy/brain/text.hpp"

namespace toy::brain {

enum class Line : uint8_t {
    // Greetings. {child}, {toy}.
    HiMorning, HiDay, HiEvening, HiPlain,  // the opening word of a first meeting
    FirstMeeting, Resume,
    HelloMorning, HelloDay, HelloEvening, HelloNight, HelloSoon, HelloLong, HelloBirthday,
    // Small talk after a greeting, and what the toy says to the answer.
    AskSlept, AskDay, AskHow, AskAbout,
    FeelGood, FeelBad, FeelOther, ToyFine,
    // One remembered fact. {fact}
    RecallAge, RecallColour, RecallAnimal, RecallMemory,
    // The introduction's questions. {name}, {child}, {toy}
    AskName, ConfirmName, ConfirmBoth, AskToyName, ConfirmToyName, AskAge, AskColour, AskAnimal,
    // Its answers.
    NiceToMeet, GiveMeName, LovelyName, NamedNow, KeepToyName, SorryName, SorryAgain, OneByOne, OtherName, IllThink,
    NameFixed, AgeGreat, AgeKept, AgeSmall, AgeBig, ColourSeen, AnimalGreat, Friends, IllRemember,
    // Not heard, not understood, not sure.
    DangerSocket, DangerFire, DangerPills, DangerWindow, NotHeard, NotHeardShort, NotUnderstood, HelpName, HelpToyName, HelpYesNo, HelpAge, HelpColour, HelpAnimal,
    NotSure, SayAgain, NeverMind, TryLater,
    // Silence, waiting, coming and going.
    AreYouThere, TalkLater, Waiting, GoAhead, Bye, GoodNight, HelloBack, Thanks, LoveToo, MyName, YourName, Listening,
    // Play. {games}
    Offer, OfferYoung, OfferLullaby, OfferBirthday, WhichGame, GamesIKnow, IPick,
    MoreJokes, MoreSongs, MoreStories, MoreBuilding, MoreGames,
    NoPlay, NoMore, StopGame, PlayLater, StillThereMore, StillThereGame, StillThere,
    WellDone, WellDoneName, Right, ThatsRight, FunGame, GoodTry, Okay,
    // The child leads or changes the game (ADR 0013). {max}, {again}
    YourRiddle, YourNumber, YourQuestion, YourJoke, YourStory, YourSong, YourMove,
    YourTurn, AskMeMore, IsItRight, TellAnswer, GotYours, FooledMe, Laugh,
    JokeWhy, AndThen, StoryThanks, SongThanks, Imagine, WhatNext, MoreYours,
    MoreRiddles, TakeYourTime, Another, OtherGame, Harder, Easier, NoHarder,
    NoEasier, CantPlayThat, DontKnow, Secret, MixedUp, ThenMe,
    Count_
};

// The name used for a line in a model's answer and in the saved profile
// ("hello_morning"); "" for lines no model writes.
const char* freshName(Line l);
bool parseFreshName(const std::string& s, Line& out);

// "{child}" -> its value.
using Slots = std::vector<std::pair<const char*, std::string>>;

class Wording {
public:
    // Turns variety on. 0 turns it off again.
    void setSeed(uint32_t seed);
    bool varied() const { return rng_ != 0; }
    // Only wordings about as short as the first one (bands 2 and 3-4).
    void setYoung(bool on) { young_ = on; }
    // The toy listens to every answer without a squeeze: no "squeeze my paw".
    void setHandsFree(bool on) { handsFree_ = on; }
    // Lines written for this child, owned by the profile; null: none.
    void setFresh(std::vector<FreshLine>* fresh) { fresh_ = fresh; }
    // Whether a grown-up marked this wording.
    void setBlocked(std::function<bool(const std::string&)> blocked) { blocked_ = std::move(blocked); }

    std::string say(Line line, Lang lang, const Slots& slots = {});
    // A line a model wrote for this child, or "". It is used up.
    std::string takeFresh(Line line, Lang lang);
    // True since the last call if a fresh line was used up (save the profile).
    bool freshChanged();
    // One of n choices (0 while variety is off).
    size_t choose(size_t n);

    // All wordings of a line, the plain one first.
    static const std::vector<const char*>& all(Line line, Lang lang);

private:
    uint32_t next(uint32_t n);

    uint32_t rng_ = 0;
    bool young_ = false;
    bool handsFree_ = false;
    bool freshChanged_ = false;
    std::vector<FreshLine>* fresh_ = nullptr;
    std::function<bool(const std::string&)> blocked_;
    std::map<std::pair<Line, Lang>, std::vector<size_t>> used_;  // since all were used, oldest first
};

}  // namespace toy::brain
