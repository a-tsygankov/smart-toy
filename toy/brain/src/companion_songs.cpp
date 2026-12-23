// The song games of Companion (docs/research/singing-games.md): finish the
// line, echo songs, lullabies, birthday and name songs, guess the toy's tune.
//
// The toy praises taking part and never grades the singing: a gap the child
// did not fill (or filled with something else) is sung by the toy, and the
// song goes on.
#include <algorithm>

#include "toy/brain/companion.hpp"

namespace toy::brain {

namespace {

std::string t(Lang lang, const std::string& ru, const std::string& en) { return lang == Lang::Ru ? ru : en; }

std::string itemId(Lang lang, size_t i) { return std::string("song.") + toString(lang) + "." + std::to_string(i); }

// The words of a performance, for captions, logs and marks.
std::string textOf(const Performance& perf) {
    std::string s;
    for (const SongPart& p : perf) {
        const std::string part = p.kind == SongPart::Kind::Speak  ? p.text
                                 : p.kind == SongPart::Kind::Sing ? lyrics(p.notes)
                                                                  : std::string("~ ~ ~");
        if (part.empty()) continue;
        if (!s.empty()) s += ' ';
        s += part;
    }
    return s;
}

bool hasGap(const std::vector<Note>& line) {
    return std::any_of(line.begin(), line.end(), [](const Note& n) { return n.gap; });
}

std::vector<Note> allNotes(const Song& s, const std::string& slot) {
    std::vector<Note> out;
    for (size_t i = 0; i < s.lines.size(); ++i) {
        std::vector<Note> l = songLine(s, i);
        out.insert(out.end(), l.begin(), l.end());
    }
    for (Note& n : out) n.gap = false;
    return slot.empty() ? out : fillSlot(out, slot);
}

}  // namespace

uint32_t Companion::gapWaitMs() const {
    switch (band_) {
        case AgeBand::Two: return 7000;
        case AgeBand::ThreeFour: return 6000;
        default: return 5000;
    }
}

// Hands-free (ADR 0009): how long the toy listens for a voice to start before
// it sings the gap itself. The gap's words are due on the next beat; a child
// gets about one more beat to come in, younger ones a little longer.
uint32_t Companion::gapStartMs(const Song& s) const {
    const uint32_t beat = 60000u / std::max<uint32_t>(40, static_cast<uint32_t>(s.bpm));
    uint32_t extra = 300;
    if (band_ == AgeBand::Two) extra = 1500;
    else if (band_ == AgeBand::ThreeFour) extra = 800;
    return std::clamp<uint32_t>(2 * beat + extra, 1200, 4000);
}

SongPart Companion::sing(const Song& s, std::vector<Note> notes, float gain) const {
    return singPart(std::move(notes), s.bpm, s.transpose, gain);
}

int Companion::pickSong(Lang lang, uint8_t uses) {
    const auto& list = songs(lang);
    std::vector<size_t> ok, unmarked;
    for (size_t i = 0; i < list.size(); ++i) {
        if (!(list[i].uses & uses)) continue;
        if (blocked_.count(itemId(lang, i))) continue;
        unmarked.push_back(i);
        if (fits(band_, list[i].minAge, list[i].maxAge)) ok.push_back(i);
    }
    if (ok.empty()) ok = unmarked;
    if (ok.empty()) return -1;
    std::vector<size_t> fresh;
    for (size_t i : ok)
        if (std::find(usedSongs_.begin(), usedSongs_.end(), i) == usedSongs_.end()) fresh.push_back(i);
    if (fresh.empty()) {
        for (size_t i : ok) usedSongs_.erase(std::remove(usedSongs_.begin(), usedSongs_.end(), i), usedSongs_.end());
        fresh = ok;
    }
    const size_t i = fresh[next(static_cast<uint32_t>(fresh.size()))];
    usedSongs_.push_back(i);
    return static_cast<int>(i);
}

CompanionReply Companion::songDone(Lang lang, Performance perf, const std::string& lead) {
    CompanionReply r = askMore(lang, lead, Game::Song);
    perf.push_back(speakPart(r.say));
    r.say = textOf(perf);
    r.perform = std::move(perf);
    r.show = CompanionReply::Show::Celebrate;
    r.caption = songs(lang_)[song_].title;
    return r;
}

CompanionReply Companion::continueSong(Lang lang, size_t from, Performance perf) {
    const Song& s = songs(lang_)[song_];
    for (size_t i = from; i < s.lines.size(); ++i) {
        const std::vector<Note> line = songLine(s, i);
        if (echo_ || hasGap(line)) {
            perf.push_back(sing(s, echo_ ? line : beforeGap(line)));
            line_ = i;
            game_ = Game::Song;
            CompanionReply r;
            r.say = textOf(perf);
            r.perform = std::move(perf);
            r.expectAnswer = true;
            r.answerWaitMs = gapWaitMs();
            r.handsFree = handsFree_;
            r.handsFreeStartMs = handsFree_ ? gapStartMs(s) : 0;
            r.show = CompanionReply::Show::Caption;
            r.caption = s.title;
            return r;
        }
        perf.push_back(sing(s, line));
    }
    return songDone(lang, std::move(perf), t(lang, "Ура! Мы спели!", "Hooray! We sang it!") + " ");
}

CompanionReply Companion::startSong(const SongRequest& req, Lang lang, const std::string& lead) {
    lastSong_ = req;
    lang_ = lang;
    lastGame_ = Game::Song;
    songSilences_ = 0;
    int idx = -1;
    switch (req.ask) {
        case SongAsk::Lullaby: idx = pickSong(lang, kSongLullaby); break;
        case SongAsk::Birthday: idx = pickSong(lang, kSongBirthday); break;
        case SongAsk::NameSong: idx = pickSong(lang, kSongName); break;
        case SongAsk::Echo: idx = pickSong(lang, kSongEcho); break;
        case SongAsk::Title: idx = req.song; break;
        default: idx = pickSong(lang, req.together && handsFree_ ? kSongGaps : kSongGaps | kSongEcho); break;
    }
    if (idx < 0 || static_cast<size_t>(idx) >= songs(lang).size()) {
        game_ = Game::None;
        CompanionReply r;
        r.say = lead + t(lang, "Такой песенки я пока не знаю.", "I don't know that song yet.");
        return r;
    }
    song_ = static_cast<size_t>(idx);
    source_ = itemId(lang, song_);
    const Song& s = songs(lang)[song_];
    Performance perf;

    if (s.uses & kSongLullaby) {
        perf.push_back(speakPart(lead + t(lang, "Спою тебе колыбельную. Закрывай глазки.",
                                          "Here's a sleepy song for you. Close your eyes.")));
        perf.push_back(sing(s, allNotes(s, ""), 0.6f));
        perf.push_back(speakPart(t(lang, "Сладких снов...", "Sweet dreams...")));
        game_ = Game::None;
        CompanionReply r;
        r.say = textOf(perf);
        r.perform = std::move(perf);
        r.show = CompanionReply::Show::Caption;
        r.caption = s.title;
        r.source = source_;
        return r;
    }
    if (s.uses & (kSongBirthday | kSongName)) {
        std::string who = req.forWhom.empty() ? childName_ : req.forWhom;
        if (who.empty()) who = t(lang, "дружок", "friend");
        const bool birthday = (s.uses & kSongBirthday) != 0;
        std::string intro;
        if (!birthday) intro = t(lang, "Песенка про тебя!", "A song about you!");
        else if (!req.forWhomTo.empty())
            intro = t(lang, "Споём песенку " + req.forWhomTo + "!", "Let's sing it for " + req.forWhomTo + "!");
        else intro = t(lang, "Это песенка для тебя, " + who + "!", "This song is for you, " + who + "!");
        perf.push_back(speakPart(lead + intro));
        perf.push_back(sing(s, allNotes(s, who)));
        CompanionReply r = songDone(lang, std::move(perf),
                                    birthday ? t(lang, "С днём рождения, " + who + "! ", "Happy birthday, " + who + "! ")
                                             : t(lang, "Это была песенка про тебя, " + who + "! ",
                                                 "That was your song, " + who + "! "));
        r.caption = who;
        r.source = source_;
        return r;
    }
    if (req.together && handsFree_ && togetherWorks_) {
        // ADR 0009 step 2: the whole song at once; the toy turns its voice
        // down while the child sings and comes back in when they stop.
        perf.push_back(speakPart(lead + t(lang, std::string("Давай споём вместе ") + s.title +
                                                    "! Я начну, а ты подпевай. Забудешь слова — я помогу.",
                                          std::string("Let's sing ") + s.title +
                                              " together! I'll start, you sing along. If you forget the words, I'll help.")));
        std::vector<Note> all = allNotes(s, "");
        perf.push_back(togetherPart(std::move(all), s.bpm, s.transpose));
        CompanionReply r = songDone(lang, std::move(perf), t(lang, "Как здорово мы спели вместе! ", "We sang it together, hooray! "));
        r.source = source_;
        return r;
    }
    echo_ = (s.uses & kSongEcho) != 0;
    perf.push_back(speakPart(
        lead + (echo_ ? t(lang, std::string("Споём ") + s.title + "! Я спою, а ты повторяй за мной!",
                          std::string("Let's sing ") + s.title + "! I sing a bit, you sing it back!")
                      : t(lang, std::string("Споём ") + s.title + "! Я пою, а ты допевай слово в конце строчки.",
                          std::string("Let's sing ") + s.title + "! I sing, you finish the line.")) +
        (band_ == AgeBand::Two || handsFree_ ? "" : t(lang, " Сожми лапку, когда поёшь.", " Squeeze my paw when you sing."))));
    CompanionReply r = continueSong(lang, 0, std::move(perf));
    r.source = source_;
    return r;
}

bool Companion::inSong(const std::string& utterance) const {
    if (game_ != Game::Song) return false;
    const Song& s = songs(lang_)[song_];
    std::vector<std::string> sung;
    for (size_t i = 0; i < s.lines.size(); ++i)
        for (const auto& w : words(lyrics(songLine(s, i)))) sung.push_back(w);
    const auto ws = words(utterance);
    return std::all_of(ws.begin(), ws.end(), [&sung](const std::string& w) { return std::find(sung.begin(), sung.end(), w) != sung.end(); });
}

std::optional<CompanionReply> Companion::songTurn(const std::string& utterance, const Understanding* u, Lang lang) {
    songSilences_ = 0;
    const Song& s = songs(lang_)[song_];
    Performance perf;
    if (echo_) {
        // Every other line, a word of praise; the song keeps moving.
        if (line_ % 2 == 1) perf.push_back(speakPart(t(lang, "Здорово!", "Great!")));
    } else {
        const std::vector<Note> line = songLine(s, line_);
        (void)u;  // sung words are judged by the rules: the model is not asked about gaps
        // The words, or the core heard singing: never judged further (ADR 0009).
        const bool sang = sangGap(utterance, line) || heardSinging_;
        if (sang) perf.push_back(speakPart(t(lang, "Да!", "Yes!")));
        else perf.push_back(sing(s, gapOf(line)));
    }
    CompanionReply r = continueSong(lang, line_ + 1, std::move(perf));
    r.source = source_;
    return r;
}

CompanionReply Companion::songNoAnswer(Lang lang) {
    const Song& s = songs(lang_)[song_];
    Performance perf;
    if (++songSilences_ >= 3) {
        // Nobody is singing along: finish the song alone, gently.
        std::vector<Note> rest;
        if (!echo_) rest = gapOf(songLine(s, line_));
        for (size_t i = line_ + 1; i < s.lines.size(); ++i) {
            std::vector<Note> l = songLine(s, i);
            for (Note& n : l) n.gap = false;
            rest.insert(rest.end(), l.begin(), l.end());
        }
        if (!rest.empty()) perf.push_back(sing(s, rest));
        perf.push_back(speakPart(t(lang, "Сожми мне лапку, когда захочешь ещё попеть!",
                                   "Squeeze my paw when you want to sing again!")));
        game_ = Game::None;
        songSilences_ = 0;
        CompanionReply r;
        r.say = textOf(perf);
        r.perform = std::move(perf);
        r.source = source_;
        return r;
    }
    if (!echo_) perf.push_back(sing(s, gapOf(songLine(s, line_))));
    CompanionReply r = continueSong(lang, line_ + 1, std::move(perf));
    r.source = source_;
    return r;
}

CompanionReply Companion::startTune(Lang lang, const std::string& lead) {
    lang_ = lang;
    lastGame_ = Game::Tune;
    const int idx = pickSong(lang, kSongGuess);
    if (idx < 0) {
        game_ = Game::None;
        CompanionReply r;
        r.say = lead + t(lang, "Ой, мелодии куда-то потерялись!", "Oops, my tunes got lost!");
        return r;
    }
    song_ = static_cast<size_t>(idx);
    source_ = itemId(lang, song_);
    tries_ = 0;
    game_ = Game::Tune;
    const Song& s = songs(lang)[song_];
    // The first two lines; an echo song sings each line twice.
    std::vector<Note> tune;
    for (size_t i = 0; i < 2 && i < s.lines.size(); ++i)
        for (int k = 0; k < ((s.uses & kSongEcho) ? 2 : 1); ++k) {
            const auto l = songLine(s, i);
            tune.insert(tune.end(), l.begin(), l.end());
        }
    Performance perf{speakPart(lead + t(lang, "Слушай мелодию!", "Listen to this tune!")),
                     humPart(tune, s.bpm, s.transpose),
                     speakPart(t(lang, "Что это за песенка?", "Which song is it?"))};
    CompanionReply r;
    r.say = textOf(perf);
    r.perform = std::move(perf);
    r.expectAnswer = true;
    r.show = CompanionReply::Show::Caption;
    r.caption = "?";
    r.source = source_;
    return r;
}

std::optional<CompanionReply> Companion::tuneTurn(const std::string& utterance, const Understanding* u, Lang lang,
                                                  const Well& well) {
    const Song& s = songs(lang_)[song_];
    const int named = songNamed(utterance, lang_);
    const bool right = (u && u->correct) ? *u->correct : named == static_cast<int>(song_);
    std::vector<Note> first = songLine(s, 0);
    for (Note& n : first) n.gap = false;
    if (right) {
        Performance perf{speakPart(t(lang, "Да! Это ", "Yes! It's ") + s.title + "! " + well()), sing(s, first)};
        CompanionReply r = askMore(lang, "", Game::Tune);
        perf.push_back(speakPart(r.say));
        r.say = textOf(perf);
        r.perform = std::move(perf);
        r.show = CompanionReply::Show::Celebrate;
        r.caption = s.title;
        r.source = source_;
        return r;
    }
    // Talking about something else: let free talk answer, keep the tune.
    if (u && !u->correct && named < 0 && !givesUp(utterance) && u->intent == Intent::Chat) return std::nullopt;
    if (givesUp(utterance) || ++tries_ >= 2) {
        Performance perf{speakPart(t(lang, "Это ", "It's ") + s.title + t(lang, "! Слушай:", "! Listen:")),
                         sing(s, first)};
        CompanionReply r = askMore(lang, "", Game::Tune);
        perf.push_back(speakPart(r.say));
        r.say = textOf(perf);
        r.perform = std::move(perf);
        r.show = CompanionReply::Show::Caption;
        r.caption = s.title;
        r.source = source_;
        return r;
    }
    Performance perf{speakPart(t(lang, "Нет, другая. Вот подсказка:", "Not that one. Here's a hint:")),
                     sing(s, firstWords(first)), speakPart(t(lang, "Что за песенка?", "Which song is it?"))};
    CompanionReply r;
    r.say = textOf(perf);
    r.perform = std::move(perf);
    r.expectAnswer = true;
    r.source = source_;
    return r;
}

// «Замри» / freeze: one sung line of a dance song, then the freeze call.
CompanionReply Companion::freezeItem(Lang lang, const std::string& lead) {
    const WordItem& it = wordItems(*word_, lang_)[item_];
    const auto& list = songs(lang_);
    if (!danceSong_ || danceLine_ >= list[song_].lines.size()) {
        std::vector<size_t> ok;
        for (size_t i = 0; i < list.size(); ++i) {
            const uint8_t u = list[i].uses;
            if (!(u & (kSongGaps | kSongEcho)) || (u & (kSongLullaby | kSongBirthday | kSongName))) continue;
            if (blocked_.count(itemId(lang_, i)) || !fits(band_, list[i].minAge, list[i].maxAge)) continue;
            if (danceSong_ && i == song_ && ok.size() + 1 < list.size()) continue;
            ok.push_back(i);
        }
        danceSong_ = !ok.empty();
        if (danceSong_) song_ = ok[next(static_cast<uint32_t>(ok.size()))];
        danceLine_ = 0;
    }
    Performance perf;
    if (!lead.empty()) perf.push_back(speakPart(lead));
    if (danceSong_) {
        const Song& s = list[song_];
        std::vector<Note> line = songLine(s, danceLine_++);
        for (Note& n : line) n.gap = false;
        perf.push_back(sing(s, line));
    } else {
        perf.push_back(speakPart(t(lang, "Ля-ля-ля, танцуем!", "La-la-la, let's dance!")));
    }
    perf.push_back(speakPart(it.prompt));
    CompanionReply r;
    r.say = textOf(perf);
    r.perform = std::move(perf);
    r.expectAnswer = true;
    r.answerWaitMs = 3000;
    r.show = CompanionReply::Show::Caption;
    r.caption = t(lang, "Замри!", "Freeze!");
    source_ = std::string(word_->id) + "." + toString(lang_) + "." + std::to_string(item_);
    return r;
}

}  // namespace toy::brain
