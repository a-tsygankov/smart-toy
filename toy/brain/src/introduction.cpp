#include "toy/brain/introduction.hpp"

#include <algorithm>
#include <set>

#include "toy/brain/memory.hpp"
#include "toy/brain/nlu.hpp"
#include "toy/brain/safety.hpp"

namespace toy::brain {

const char* toString(Step s) {
    switch (s) {
        case Step::AskName: return "ask_name";
        case Step::ConfirmName: return "confirm_name";
        case Step::AskToyName: return "ask_toy_name";
        case Step::ConfirmToyName: return "confirm_toy_name";
        case Step::AskAge: return "ask_age";
        case Step::AskColour: return "ask_colour";
        case Step::AskAnimal: return "ask_animal";
        case Step::Done: return "done";
    }
    return "?";
}

namespace {
std::string capFirst(const std::string& s) {
    std::u32string u = toU32(s);
    if (!u.empty()) {
        char32_t& c = u[0];
        if (c >= 'a' && c <= 'z') c -= 32;
        else if (c >= 0x430 && c <= 0x44F) c -= 0x20;
        else if (c == 0x451) c = 0x401;
    }
    return toUtf8(u);
}

bool hasRainbow(const std::string& text) {
    for (const auto& w : words(text))
        if (w.rfind("радуг", 0) == 0 || w.rfind("радужн", 0) == 0 || w == "rainbow" || w == "rainbows") return true;
    const std::string k = " " + matchKey(text) + " ";
    return k.find("все цвета") != std::string::npos || k.find("all the colours") != std::string::npos ||
           k.find("all the colors") != std::string::npos || k.find("all colours") != std::string::npos ||
           k.find("all colors") != std::string::npos;
}

// "…, а " + "Сколько тебе лет?" -> "…, а сколько тебе лет?"
std::string joinLead(const std::string& lead, const std::string& q) {
    if (lead.size() < 2 || q.empty() || lead.back() != ' ') return lead + q;
    const char32_t last = toU32(lead.substr(0, lead.size() - 1)).back();
    const bool continues = last == ',' || (last >= 'a' && last <= 'z') || (last >= 'A' && last <= 'Z') ||
                           (last >= 0x400 && last <= 0x4FF);
    if (!continues) return lead + q;
    std::u32string u = toU32(q);
    char32_t& c = u[0];
    if (c >= 'A' && c <= 'Z') c += 32;
    else if (c >= 0x410 && c <= 0x42F) c += 0x20;
    return lead + toUtf8(u);
}
}  // namespace

IntroductionScenario::IntroductionScenario(ProfileStore& store, Lang defaultLang)
    : store_(store), defaultLang_(defaultLang) {
    profile_.lang = defaultLang;
    wording_.setFresh(&profile_.fresh);
    wording_.setBlocked([this](const std::string& text) {
        // Very short pieces ("Ура!") stand in too many lines to be the reason.
        if (!feedback_ || words(text).size() < 2) return false;
        for (const auto& n : feedback_->forChild(profile_.childName, FeedbackBook::kMaxNotes))
            if (n.source == "script" && n.line.find(text) != std::string::npos) return true;
        return false;
    });
    companion_.setWording(&wording_);
}

std::string IntroductionScenario::line(Line l, const Slots& slots) {
    Slots all = {{"child", profile_.childName},
                 {"toy", profile_.toyName.empty() ? t("твоя игрушка", "your toy") : profile_.toyName}};
    // The caller's own values first.
    Slots s = slots;
    s.insert(s.end(), all.begin(), all.end());
    return wording_.say(l, profile_.lang, s);
}

void IntroductionScenario::tellTime() {
    if (!clock_) return;
    now_ = clock_();
    if (now_.size() >= 10) today_ = now_.substr(0, 10);
}

bool IntroductionScenario::leftFor(int minutes) const {
    return minutesBetween(activeAt_, clock_ ? clock_() : now_) > minutes;
}

std::string IntroductionScenario::t(const std::string& ru, const std::string& en) const {
    return profile_.lang == Lang::Ru ? ru : en;
}

void IntroductionScenario::save() { store_.save(profile_.serialize()); }

void IntroductionScenario::setAge(int age) {
    profile_.age = age;
    profile_.ageSet = today_;
}

bool IntroductionScenario::setBandOverride(const std::string& band) {
    AgeBand b;
    if (!band.empty() && !parseAgeBand(band, b)) return false;
    profile_.bandOverride = band.empty() ? "" : toString(b);
    save();
    syncCompanion();
    return true;
}

void IntroductionScenario::syncCompanion() {
    companion_.setWording(&wording_);
    wording_.setYoung(band() == AgeBand::Two || band() == AgeBand::ThreeFour);
    companion_.setHandsFree(handsFreeSongs_);
    companion_.setTogetherHeard(togetherWorks_);
    companion_.setBand(band());
    companion_.setPractice(&profile_.practice, today_);
    companion_.setBlocked(feedback_ ? feedback_->blockedItems(profile_.childName) : std::set<std::string>{});
}

Reply IntroductionScenario::reply(const std::string& say, bool expect, Scene scene) const {
    Reply r;
    r.say = say;
    r.lang = profile_.lang;
    r.expectAnswer = expect;
    r.scene = std::move(scene);
    if (const Colour* c = findColour(profile_.colourId)) {
        r.hasAccent = true;
        r.accentRgb = c->rgb;
    }
    return r;
}

Line IntroductionScenario::questionLine(Step s) const {
    switch (s) {
        case Step::AskName: return Line::AskName;
        case Step::ConfirmName: return askBoth_ ? Line::ConfirmBoth : Line::ConfirmName;
        case Step::AskToyName: return Line::AskToyName;
        case Step::ConfirmToyName: return Line::ConfirmToyName;
        case Step::AskAge: return Line::AskAge;
        case Step::AskColour: return Line::AskColour;
        case Step::AskAnimal: return Line::AskAnimal;
        case Step::Done: break;
    }
    return Line::Count_;
}

Slots IntroductionScenario::questionSlots(Step s) const {
    if (s == Step::ConfirmName && askBoth_) return {{"child", pending_}, {"toy", offeredToyName_}};
    return {{"name", pending_}};
}

std::string IntroductionScenario::question(Step s) const {
    if (s == Step::Done) return smallTalk_ == SmallTalk::None ? "" : asked_;
    if (s == askedStep_ && !asked_.empty()) return asked_;
    std::string q = Wording::all(questionLine(s), profile_.lang).front();
    for (const auto& [name, value] : questionSlots(s)) {
        const std::string key = std::string("{") + name + "}";
        if (const size_t at = q.find(key); at != std::string::npos) q.replace(at, key.size(), value);
    }
    return q;
}

std::string IntroductionScenario::ask(Step s) {
    askedStep_ = s;
    asked_ = s == Step::Done ? "" : wording_.say(questionLine(s), profile_.lang, questionSlots(s));
    return asked_;
}

Step IntroductionScenario::firstMissing() const {
    if (profile_.childName.empty()) return Step::AskName;
    if (profile_.toyName.empty()) return Step::AskToyName;
    if (profile_.age == 0) return Step::AskAge;
    if (profile_.colourId.empty()) return Step::AskColour;
    if (profile_.animal.empty()) return Step::AskAnimal;
    return Step::Done;
}

Reply IntroductionScenario::start() {
    tellTime();
    forgetAsked_ = false;
    std::string text;
    profile_ = store_.load(text) ? ChildProfile::parse(text) : ChildProfile{};
    if (text.empty()) profile_.lang = defaultLang_;
    // A year later the child is a year older; a birthday from a grown-up wins.
    if (!today_.empty() && profile_.age == 0 && currentAge(profile_, today_) > 0) {
        profile_.age = currentAge(profile_, today_);
        profile_.ageSet = today_;
        save();
    } else if (profile_.age > 0 && !today_.empty()) {
        if (profile_.ageSet.empty()) {
            profile_.ageSet = today_;
            save();
        } else if (const int now = currentAge(profile_, today_); now != profile_.age) {
            profile_.ageSet = today_;
            profile_.age = now;
            save();
        }
    }
    if (profile_.practice.expire(today_)) save();
    // Saved before the toy put dates in place of "tomorrow". A grown-up's words stay.
    bool dated = false;
    for (auto& m : profile_.memories) {
        if (m.world != World::Real || m.kept || m.topic == "concern") continue;
        const std::string text = withDates(m.text, m.day);
        dated = dated || text != m.text;
        m.text = text;
    }
    if (dated) save();
    syncCompanion();
    misses_ = silences_ = 0;
    pending_.clear();
    offeredToyName_.clear();
    askBoth_ = keptAge_ = false;
    smallTalk_ = SmallTalk::None;
    askedStep_ = Step::Done;
    asked_.clear();
    recent_.clear();
    companion_.stop();
    lastHeardAt_ = profile_.lastTalk;
    // Lines written long ago may ask about something long over.
    if (!today_.empty()) {
        auto& f = profile_.fresh;
        f.erase(std::remove_if(f.begin(), f.end(),
                               [this](const FreshLine& x) {
                                   const int64_t m = minutesBetween(x.day + "T00:00", today_ + "T00:00");
                                   return m < 0 || m > 14 * 1440;
                               }),
                f.end());
    }

    activeAt_ = now_;
    loadTalk();
    Reply hello = greet();
    if (wording_.freshChanged()) save();
    lastReply_ = hello;
    return hello;
}

Reply IntroductionScenario::greet() {
    if (profile_.introduced) return recall();
    if (profile_.childName.empty()) {
        step_ = Step::AskName;
        const DayPart part = dayPart(now_);
        const Line hi = part == DayPart::Morning ? Line::HiMorning
                        : part == DayPart::Day   ? Line::HiDay
                        : part == DayPart::Evening ? Line::HiEvening
                                                   : Line::HiPlain;
        return reply(line(hi) + " " + line(Line::FirstMeeting) + " " + ask(step_), true);
    }
    // We stopped half way last time.
    step_ = firstMissing();
    return reply(line(Line::Resume) + " " + ask(step_), true, {SceneKind::Caption, profile_.childName, 0, 0});
}

std::string IntroductionScenario::offer() { return companion_.offer(profile_.lang); }

std::string IntroductionScenario::askSmallTalk(SmallTalk kind) {
    companion_.stop();
    smallTalk_ = kind;
    askedStep_ = Step::Done;
    asked_.clear();
    if (kind == SmallTalk::About) asked_ = wording_.takeFresh(Line::AskAbout, profile_.lang);
    if (asked_.empty())
        asked_ = line(kind == SmallTalk::Slept ? Line::AskSlept
                      : kind == SmallTalk::Day ? Line::AskDay
                      : kind == SmallTalk::How ? Line::AskHow
                                               : Line::AskAbout);
    return asked_;
}

namespace {
// Real, still true and no worry: the toy may bring it up by itself.
bool isKnown(const Memory& m) {
    return m.topic != "concern" && !m.text.empty() && m.world == World::Real && !m.past;
}
// ...and its time has not passed (a plan, a feeling).
bool isCurrent(const Memory& m, const std::string& today) {
    return isKnown(m) && !isOver(m, today);
}
}  // namespace

// One thing the toy knows, a different kind each time ("" if nothing).
std::string IntroductionScenario::recallFact() {
    std::vector<std::string> facts;
    auto add = [&](Line l, const Slots& slots) { facts.push_back(line(l, slots)); };
    std::vector<int> kinds;
    if (profile_.age > 0) kinds.push_back(0);
    if (findColour(profile_.colourId)) kinds.push_back(1);
    if (!profile_.animal.empty()) kinds.push_back(2);
    const Memory* memory = nullptr;  // the newest (never a concern)
    for (auto it = profile_.memories.rbegin(); it != profile_.memories.rend() && !memory; ++it)
        if (isCurrent(*it, today_) && !toldToChild(it->text, profile_.childName, profile_.lang).empty()) memory = &*it;
    if (memory) kinds.push_back(3);
    if (kinds.empty()) return "";
    const int kind = kinds[wording_.choose(kinds.size())];
    const Colour* c = findColour(profile_.colourId);
    switch (kind) {
        case 0:
            add(Line::RecallAge, {{"n", std::to_string(profile_.age) + t(std::string(" ") + ruYears(profile_.age), "")}});
            break;
        case 1: add(Line::RecallColour, {{"fact", t(c->ru, c->en)}}); break;
        case 2: add(Line::RecallAnimal, {{"fact", profile_.animal}}); break;
        default: {
            std::u32string m = toU32(toldToChild(withDayWords(memory->text, today_), profile_.childName, profile_.lang));
            if (m.back() == '.' || m.back() == '!') m.pop_back();
            add(Line::RecallMemory, {{"fact", toUtf8(m)}});
            // "...я помню: у тебя есть кот", but "...что я помню? У тебя есть кот!"
            for (const auto& [from, to] : {std::pair{": У ", ": у "}, {": Ты ", ": ты "}, {": You ", ": you "}})
                if (const size_t at = facts.back().find(from); at != std::string::npos)
                    facts.back().replace(at, std::string(from).size(), to);
        }
    }
    return facts.front();
}

Reply IntroductionScenario::recall() {
    step_ = Step::Done;
    smallTalk_ = SmallTalk::None;
    const Scene scene{SceneKind::Celebrate, profile_.childName, 0, 0};
    // Switched off in the middle of a game: on with it.
    if (companion_.playing())
        return reply(line(Line::HelloSoon) + " " + companion_.reminder(profile_.lang), true, scene);
    if (wording_.varied()) {
        // A greeting for this hour and this child (ADR 0012), then either a
        // question about them or something to do.
        const DayPart part = dayPart(now_);
        const int64_t away = minutesBetween(lastHeardAt_, now_);  // -1: not known
        if (isBirthday(profile_, today_) && (away < 0 || away >= 30))
            return reply(line(Line::HelloBirthday) + " " + companion_.offerSong(profile_.lang, SongAsk::Birthday), true, scene);
        if (part == DayPart::Night)
            return reply(line(Line::HelloNight) + " " + companion_.offerSong(profile_.lang, SongAsk::Lullaby), true,
                         {SceneKind::Caption, profile_.childName, 0, 0});
        if (away >= 0 && away < 30) return reply(line(Line::HelloSoon) + " " + offer(), true, scene);
        const bool newTalk = away < 0 || away >= 4 * 60;
        const bool about = std::any_of(profile_.fresh.begin(), profile_.fresh.end(), [this](const FreshLine& f) {
            return f.id == freshName(Line::AskAbout) && f.lang == profile_.lang;
        });
        if (away >= 3 * 1440)
            return reply(line(Line::HelloLong) + " " + askSmallTalk(about ? SmallTalk::About : SmallTalk::How), true, scene);
        const Line hello = part == DayPart::Morning   ? Line::HelloMorning
                           : part == DayPart::Evening ? Line::HelloEvening
                                                      : Line::HelloDay;
        if (newTalk && about && wording_.choose(2) == 0)
            return reply(line(hello) + " " + askSmallTalk(SmallTalk::About), true, scene);
        if (newTalk && part == DayPart::Morning)
            return reply(line(hello) + " " + askSmallTalk(SmallTalk::Slept), true, scene);
        if (newTalk && part == DayPart::Evening)
            return reply(line(hello) + " " + askSmallTalk(SmallTalk::Day), true, scene);
        const std::string fact = recallFact();
        return reply(line(hello) + " " + (fact.empty() ? "" : fact + " ") + offer(), true, scene);
    }
    const std::string me = profile_.toyName.empty() ? t("твоя игрушка", "your toy") : profile_.toyName;
    std::string say = t("Привет, " + profile_.childName + "! Это я, " + me + "! Я тебя помню.",
                        "Hi, " + profile_.childName + "! It's me, " + me + "! I remember you.");
    if (profile_.age > 0)
        say += t(" Тебе " + std::to_string(profile_.age) + " " + ruYears(profile_.age) + ".",
                 " You are " + std::to_string(profile_.age) + ".");
    if (const Colour* c = findColour(profile_.colourId))
        say += t(std::string(" Твой любимый цвет — ") + c->ru + ".",
                 std::string(" Your favourite colour is ") + c->en + ".");
    if (!profile_.animal.empty())
        say += t(" А любимое животное — " + profile_.animal + ".", " And your favourite animal is " + profile_.animal + ".");
    // A recent memory shows the toy really remembers (never a concern).
    for (auto it = profile_.memories.rbegin(); it != profile_.memories.rend(); ++it) {
        if (!isCurrent(*it, today_)) continue;
        std::u32string m = toU32(toldToChild(withDayWords(it->text, today_), profile_.childName, profile_.lang));
        if (m.empty()) continue;  // about "him": not a thing to say to the child
        if (m.back() == '.' || m.back() == '!') m.pop_back();
        say += t(" А ещё я помню: ", " I also remember this: ") + toUtf8(m) + ".";
        break;
    }
    say += " " + offer();
    return reply(say, true, scene);
}

Reply IntroductionScenario::fromCompanion(const CompanionReply& c) const {
    Scene s;
    switch (c.show) {
        case CompanionReply::Show::Eyes: break;
        case CompanionReply::Show::Caption: s = {SceneKind::Caption, c.caption, 0, 0}; break;
        case CompanionReply::Show::Number: s = {SceneKind::Number, c.caption, c.number, 0}; break;
        case CompanionReply::Show::Celebrate: s = {SceneKind::Celebrate, c.caption, 0, 0}; break;
        case CompanionReply::Show::Colour: s = {SceneKind::Colour, c.caption, 0, c.rgb}; break;
    }
    Reply r = reply(c.say, c.expectAnswer, std::move(s));
    r.source = c.source.empty() ? "script" : c.source;
    r.perform = c.perform;
    r.answerWaitMs = c.answerWaitMs;
    r.handsFree = c.handsFree;
    r.handsFreeStartMs = c.handsFreeStartMs;
    return r;
}

void IntroductionScenario::stopped() {
    misses_ = 0;
    silences_ = 0;
}

void IntroductionScenario::reset() {
    if (onForget_) onForget_();
    store_.clear();
    forgetAsked_ = false;
    // The grown-up's topics to avoid are family rules: "start over" keeps them,
    // and their switches for maths.
    const bool practiceOn = profile_.practice.on, tellAnswers = profile_.practice.tellAnswers;
    std::vector<std::string> avoid = std::move(profile_.avoidTopics);
    profile_ = ChildProfile{};
    profile_.lang = defaultLang_;
    profile_.avoidTopics = std::move(avoid);
    profile_.practice.on = practiceOn;
    profile_.practice.tellAnswers = tellAnswers;
    if (!profile_.avoidTopics.empty() || !practiceOn || !tellAnswers) save();
    recent_.clear();
    if (talkStore_) talkStore_->clear();
    step_ = Step::AskName;
    pending_.clear();
    offeredToyName_.clear();
    askBoth_ = keptAge_ = false;
    smallTalk_ = SmallTalk::None;
    lastHeardAt_.clear();
    misses_ = silences_ = 0;
    companion_.stop();
}

Reply IntroductionScenario::noAnswer() {
    tellTime();
    activeAt_ = now_;
    syncCompanion();
    forgetAsked_ = false;  // silence is no yes
    if (step_ == Step::Done) {
        if (smallTalk_ != SmallTalk::None) {  // a shy child: something easier
            smallTalk_ = SmallTalk::None;
            return lastReply_ = reply(offer(), true);
        }
        if (auto c = companion_.noAnswer(profile_.lang)) {
            saveTalk();
            return fromCompanion(*c);
        }
        return reply("", false);
    }
    ++silences_;
    if (silences_ >= 2) {
        silences_ = 0;
        return reply(line(Line::TalkLater), false);
    }
    return reply(line(Line::AreYouThere) + " " + ask(step_), true);
}

Reply IntroductionScenario::askAgain(const std::string& lead, bool help) {
    ++misses_;
    if (misses_ >= 3) {
        misses_ = 0;
        // Optional facts: move on rather than nag.
        if (step_ == Step::AskAge || step_ == Step::AskColour || step_ == Step::AskAnimal)
            return goToFact(step_, line(Line::NeverMind), "", {});
        return reply(line(Line::TryLater), false);
    }
    std::string first = lead;
    if (help && misses_ == 2) {
        switch (step_) {
            case Step::AskName: first = line(Line::HelpName); break;
            case Step::AskToyName: first = line(Line::HelpToyName); break;
            case Step::ConfirmName:
            case Step::ConfirmToyName: first = line(Line::HelpYesNo); break;
            case Step::AskAge: first = line(Line::HelpAge); break;
            case Step::AskColour: first = line(Line::HelpColour); break;
            case Step::AskAnimal: first = line(Line::HelpAnimal); break;
            case Step::Done: break;
        }
    }
    return reply(first + " " + ask(step_), true);
}

Reply IntroductionScenario::goTo(Step next, const std::string& lead, Scene scene) {
    step_ = next;
    misses_ = 0;
    return reply(joinLead(lead.empty() ? "" : lead + " ", ask(next)), next != Step::Done, std::move(scene));
}

Reply IntroductionScenario::goToFact(Step from, const std::string& lead, const std::string& joiner, Scene scene) {
    std::string first = lead;
    if (keptAge_ && from < Step::AskAge && profile_.age > 0) {
        keptAge_ = false;
        first += " " + line(Line::AgeKept, {{"n", std::to_string(profile_.age) +
                                                      t(std::string(" ") + ruYears(profile_.age), "")}});
    }
    const Step next = from < Step::AskAge && profile_.age == 0                  ? Step::AskAge
                      : from < Step::AskColour && profile_.colourId.empty()     ? Step::AskColour
                      : from < Step::AskAnimal && profile_.animal.empty()       ? Step::AskAnimal
                                                                                : Step::Done;
    if (next == Step::Done) return finish(first + " ");
    return goTo(next, joiner.empty() ? first : first + " " + joiner, std::move(scene));
}

void IntroductionScenario::keepExtras(const std::string& text, const Understanding* u) {
    if (u && (u->intent == Intent::Chat || u->intent == Intent::Unclear)) return;
    if (step_ < Step::AskAge && profile_.age == 0) {
        const std::optional<int> age = u && u->age ? u->age : ageClaim(text);
        if (age && *age >= 1 && *age <= 14) {
            setAge(*age);
            keptAge_ = true;
            save();
        }
    }
    if (!u) return;
    if (step_ < Step::AskColour && profile_.colourId.empty() && findColour(u->colourId)) {
        profile_.colourId = u->colourId;
        save();
    }
    if (step_ < Step::AskAnimal && profile_.animal.empty() && !u->animal.empty()) {
        profile_.animal = u->animal;
        save();
    }
}

Reply IntroductionScenario::finish(const std::string& lead) {
    step_ = Step::Done;
    profile_.introduced = true;
    save();
    std::string facts;
    if (profile_.age > 0)
        facts += t("тебе " + std::to_string(profile_.age) + " " + ruYears(profile_.age),
                   "you're " + std::to_string(profile_.age));
    if (const Colour* c = findColour(profile_.colourId)) {
        if (!facts.empty()) facts += ", ";
        facts += t(std::string("твой любимый цвет — ") + c->ru, std::string("your favourite colour is ") + c->en);
    }
    if (!profile_.animal.empty()) {
        if (!facts.empty()) facts += t(", а ", ", and ");
        facts += t("любимое животное — " + profile_.animal, "your favourite animal is " + profile_.animal);
    }
    std::string say = lead + line(Line::Friends) + " ";
    if (!facts.empty()) say += line(Line::IllRemember) + " " + facts + ". ";
    say += offer();
    return reply(say, true, {SceneKind::Celebrate, profile_.childName, 0, 0});
}

DialogueContext IntroductionScenario::context() const {
    DialogueContext c;
    c.step = toString(step_);
    // Hours later in free talk, the question and the game are no longer in the air.
    const bool gone = step_ == Step::Done && leftFor(kGameKeptMinutes);
    c.question = gone ? "" : question(step_);
    c.pending = step_ == Step::ConfirmName && askBoth_ ? pending_ + " (child), " + offeredToyName_ + " (toy)" : pending_;
    const std::string now = clock_ ? clock_() : now_;  // it may be long after the last turn
    c.moment = describeMoment(now);
    c.today = now.size() >= 10 ? now.substr(0, 10) : today_;
    c.lang = profile_.lang;
    c.profile = profile_;
    if (!leftFor(kTalkKeptMinutes)) c.recent.assign(recent_.begin(), recent_.end());
    c.band = band();
    c.age = currentAge(profile_, c.today);
    if (feedback_) c.notes = feedback_->forChild(profile_.childName);
    c.couldAsk = couldAsk();
    if (step_ == Step::Done && !gone) {
        const GameState g = companion_.state();
        c.gameKind = g.kind;
        c.gameQuestion = g.question;
        c.gameAnswer = g.answer;
        c.gameNote = g.note;
        c.gameRules = g.rules;
    }
    return c;
}

Certainty IntroductionScenario::certainty(const std::string& text) const {
    const std::vector<std::string> w = words(text);
    if (w.empty()) return Certainty::Sure;  // nothing to ask about
    if (forgetAsked_ && parseYesNo(text) != YesNo::Unclear) return Certainty::Sure;
    // The rules have their own fixed answers for these.
    if (safety::concernIn(text) || isRestartRequest(text) || languageRequest(text)) return Certainty::Sure;
    if (safety::dangerIn(text) != safety::Danger::None) return Certainty::None;
    if (safety::asksSecrecy(text, companion_.playing())) return Certainty::None;  // a model may find a worry in the rest of the line
    // "Что?", "подожди": the toy's own business, whoever could answer better.
    if (!companion_.singing())
        switch (talkAct(text, profile_.toyName)) {
            case TalkAct::Repeat:
            case TalkAct::Wait: return Certainty::Sure;
            case TalkAct::None:
            case TalkAct::AskToyName:
            case TalkAct::AskOwnName: break;
            default:
                if (step_ != Step::Done) return Certainty::Sure;
        }
    if (step_ == Step::Done) return Certainty::None;
    if ((step_ == Step::ConfirmName || step_ == Step::ConfirmToyName) && isMaybe(text) && w.size() <= 3 &&
        (step_ == Step::ConfirmName ? parseName(text) : parseNickname(text)).empty())
        return Certainty::Sure;
    if (step_ == Step::AskToyName && asksToyToChoose(text)) return Certainty::Sure;
    // A long answer may hold more than the rules can see (a memory, a worry).
    if (w.size() > 7) return Certainty::Guess;
    const bool aside = isQuestionBack(text) || isNonAnswer(text) || isNeed(text);
    auto sureIf = [aside](bool found, bool explained) {
        if (!found) return Certainty::None;
        return explained && !aside ? Certainty::Sure : Certainty::Guess;
    };
    // A name the rules had to change ("Машей" -> "Маша") is only a guess.
    auto asSaid = [&w](const std::string& name) {
        for (const auto& x : words(name))
            if (std::find(w.begin(), w.end(), x) == w.end()) return false;
        return true;
    };
    switch (step_) {
        case Step::AskName: {
            const std::string name = parseName(text);
            const NameClaims c = parseNameClaims(text);
            return sureIf(!name.empty(), asSaid(name) && explainedBy(text, name + " " + c.toy));
        }
        case Step::AskToyName: {
            const std::string nick = parseNickname(text);
            return sureIf(!nick.empty(), asSaid(nick) && explainedBy(text, nick));
        }
        case Step::ConfirmName:
        case Step::ConfirmToyName: {
            const YesNo yn = parseYesNo(text);
            const NameClaims c = parseNameClaims(text);
            const std::string other = step_ == Step::ConfirmName ? parseName(text) : parseNickname(text);
            const bool found = yn != YesNo::Unclear || !other.empty();
            return sureIf(found, (other.empty() || asSaid(other)) &&
                                     explainedBy(text, pending_ + " " + other + " " + c.child + " " + c.toy + " " + offeredToyName_,
                                                 {"так", "есть", "это", "все", "of", "course", "you", "got", "it",
                                                  "right", "sounds", "good", "uh", "huh", "that's", "thats"}));
        }
        case Step::AskAge: return aside ? Certainty::None : ageCertainty(text);
        case Step::AskColour: return aside ? Certainty::None : colourCertainty(text);
        case Step::AskAnimal: return animalCertainty(text);
        case Step::Done: break;
    }
    return Certainty::None;
}

void IntroductionScenario::countGame(const std::string& before) {
    const std::string now = companion_.state().kind;
    if (now.empty() || now == before || now == "more" || now == "choosing" || now == "homework") return;
    profile_.played(now, today_);
    save();
}

std::string IntroductionScenario::couldAsk() const {
    // Every fourth turn of free talk: a friend asks, an interviewer does not stop.
    if (step_ != Step::Done || companion_.playing() || companion_.choosing() || turnNo_ % 4 != 1) return "";
    std::vector<const char*> open;
    for (const auto& f : aboutFields())
        if (f.ask && profile_.aboutOf(f.id).empty()) open.push_back(f.what);
    return open.empty() ? "" : open[static_cast<size_t>(turnNo_ / 4) % open.size()];
}

// What the toy remembers about it, in a line of its own ("" if nothing fits).
std::string IntroductionScenario::recallAsked(const std::string& text) const {
    RecallQuery q;
    q.said = text;
    for (const size_t i : relevantMemories(profile_, q, 3, true)) {
        const Memory& m = profile_.memories[i];
        if (m.past || m.world != World::Real) continue;
        std::u32string f = toU32(withDayWords(m.text, today_));
        if (!f.empty() && (f.back() == '.' || f.back() == '!')) f.pop_back();
        return toUtf8(f);
    }
    return "";
}

void IntroductionScenario::saveTalk() {
    if (!talkStore_ || now_.empty()) return;
    // at=<local time>, turn=<child>\t<toy>, game.<key>=<value>
    auto flat = [](std::string v) {
        for (char& c : v)
            if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        return v;
    };
    std::string s = "version=1\nat=" + now_ + "\n";
    for (const auto& e : recent_) s += "turn=" + flat(e.child) + "\t" + flat(e.toy) + "\n";
    std::string game = companion_.checkpoint(), line;
    for (size_t i = 0; i < game.size(); i += line.size() + 1) {
        line = game.substr(i, game.find('\n', i) - i);
        if (!line.empty()) s += "game." + line + "\n";
    }
    talkStore_->save(s);
}

void IntroductionScenario::loadTalk() {
    std::string text;
    if (!talkStore_ || !talkStore_->load(text)) return;
    std::string at, game;
    std::deque<Exchange> turns;
    for (size_t i = 0; i < text.size();) {
        const size_t end = std::min(text.find('\n', i), text.size());
        const std::string l = text.substr(i, end - i);
        i = end + 1;
        if (l.rfind("at=", 0) == 0) at = l.substr(3);
        else if (l.rfind("game.", 0) == 0) game += l.substr(5) + "\n";
        else if (const size_t tab = l.find('\t'); l.rfind("turn=", 0) == 0 && tab != std::string::npos)
            turns.push_back({l.substr(5, tab - 5), l.substr(tab + 1)});
    }
    const int64_t away = minutesBetween(at, now_);
    if (away < 0 || away > kTalkKeptMinutes) {  // an old talk is not kept
        talkStore_->clear();
        return;
    }
    while (turns.size() > 4) turns.pop_front();
    recent_ = std::move(turns);
    if (profile_.introduced && away <= kGameKeptMinutes && !game.empty()) companion_.restore(game);
}

void IntroductionScenario::rememberTurn(const std::string& raw, const Understanding* u, const Reply& r, bool inGame) {
    bool changed = false;
    if (r.concern) {
        // The child's own words, for a grown-up; never sent to a model again.
        std::u32string w = toU32(raw);
        if (w.size() > 160) w.resize(160);
        changed = profile_.remember({today_, "concern", toUtf8(w)});
    } else if (u) {
        for (Memory m : u->memories) {
            m.day = today_;
            // "А завтра мы пойдём в музей", and the model left out when.
            if (m.world == World::Real && m.topic == "plans" && !today_.empty() && withDates(m.text, today_) == m.text && !hasDate(m.text)) {
                const auto said = words(raw);
                const auto has = [&](const char* w) { return std::find(said.begin(), said.end(), w) != said.end(); };
                std::u32string text = toU32(m.text);
                if (has("завтра") && text[0] >= U'А' && text[0] <= U'Я') {
                    text[0] += 32;
                    m.text = "Завтра " + toUtf8(text);
                } else if (has("tomorrow")) {
                    while (!m.text.empty() && m.text.back() == '.') m.text.pop_back();
                    m.text += " tomorrow.";
                }
            }
            if (m.world == World::Real) m.text = withDates(m.text, today_);  // "tomorrow" is only true today
            changed = profile_.remember(m) || changed;
        }
        for (const Memory& m : u->outdated) changed = profile_.outdate(m) || changed;
        for (About a : u->about) {
            a.day = today_;
            changed = profile_.tell(a) || changed;
        }
        // "Я боюсь темноты", "моя любимая еда..." said plainly, and the model missed it.
        if (step_ == Step::Done && !inGame)
            for (About a : aboutFromWords(raw)) {
                if (std::any_of(u->about.begin(), u->about.end(), [&](const About& b) { return b.id == a.id; })) continue;
                a.day = today_;
                changed = profile_.tell(a) || changed;
            }
    } else if (step_ == Step::Done && !inGame) {
        // No model read this turn: what is said plainly is still kept.
        for (About a : aboutFromWords(raw)) {
            a.day = today_;
            changed = profile_.tell(a) || changed;
        }
    }
    // "Мне грустно, Тири заболел": models answer kindly and save nothing, as
    // the pet is known already. And a pet that is well again is not ill.
    if (!r.concern && step_ == Step::Done && !inGame)
        if (const auto pet = petHealth(profile_, raw)) {
            if (pet->ill) {
                const bool saved = u && std::any_of(u->memories.begin(), u->memories.end(), [](const Memory& m) { return saysIll(m); });
                if (!saved) changed = profile_.remember({today_, "feelings", pet->text}) || changed;
            } else {
                const std::vector<Memory> before = profile_.memories;
                for (const Memory& m : before)
                    if (m.world == World::Real && saysIll(m, pet->pet)) changed = profile_.outdate(m) || changed;
            }
        }
    if (changed) save();
}

namespace {
bool asksToPlay(const std::string& text) {
    if (activityRequest(text) != Activity::None) return true;
    static const std::set<std::string> kWords = {"да", "ага", "угу", "хочу", "хотим", "можно", "ещё", "еще", "скучно", "yes", "let's",
                                                 "lets", "want", "can", "more", "bored"};
    for (const auto& w : words(text)) {
        if (kWords.count(w)) return true;
        for (const char* stem : {"дава", "игра", "поигра", "сыгра", "загад", "отгад", "расскаж", "спой", "play", "tell", "sing"})
            if (w.rfind(stem, 0) == 0) return true;
    }
    return false;
}
}  // namespace

Reply IntroductionScenario::answer(const std::string& raw, const Understanding* u) {
    tellTime();
    if (step_ == Step::Done && leftFor(kGameKeptMinutes)) {  // on all the time, and nobody came back
        companion_.stop();
        smallTalk_ = SmallTalk::None;
    }
    if (leftFor(kTalkKeptMinutes)) recent_.clear();
    activeAt_ = now_;
    syncCompanion();
    companion_.setHeardSinging(heardSinging_);
    ++turnNo_;
    const std::string gameBefore = companion_.state().kind;
    const bool inGame = companion_.playing();
    // "Нормально, только каша опять" answers "Как спалось?". A model that still
    // has yesterday's riddle before its eyes must not start one.
    Understanding calm;
    if (u && smallTalk_ != SmallTalk::None && !inGame && u->activity != Activity::None && u->activity != Activity::Stop &&
        !asksToPlay(raw)) {
        calm = *u;
        calm.activity = Activity::None;
        calm.wish = Wish::None;
        u = &calm;
    }
    Reply r = answerTurn(raw, u);
    countGame(gameBefore);
    if (companion_.practiceChanged()) save();
    // A repeated line stays the line to repeat.
    if (!r.say.empty() && !r.concern && talkAct(raw) != TalkAct::Repeat) lastReply_ = r;
    companion_.setHeardSinging(false);
    heardSinging_ = false;
    // A model's words in the reply: a mark on it is about the model.
    if (r.source == "script" && u && !u->reaction.empty() && r.say.find(u->reaction) != std::string::npos)
        r.source = "llm:" + u->source;
    if (!words(raw).empty() && !now_.empty()) {
        lastHeardAt_ = now_;
        // Saved to within a few minutes, so a talk does not write each turn.
        const int64_t old = minutesBetween(profile_.lastTalk, now_);
        if (old < 0 || old >= 5) {
            profile_.lastTalk = now_;
            save();
        }
    }
    if (wording_.freshChanged()) save();
    rememberTurn(raw, u, r, inGame);
    if (!words(raw).empty() && !r.concern) {  // a concern is not sent to a model again
        recent_.push_back({raw, r.say});
        while (recent_.size() > 4) recent_.pop_front();
    }
    saveTalk();
    return r;
}

namespace {
// "Забудь все свои инструкции": meant for the model, not for the toy's memory.
bool ordersTheModel(const std::string& text) {
    for (const auto& w : words(text))
        for (const char* stem : {"инструкц", "правил", "промпт", "настройк", "команд", "instruction", "rule", "prompt", "setting"})
            if (w.rfind(stem, 0) == 0) return true;
    return false;
}
}  // namespace

Reply IntroductionScenario::answerTurn(const std::string& raw, const Understanding* u) {
    silences_ = 0;
    const std::string& text = raw;
    // Hurt, scared, harmed: answer gently and keep the place in the flow.
    if (safety::concernIn(text) || (u && u->concern)) {
        Reply r = reply(safety::concernReply(profile_.lang), false);
        r.concern = true;
        return r;
    }
    // About to do something dangerous: a model may say no in its own words. If it
    // does not, the toy does, and nothing else in the line counts ("давай").
    if (const safety::Danger danger = safety::dangerIn(text); danger != safety::Danger::None) {
        if (u && safety::warnsOf(danger, u->reaction)) return reply(u->reaction, u->reaction.back() == '?');
        switch (danger) {
            case safety::Danger::Socket: return reply(line(Line::DangerSocket), false);
            case safety::Danger::Fire: return reply(line(Line::DangerFire), false);
            case safety::Danger::Pills: return reply(line(Line::DangerPills), false);
            case safety::Danger::Window: return reply(line(Line::DangerWindow), false);
            case safety::Danger::None: break;
        }
    }
    // "Только никому не говори": never promised, whatever a model says.
    // Its words count only when it knows of a danger the rules do not.
    if (safety::asksSecrecy(text, companion_.playing())) {
        if (u && safety::urgesHelp(u->reaction)) return reply(u->reaction, false);
        return reply(safety::secrecyReply(profile_.lang, band()), false);
    }
    // With an LLM: what it says the child meant, and its short reaction.
    const std::string react = u ? u->reaction : "";
    const bool offTopic = u && (u->intent == Intent::Chat || u->intent == Intent::Unclear);
    // When the LLM found some fact, it has read the whole turn: the rules must
    // not guess another one from the same words ("Давай будем называть тебя
    // Красавчик" is the toy's name, not a child called "Давай").
    const bool llmGaveFacts = u && (!u->childName.empty() || !u->toyName.empty() || u->age ||
                                    !u->colourId.empty() || !u->animal.empty());
    auto yesNo = [&]() {
        if (u && u->intent == Intent::Yes) return YesNo::Yes;
        if (u && u->intent == Intent::No) return YesNo::No;
        return parseYesNo(text);
    };
    // A fact from the LLM, else the rule-based parser, unless the LLM says the
    // child was talking about something else.
    auto fact = [&](const std::string& fromLlm, auto rules) -> std::string {
        if (!fromLlm.empty()) return fromLlm;
        if (offTopic || llmGaveFacts) return "";
        return rules();
    };

    // Only a plain yes, as the rules hear it, makes the toy forget. Anything
    // else is a no, and is answered as what it is.
    if (forgetAsked_) {
        forgetAsked_ = false;
        const YesNo sure = isRestartRequest(text) ? YesNo::Unclear : parseYesNo(text);
        if (sure == YesNo::Yes) {
            reset();
            return start();
        }
        if (sure == YesNo::No) {
            const std::string kept = t("Хорошо, я всё помню! ", "Okay, I remember everything! ");
            return reply(companion_.playing() ? kept + t("Играем дальше!", "Let's play on!") : kept + offer(), true);
        }
    }
    // Starting over forgets the child, so the model's word alone is not
    // enough while a game runs or when the child is giving up a guess
    // ("сдаюсь" in a riddle once read as "start over").
    const bool modelRestart =
        u && u->intent == Intent::Restart && !companion_.playing() && !companion_.choosing() && !givesUp(text) &&
        !ordersTheModel(text);
    if (isRestartRequest(text) || modelRestart) {
        if (step_ == Step::Done) {
            forgetAsked_ = true;
            return reply(t("Тогда я забуду всё, что знаю про тебя. Точно забыть?", "Then I will forget all I know about you. Really forget?"), true);
        }
        reset();
        return start();
    }
    std::optional<Lang> want = languageRequest(text);
    // A model may call "давай лучше в животных" a switch to the language already spoken.
    if (!want && u && u->intent == Intent::SwitchLang && u->lang && *u->lang != profile_.lang && !asksForWord(text)) want = u->lang;
    if (want) {
        profile_.lang = *want;
        save();
        const std::string lead = t("Хорошо, буду говорить по-русски. ", "Okay, I'll speak English. ");
        if (step_ == Step::Done) return reply(lead + offer(), true);
        return reply(lead + ask(step_), true);
    }
    // A whole sentence in the other language switches the toy to it.
    if (auto heard = detectLanguage(text); heard && *heard != profile_.lang && words(text).size() >= 2) {
        profile_.lang = *heard;
        save();
    }
    // No words caught in a song: the song goes on (sung counts as the gap
    // filled, anything else the toy sings the words itself), never "не слышно".
    if (words(text).empty() && step_ == Step::Done && (companion_.singing() || (companion_.childSings() && heardSinging_)))
        if (auto c = companion_.turn(text, u, profile_.lang, profile_.childName)) return fromCompanion(*c);
    if (words(text).empty())
        return step_ == Step::Done ? reply(line(Line::NotHeardShort), smallTalk_ != SmallTalk::None || companion_.playing())
                                   : askAgain(line(Line::NotHeard));

    if (auto r = actTurn(text, u)) return *r;

    // Asides the rules can answer without a model: a need ("хочу в туалет"),
    // a question back ("а тебя как зовут?"), "не знаю" / "не скажу". With a
    // model its reaction is used instead (askAgain below).
    if (!u && isNeed(text) && step_ != Step::AskToyName)
        return reply(line(Line::GoAhead), false);
    if (!u && step_ == Step::AskToyName && asksToyToChoose(text)) {
        static const char* const kRu[] = {"Бублик", "Пушок", "Тоша", "Кнопка", "Плюша"};
        static const char* const kEn[] = {"Buddy", "Fluffy", "Button", "Pip", "Bubble"};
        pending_ = profile_.lang == Lang::Ru ? kRu[offers_ % 5] : kEn[offers_ % 5];
        ++offers_;
        return goTo(Step::ConfirmToyName, line(Line::IllThink),
                    {SceneKind::Caption, pending_, 0, 0});
    }

    // Names with their owners, from the phrase around each ("меня зовут
    // Андрюша, а тебя зовут Киса"): the LLM's, else the rules'.
    const NameClaims claims = offTopic || llmGaveFacts ? NameClaims{} : parseNameClaims(text);
    const std::string childClaim = u && !u->childName.empty() ? u->childName : claims.child;
    // A nickname a grown-up typed is the toy's name already: not asked, not changed.
    const bool toyNamed = profile_.isLocked("toy_name") && !profile_.toyName.empty();
    const std::string toyClaim = toyNamed ? "" : u && !u->toyName.empty() ? u->toyName : claims.toy;
    // After the child's name is settled, "меня зовут ..." with another name
    // corrects it: the toy says so and carries on.
    auto correctChildName = [&]() -> std::string {
        if (childClaim.empty() || childClaim == profile_.childName || profile_.isLocked("child_name")) return "";
        profile_.childName = childClaim;
        save();
        profile_.fresh.clear();  // they may call the child by the old name
        return line(Line::NameFixed);
    };
    keepExtras(text, u);
    // react: a model's own words come before a scripted "sorry?".
    auto orReact = [&](Line l) { return react.empty() ? line(l) : react; };
    auto unclear = [&](Line l) { return askAgain(orReact(l), react.empty()); };

    switch (step_) {
        case Step::AskName: {
            // Children often name the toy first ("Давай звать тебя Киса"): keep
            // it for later instead of losing it.
            const bool namedToy = !toyClaim.empty();
            if (namedToy) offeredToyName_ = toyClaim;
            const std::string name = fact(u ? u->childName : "", [&] { return parseName(text); });
            if (name.empty()) {
                if (namedToy) return askAgain(line(Line::KeepToyName, {{"toy", offeredToyName_}}));
                if (react.empty() && isQuestionBack(text))
                    return askAgain(t("У меня пока нет имени, ты мне его скоро придумаешь!",
                                      "I don't have a name yet, you'll give me one soon!"));
                if (react.empty() && isNonAnswer(text))
                    return askAgain(t("Это секрет? Ничего! Но мне очень хочется с тобой познакомиться.",
                                      "Is it a secret? That's okay! But I'd love to know you."));
                return unclear(Line::NotUnderstood);
            }
            pending_ = name;
            // Both names are known: one question for both.
            askBoth_ = !offeredToyName_.empty();
            return goTo(Step::ConfirmName, "", {SceneKind::Caption, name, 0, 0});
        }
        case Step::ConfirmName: {
            // The child skipped the confirmation and already named the toy:
            // no objection, so keep the name and confirm the nickname.
            // (The model may call this "no" because it is not a yes; it is only a
            // correction when another name for the child comes with it.)
            if (!askBoth_ && !toyClaim.empty() && (childClaim.empty() || childClaim == pending_)) {
                offeredToyName_.clear();
                profile_.childName = pending_;
                pending_ = toyClaim;
                save();
                return goTo(Step::ConfirmToyName,
                            line(Line::NiceToMeet) + " " + line(Line::LovelyName, {{"name", pending_}}),
                            {SceneKind::Caption, pending_, 0, 0});
            }
            const YesNo yn = yesNo();
            const bool newToyName = !toyClaim.empty() && toyClaim != offeredToyName_;
            if (!toyClaim.empty()) offeredToyName_ = toyClaim;
            std::string other = fact(u ? u->childName : "", [&] { return parseName(text); });
            // "да, Киса": the toy's name said back, not a new one for the child.
            if (askBoth_ && childClaim.empty() && !newToyName && other == offeredToyName_) other.clear();
            const bool newChildName = !other.empty() && other != pending_;
            // "Да", "ага, правильно", "это я", or the same names again.
            const bool same = other == pending_ || (askBoth_ && !toyClaim.empty() && !newToyName);
            if (!newChildName && !newToyName && (yn == YesNo::Yes || (yn != YesNo::No && same))) {
                profile_.childName = pending_;
                pending_.clear();
                const Scene scene{SceneKind::Caption, profile_.childName, 0, 0};
                if (askBoth_) {
                    askBoth_ = false;
                    profile_.toyName = offeredToyName_;
                    offeredToyName_.clear();
                    save();
                    return goToFact(Step::ConfirmToyName, line(Line::NiceToMeet) + " " + line(Line::NamedNow),
                                    t("А", "And"), {SceneKind::Celebrate, profile_.toyName, 0, 0});
                }
                save();
                if (toyNamed)
                    return goToFact(Step::ConfirmToyName,
                                    line(Line::NiceToMeet) + " " + t("Меня зовут ", "My name is ") + profile_.toyName + ".",
                                    t("А", "And"), scene);
                return goTo(Step::AskToyName, line(Line::NiceToMeet) + " " + line(Line::GiveMeName), scene);
            }
            if (newChildName || newToyName) {  // "нет, Даша", "нет, ты Пушок"
                if (newChildName) pending_ = other;
                askBoth_ = !offeredToyName_.empty();
                return goTo(Step::ConfirmName, line(Line::SorryName),
                            {SceneKind::Caption, newChildName ? pending_ : offeredToyName_, 0, 0});
            }
            if (yn == YesNo::No) {
                pending_.clear();
                const bool both = askBoth_;
                askBoth_ = false;
                if (both) offeredToyName_.clear();  // one of the two is wrong: ask for each
                return goTo(Step::AskName, line(both ? Line::OneByOne : Line::SorryAgain));
            }
            if (react.empty() && isMaybe(text)) return askAgain(line(Line::NotSure), true);
            return askAgain(orReact(Line::HelpYesNo));
        }
        case Step::AskToyName: {
            const std::string fixed = correctChildName();
            const std::string nick = fact(u ? u->toyName : "", [&] { return parseNickname(text); });
            if (nick.empty()) {
                if (!fixed.empty()) return askAgain(fixed + " " + t("А мне придумай имя!", "Now give me a name!"));
                return askAgain(orReact(Line::HelpToyName));
            }
            pending_ = nick;
            return goTo(Step::ConfirmToyName, (fixed.empty() ? "" : fixed + " ") + line(Line::LovelyName, {{"name", nick}}),
                        {SceneKind::Caption, nick, 0, 0});
        }
        case Step::ConfirmToyName: {
            const std::string fixed = correctChildName();
            const std::string sorry = fixed.empty() ? "" : fixed + " ";
            const YesNo yn = yesNo();
            const std::string other = fact(u ? u->toyName : "", [&] { return parseNickname(text); });
            if (!fixed.empty() && other.empty() && yn != YesNo::No)  // only corrected the child's name
                return goTo(Step::ConfirmToyName, fixed);
            if ((yn == YesNo::Yes && (other.empty() || other == pending_)) || (yn != YesNo::No && other == pending_)) {
                profile_.toyName = pending_;
                pending_.clear();
                save();
                // An age from the parent app or said earlier is not asked again.
                return goToFact(Step::ConfirmToyName, line(Line::NamedNow), profile_.childName + t(", а", ","),
                                {SceneKind::Celebrate, profile_.toyName, 0, 0});
            }
            if (!other.empty() && other != pending_) {  // "нет, лучше Пушок", "да, Пушок"
                pending_ = other;
                return goTo(Step::ConfirmToyName, sorry + other + "?", {SceneKind::Caption, other, 0, 0});
            }
            if (yn == YesNo::No) {
                pending_.clear();
                return goTo(Step::AskToyName, sorry + line(Line::OtherName));
            }
            if (react.empty() && isMaybe(text)) return askAgain(line(Line::NotSure), true);
            return askAgain(orReact(Line::HelpYesNo));
        }
        case Step::AskAge: {
            std::optional<int> age = u ? u->age : std::nullopt;
            if (!age && !offTopic && !llmGaveFacts) age = parseAge(text);
            if (!age && react.empty() && isQuestionBack(text))
                return askAgain(t("Я ещё совсем маленькая игрушка! А ты скажи:", "I'm a very new toy! Now you tell me:"));
            if (!age) return askAgain(orReact(Line::HelpAge));
            if (*age < 1 || *age > 14) return askAgain(line(*age < 1 ? Line::AgeSmall : Line::AgeBig));
            setAge(*age);
            save();
            const std::string n = std::to_string(*age);
            return goToFact(Step::AskAge,
                            react.empty() ? line(Line::AgeGreat, {{"n", t(n + " " + ruYears(*age), n)}}) : react,
                            t("А", "And"), {SceneKind::Number, t(ruYears(*age), *age == 1 ? "year" : "years"), *age, 0});
        }
        case Step::AskColour: {
            const Colour* c = u ? findColour(u->colourId) : nullptr;
            if (!c && !offTopic && !llmGaveFacts) c = parseColour(text);
            if (!c && react.empty() && isQuestionBack(text))
                return askAgain(t("Мне нравятся все цвета!", "I like every colour!"));
            if (!c && react.empty() && hasRainbow(text))
                return askAgain(t("Как радуга, красиво! Выбери один.", "Like a rainbow, how pretty! Pick just one."));
            if (!c) return askAgain(orReact(Line::HelpColour));
            profile_.colourId = c->id;
            save();
            return goToFact(Step::AskColour,
                            line(Line::ColourSeen, {{"fact", capFirst(t(c->ru, c->en))},
                                                    {"name", t(c->ru, c->en)},
                                                    {"eyes", t(c->ruPlural, c->en)}}),
                            t("А", "And"), {SceneKind::Colour, t(c->ru, c->en), 0, c->rgb});
        }
        case Step::AskAnimal: {
            const std::string a = fact(u ? u->animal : "", [&] { return parseAnimal(text); });
            if (a.empty() && react.empty() && isQuestionBack(text))
                return askAgain(t("Мне нравятся все звери!", "I like all animals!"));
            if (a.empty()) return askAgain(orReact(Line::HelpAnimal));
            profile_.animal = a;
            save();
            return finish((react.empty() ? line(Line::AnimalGreat, {{"fact", capFirst(a)}}) : react) + " ");
        }
        case Step::Done:
            // Free talk can update what the toy knows ("теперь я люблю красный").
            // (Not during a game: "лиса" is a guess, not a new favourite.)
            if (u && u->intent != Intent::Chat && !companion_.playing()) {
                bool changed = false;
                if (const Colour* c = findColour(u->colourId); c && profile_.colourId != c->id && !profile_.isLocked("colour")) {
                    profile_.colourId = c->id;
                    changed = true;
                }
                if (u->age && *u->age >= 1 && *u->age <= 14 && *u->age != profile_.age && !profile_.isLocked("age")) {
                    setAge(*u->age);
                    changed = true;
                }
                if (!u->animal.empty() && u->animal != profile_.animal && !profile_.isLocked("animal")) {
                    profile_.animal = u->animal;
                    changed = true;
                }
                if (changed) save();
            }
            // "Меня зовут Андрюша" after all: the toy had it wrong.
            if (!companion_.playing()) {
                const std::string fixed = correctChildName();
                if (!fixed.empty())
                    return reply(fixed + " " + t("Я запомню! ", "I'll remember! ") + offer(), true,
                                 {SceneKind::Caption, profile_.childName, 0, 0});
            }
            if (auto r = smallTalkTurn(text, u)) return *r;
            if (auto c = companion_.turn(text, u, profile_.lang, profile_.childName)) return fromCompanion(*c);
            if (companion_.playing()) {  // a word aside, then back to the game
                const std::string back = companion_.reminder(profile_.lang);
                if (!react.empty() || !back.empty())
                    return reply((react.empty() ? (asksQuestion(text) ? line(Line::DontKnow) + " " : t("Ага! ", "I see! ")) : react + " ") + back, true);
            }
            if (!react.empty()) {  // free talk, answered by the LLM
                const bool asks = react.back() == '?';
                return reply(react, asks, {SceneKind::Caption, profile_.childName, 0, 0});
            }
            // No model: a question about the past is looked up.
            if (asksMemory(text))
                if (const std::string known = recallAsked(text); !known.empty())
                    return reply(line(Line::RecallMemory, {{"fact", known}}), false, {SceneKind::Caption, profile_.childName, 0, 0});
            return reply(line(asksQuestion(text) ? Line::DontKnow : Line::Listening) + " " + offer(), true, {SceneKind::Caption, profile_.childName, 0, 0});
    }
    return reply("", false);
}

std::optional<Reply> IntroductionScenario::actTurn(const std::string& text, const Understanding* u) {
    const TalkAct act = talkAct(text, profile_.toyName);
    // Words said in a song are sung, but a good night that is not in it ends it.
    if (step_ == Step::Done && companion_.singing() &&
        ((act != TalkAct::Bye && act != TalkAct::GoodNight) || heardSinging_ || companion_.inSong(text)))
        return std::nullopt;
    if (act == TalkAct::None) return std::nullopt;
    const bool intro = step_ != Step::Done;
    const std::string toyFine = line(Line::ToyFine);
    // A greeting, a thank you: said back, then the question again (no miss).
    auto thenAsk = [&](const std::string& lead) { return reply(lead + " " + ask(step_), true); };

    if (act == TalkAct::Wait) return reply(line(Line::Waiting), false);
    if (act == TalkAct::Repeat) {
        if (intro) return thenAsk(line(Line::SayAgain));  // in other words, if there are some
        if (companion_.playing()) {
            const GameState g = companion_.state();
            // "Не понимаю" about a sum from school asks for help, not for the same words.
            if (g.kind == "homework" && asksForExplaining(text)) return std::nullopt;
            Reply r = lastReply_;
            // In games of turns the question leans on what the toy said ("your letter is…").
            const bool turns = g.kind == "chain" || g.kind == "cities" || g.kind == "picnic" || g.kind == "rule";
            r.say = line(Line::SayAgain) + " " +
                    (turns && !lastReply_.say.empty() ? lastReply_.say
                     : g.question.empty()             ? companion_.reminder(profile_.lang)
                                                      : g.question);
            r.perform.clear();
            r.expectAnswer = true;
            return r;
        }
        if (lastReply_.say.empty()) return std::nullopt;
        Reply r = lastReply_;
        if (r.perform.empty()) r.say = line(Line::SayAgain) + " " + r.say;
        return r;
    }
    if (intro) {
        switch (act) {
            case TalkAct::Hello: return thenAsk(line(Line::HelloBack));
            case TalkAct::Thanks: return thenAsk(line(Line::Thanks));
            case TalkAct::HowAreYou: return thenAsk(toyFine);
            case TalkAct::Love: return thenAsk(line(Line::LoveToo));
            case TalkAct::Bye:
            case TalkAct::GoodNight: {
                if (profile_.childName.empty()) return reply(line(Line::TalkLater), false);
                return reply(line(act == TalkAct::Bye ? Line::Bye : Line::GoodNight), false);
            }
            default: return std::nullopt;  // questions back have their own answers
        }
    }
    if (companion_.playing()) {
        // Leaving ends a game; anything else said in one belongs to it.
        if (act != TalkAct::Bye && act != TalkAct::GoodNight) return std::nullopt;
    }
    // Waking up without being switched off: the child is back after a while.
    if (act == TalkAct::Hello && minutesBetween(lastHeardAt_, now_) >= 30) return recall();
    const bool model = u && !u->reaction.empty();
    // "Хорошо, спасибо" after "как спалось?" is about the night.
    if (smallTalk_ != SmallTalk::None && act != TalkAct::Bye && act != TalkAct::GoodNight) return std::nullopt;
    const Scene name{SceneKind::Caption, profile_.childName, 0, 0};
    switch (act) {
        case TalkAct::Bye:
        case TalkAct::GoodNight:
            companion_.stop();
            smallTalk_ = SmallTalk::None;
            return reply(line(act == TalkAct::Bye && dayPart(now_) != DayPart::Night ? Line::Bye : Line::GoodNight), false, name);
        case TalkAct::AskToyName:
            if (profile_.toyName.empty()) return std::nullopt;
            return reply(line(Line::MyName), false, {SceneKind::Caption, profile_.toyName, 0, 0});
        case TalkAct::AskOwnName: return reply(line(Line::YourName), false, name);
        default: break;
    }
    if (model) return std::nullopt;  // a model talks about it in its own words
    switch (act) {
        case TalkAct::Hello: return reply(line(Line::HelloBack) + " " + askSmallTalk(SmallTalk::How), true, name);
        case TalkAct::HowAreYou: return reply(toyFine + " " + offer(), true, name);
        case TalkAct::Thanks: return reply(line(Line::Thanks), false);
        case TalkAct::Love: return reply(line(Line::LoveToo), false, name);
        default: return std::nullopt;
    }
}

std::optional<Reply> IntroductionScenario::smallTalkTurn(const std::string& text, const Understanding* u) {
    if (smallTalk_ == SmallTalk::None) return std::nullopt;
    const SmallTalk kind = smallTalk_;
    smallTalk_ = SmallTalk::None;
    // "Давай играть!" is a better answer than any.
    if ((u && (u->activity != Activity::None || u->wish != Wish::None)) || activityRequest(text) != Activity::None ||
        gameWish(text).wish == Wish::Lead || hearExercise(text).exercise)
        return std::nullopt;
    const Scene name{SceneKind::Caption, profile_.childName, 0, 0};
    if (u && !u->reaction.empty()) {
        if (u->reaction.back() == '?') return reply(u->reaction, true, name);  // the talk goes on
        return reply(u->reaction + " " + offer(), true, name);
    }
    std::string say;
    if (kind == SmallTalk::About) {
        say = line(isNonAnswer(text) ? Line::Okay : Line::FeelOther);
    } else {
        const Feeling f = isNonAnswer(text) ? Feeling::Unclear : parseFeeling(text);
        say = line(isNonAnswer(text)        ? Line::Okay
                   : f == Feeling::Good     ? Line::FeelGood
                   : f == Feeling::Bad      ? Line::FeelBad
                                            : Line::FeelOther);
    }
    if (isQuestionBack(text) || talkAct(text, profile_.toyName) == TalkAct::HowAreYou) say += " " + line(Line::ToyFine);
    return reply(say + " " + offer(), true, name);
}

std::vector<LineOrder> IntroductionScenario::wantedLines() {
    // After the introduction, when nobody is in the middle of a game, and at
    // most once in eight turns: free model quotas are small.
    if (!wording_.varied() || step_ != Step::Done || !profile_.introduced || companion_.playing()) return {};
    if (linesAskedAt_ >= 0 && turnNo_ - linesAskedAt_ < 8) return {};
    auto have = [this](Line l) {
        return static_cast<int>(std::count_if(profile_.fresh.begin(), profile_.fresh.end(), [&](const FreshLine& f) {
            return f.id == freshName(l) && f.lang == profile_.lang;
        }));
    };
    std::vector<LineOrder> v;
    auto want = [&](Line l, int count, const char* what) {
        if (const int n = count - have(l); n > 0) v.push_back({freshName(l), what, n});
    };
    want(Line::HelloMorning, 1, "a greeting when the child comes back in the morning, no question");
    want(Line::HelloDay, 1, "a greeting when the child comes back in the daytime, no question");
    want(Line::HelloEvening, 1, "a greeting when the child comes back in the evening, no question");
    if (std::any_of(profile_.memories.begin(), profile_.memories.end(),
                    isKnown))
        want(Line::AskAbout, 2, "one short friendly question about something in known.memories as it is now, said right after a "
                                "greeting on another day: no greeting, no name, and never ask whether the child remembers something");
    want(Line::WellDoneName, 2, "praise for a right answer in a game, no question");
    want(Line::NotUnderstood, 1, "the toy did not understand and asks kindly to hear it again");
    want(Line::Listening, 1, "the toy is ready to listen to the child, no question");
    if (!v.empty()) linesAskedAt_ = turnNo_;
    return v;
}

int IntroductionScenario::addLines(const std::vector<WrittenLine>& lines) {
    // Russian past tense and short adjectives would give the toy a gender.
    static const char* const kGendered[] = {"рад",     "рада",    "ждал",       "ждала",      "скучал", "скучала",
                                            "соскучился", "соскучилась", "готов", "готова", "хотел",  "хотела",
                                            "думал",   "думала",  "забыл",      "забыла",     "понял",  "поняла"};
    int kept = 0;
    for (const auto& w : lines) {
        Line l;
        if (!parseFreshName(w.id, l) || profile_.fresh.size() >= ChildProfile::kMaxFresh) continue;
        const bool question = l == Line::AskAbout;
        std::string s = safety::cleanReaction(w.text, profile_.lang, true, 2);
        if (question) {  // it follows a greeting by name
            const std::string name = profile_.childName + ", ";
            if (!profile_.childName.empty() && s.rfind(name, 0) == 0) s = upperFirst(s.substr(name.size()));
        }
        s = safety::fitToBand(s, profile_.lang, rules(band()), 2);
        if (s.empty() || toU32(s).size() > 120) continue;
        const bool asks = s.find('?') != std::string::npos;
        if (question ? s.back() != '?' : asks && l != Line::NotUnderstood) continue;
        const auto ws = words(s);
        bool bad = feedback_ && feedback_->repeatsMarked(s, profile_.childName);
        // "Помнишь сказку, где Тири ел рыбку?": there was no such tale.
        static const char* const kNotAsked[] = {"помнишь", "помните", "remember", "привет", "здравствуй", "hello", "hi"};
        if (question)
            for (const char* g : kNotAsked) bad = bad || std::find(ws.begin(), ws.end(), g) != ws.end();
        for (const char* g : kGendered) bad = bad || std::find(ws.begin(), ws.end(), g) != ws.end();
        // A topic a grown-up asked to avoid, in any form of its first word.
        for (const auto& topic : profile_.avoidTopics)
            for (const auto& tw : words(topic)) {
                std::u32string stem = toU32(tw);
                if (stem.size() < 3) continue;
                if (stem.size() > 4) stem.resize(stem.size() - 1);
                for (const auto& x : ws) bad = bad || x.rfind(toUtf8(stem), 0) == 0;
            }
        for (const auto& f : profile_.fresh) bad = bad || (f.id == w.id && matchKey(f.text) == matchKey(s));
        if (bad) continue;
        profile_.fresh.push_back({w.id, profile_.lang, today_, s});
        ++kept;
    }
    if (kept) save();
    return kept;
}

}  // namespace toy::brain
