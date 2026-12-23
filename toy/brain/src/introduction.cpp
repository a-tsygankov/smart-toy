#include "toy/brain/introduction.hpp"

#include <algorithm>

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
    companion_.setHandsFree(handsFreeSongs_);
    companion_.setTogetherHeard(togetherWorks_);
    companion_.setBand(band());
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

std::string IntroductionScenario::question(Step s) const {
    switch (s) {
        case Step::AskName: return t("Как тебя зовут?", "What's your name?");
        case Step::ConfirmName:
            return t("Тебя зовут " + pending_ + "? Правильно?", "Your name is " + pending_ + "? Is that right?");
        case Step::AskToyName: return t("Как ты будешь меня звать?", "What will you call me?");
        case Step::ConfirmToyName:
            return t("Меня зовут " + pending_ + ", правильно?", "So my name is " + pending_ + ", right?");
        case Step::AskAge: return t("Сколько тебе лет?", "How old are you?");
        case Step::AskColour: return t("Какой твой любимый цвет?", "What's your favourite colour?");
        case Step::AskAnimal: return t("Какое твоё любимое животное?", "What's your favourite animal?");
        case Step::Done: return "";
    }
    return "";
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
    syncCompanion();
    misses_ = silences_ = 0;
    pending_.clear();
    offeredToyName_.clear();

    if (profile_.introduced) return recall();
    if (profile_.childName.empty()) {
        step_ = Step::AskName;
        return reply(t("Привет! Я твоя новая игрушка. У меня пока нет имени, и я ещё ничего о тебе не знаю. "
                       "Давай познакомимся! Когда захочешь ответить, сожми мне лапку и говори. Как тебя зовут?",
                       "Hi there! I'm your new toy. I don't have a name yet, and I don't know anything about you. "
                       "Let's get to know each other! When you want to answer, squeeze my paw and talk. "
                       "What's your name?"),
                     true);
    }
    // We stopped half way last time.
    step_ = firstMissing();
    return reply(t("Привет, " + profile_.childName + "! Давай продолжим знакомиться. ",
                   "Hi, " + profile_.childName + "! Let's carry on getting to know each other. ") +
                     question(step_),
                 true, {SceneKind::Caption, profile_.childName, 0, 0});
}

Reply IntroductionScenario::recall() {
    step_ = Step::Done;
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
        if (it->topic == "concern" || it->text.empty()) continue;
        std::u32string m = toU32(it->text);
        if (m.back() == '.' || m.back() == '!') m.pop_back();
        say += t(" А ещё я помню: ", " I also remember this: ") + toUtf8(m) + ".";
        break;
    }
    say += " " + companion_.offer(profile_.lang);
    return reply(say, true, {SceneKind::Celebrate, profile_.childName, 0, 0});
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
    store_.clear();
    // The grown-up's topics to avoid are family rules: "start over" keeps them.
    std::vector<std::string> avoid = std::move(profile_.avoidTopics);
    profile_ = ChildProfile{};
    profile_.lang = defaultLang_;
    profile_.avoidTopics = std::move(avoid);
    if (!profile_.avoidTopics.empty()) save();
    step_ = Step::AskName;
    pending_.clear();
    offeredToyName_.clear();
    misses_ = silences_ = 0;
    companion_.stop();
}

Reply IntroductionScenario::noAnswer() {
    syncCompanion();
    if (step_ == Step::Done) {
        if (auto c = companion_.noAnswer(profile_.lang)) return fromCompanion(*c);
        return reply("", false);
    }
    ++silences_;
    if (silences_ >= 2) {
        silences_ = 0;
        return reply(t("Ладно, поговорим потом. Сожми мне лапку, когда захочешь.",
                       "Okay, let's talk later. Squeeze my paw whenever you like."),
                     false);
    }
    return reply(t("Ты тут? Сожми мне лапку и скажи. ", "Are you there? Squeeze my paw and tell me. ") + question(step_),
                 true);
}

Reply IntroductionScenario::askAgain(const std::string& ruLead, const std::string& enLead,
                                     const std::string& reaction) {
    ++misses_;
    if (misses_ >= 3) {
        misses_ = 0;
        // Optional facts: move on rather than nag.
        if (step_ == Step::AskAge || step_ == Step::AskColour || step_ == Step::AskAnimal) {
            const Step next = step_ == Step::AskAge ? Step::AskColour : step_ == Step::AskColour ? Step::AskAnimal : Step::Done;
            if (next == Step::Done) return finish(t("Ничего, потом расскажешь! ", "Never mind, tell me later! "));
            return goTo(next, t("Ничего, потом расскажешь! ", "Never mind, tell me later! "));
        }
        return reply(t("Давай попробуем ещё раз потом. Сожми мне лапку, когда захочешь.",
                       "Let's try again later. Squeeze my paw whenever you like."),
                     false);
    }
    return reply((reaction.empty() ? t(ruLead, enLead) : reaction + " ") + question(step_), true);
}

Reply IntroductionScenario::goTo(Step next, const std::string& lead, Scene scene) {
    step_ = next;
    misses_ = 0;
    return reply(joinLead(lead, question(next)), next != Step::Done, std::move(scene));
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
    std::string say = lead + t("Спасибо, " + profile_.childName + ", теперь мы друзья! ",
                               "Thank you, " + profile_.childName + ", now we're friends! ");
    if (!facts.empty()) say += t("Я всё запомню: ", "I'll remember everything: ") + facts + ". ";
    say += companion_.offer(profile_.lang);
    return reply(say, true, {SceneKind::Celebrate, profile_.childName, 0, 0});
}

DialogueContext IntroductionScenario::context() const {
    DialogueContext c;
    c.step = toString(step_);
    c.question = question(step_);
    c.pending = pending_;
    c.lang = profile_.lang;
    c.profile = profile_;
    c.recent.assign(recent_.begin(), recent_.end());
    c.band = band();
    c.age = currentAge(profile_, today_);
    if (feedback_) c.notes = feedback_->forChild(profile_.childName);
    if (step_ == Step::Done) {
        const GameState g = companion_.state();
        c.gameKind = g.kind;
        c.gameQuestion = g.question;
        c.gameAnswer = g.answer;
    }
    return c;
}

Certainty IntroductionScenario::certainty(const std::string& text) const {
    const std::vector<std::string> w = words(text);
    if (w.empty()) return Certainty::Sure;  // nothing to ask about
    // The rules have their own fixed answers for these.
    if (safety::concernIn(text) || isRestartRequest(text) || languageRequest(text)) return Certainty::Sure;
    if (step_ == Step::Done) return Certainty::None;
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
                                     explainedBy(text, pending_ + " " + other + " " + c.child + " " + c.toy,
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

void IntroductionScenario::rememberTurn(const std::string& raw, const Understanding* u, const Reply& r) {
    bool changed = false;
    if (r.concern) {
        // The child's own words, for a grown-up; never sent to a model again.
        std::u32string w = toU32(raw);
        if (w.size() > 160) w.resize(160);
        changed = profile_.remember({today_, "concern", toUtf8(w)});
    } else if (u) {
        for (Memory m : u->memories) {
            m.day = today_;
            changed = profile_.remember(m) || changed;
        }
    }
    if (changed) save();
}

Reply IntroductionScenario::answer(const std::string& raw, const Understanding* u) {
    syncCompanion();
    companion_.setHeardSinging(heardSinging_);
    Reply r = answerTurn(raw, u);
    companion_.setHeardSinging(false);
    heardSinging_ = false;
    // A model's words in the reply: a mark on it is about the model.
    if (r.source == "script" && u && !u->reaction.empty() && r.say.find(u->reaction) != std::string::npos)
        r.source = "llm:" + u->source;
    rememberTurn(raw, u, r);
    if (!words(raw).empty() && !r.concern) {  // a concern is not sent to a model again
        recent_.push_back({raw, r.say});
        while (recent_.size() > 4) recent_.pop_front();
    }
    return r;
}

Reply IntroductionScenario::answerTurn(const std::string& raw, const Understanding* u) {
    silences_ = 0;
    const std::string& text = raw;
    // Hurt, scared, harmed: answer gently and keep the place in the flow.
    if (safety::concernIn(text) || (u && u->concern)) {
        Reply r = reply(safety::concernReply(profile_.lang), false);
        r.concern = true;
        return r;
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

    // Starting over forgets the child, so the model's word alone is not
    // enough while a game runs or when the child is giving up a guess
    // ("сдаюсь" in a riddle once read as "start over").
    const bool modelRestart =
        u && u->intent == Intent::Restart && !companion_.playing() && !companion_.choosing() && !givesUp(text);
    if (isRestartRequest(text) || modelRestart) {
        reset();
        return start();
    }
    std::optional<Lang> want = languageRequest(text);
    if (!want && u && u->intent == Intent::SwitchLang && u->lang) want = u->lang;
    if (want) {
        profile_.lang = *want;
        save();
        const std::string lead = t("Хорошо, буду говорить по-русски. ", "Okay, I'll speak English. ");
        if (step_ == Step::Done) return reply(lead, false);
        return reply(lead + question(step_), true);
    }
    // A whole sentence in the other language switches the toy to it.
    if (auto heard = detectLanguage(text); heard && *heard != profile_.lang && words(text).size() >= 2) {
        profile_.lang = *heard;
        save();
    }
    // No words caught in a song: the song goes on (sung counts as the gap
    // filled, anything else the toy sings the words itself), never "не слышно".
    if (words(text).empty() && step_ == Step::Done && companion_.singing())
        if (auto c = companion_.turn(text, u, profile_.lang, profile_.childName)) return fromCompanion(*c);
    if (words(text).empty()) return step_ == Step::Done ? reply(t("Ой, не слышно!", "Oops, I couldn't hear you!"), false)
                                                        : askAgain("Ой, не слышно. Повтори, пожалуйста! ",
                                                                   "Oops, I couldn't hear you. Say it again, please! ");

    // Asides the rules can answer without a model: a need ("хочу в туалет"),
    // a question back ("а тебя как зовут?"), "не знаю" / "не скажу". With a
    // model its reaction is used instead (askAgain below).
    if (!u && isNeed(text) && step_ != Step::AskToyName)
        return reply(t("Конечно, беги! Я подожду тебя здесь.", "Of course, off you go! I'll wait for you here."), false);
    if (!u && step_ == Step::AskToyName && asksToyToChoose(text)) {
        static const char* const kRu[] = {"Бублик", "Пушок", "Тоша", "Кнопка", "Плюша"};
        static const char* const kEn[] = {"Buddy", "Fluffy", "Button", "Pip", "Bubble"};
        pending_ = profile_.lang == Lang::Ru ? kRu[offers_ % 5] : kEn[offers_ % 5];
        ++offers_;
        return goTo(Step::ConfirmToyName, t("Тогда давай я придумаю! ", "Then I'll think of one! "),
                    {SceneKind::Caption, pending_, 0, 0});
    }

    // Names with their owners, from the phrase around each ("меня зовут
    // Андрюша, а тебя зовут Киса"): the LLM's, else the rules'.
    const NameClaims claims = offTopic || llmGaveFacts ? NameClaims{} : parseNameClaims(text);
    const std::string childClaim = u && !u->childName.empty() ? u->childName : claims.child;
    const std::string toyClaim = u && !u->toyName.empty() ? u->toyName : claims.toy;
    // After the child's name is settled, "меня зовут ..." with another name
    // corrects it: the toy says so and carries on.
    auto correctChildName = [&]() -> std::string {
        if (childClaim.empty() || childClaim == profile_.childName) return "";
        profile_.childName = childClaim;
        save();
        return t("Ой, прости! Тебя зовут " + childClaim + ". ", "Oops, sorry! Your name is " + childClaim + ". ");
    };

    switch (step_) {
        case Step::AskName: {
            // Children often name the toy first ("Давай звать тебя Киса"): keep
            // it for later instead of losing it.
            const bool namedToy = !toyClaim.empty();
            if (namedToy) offeredToyName_ = toyClaim;
            const std::string name = fact(u ? u->childName : "", [&] { return parseName(text); });
            if (name.empty()) {
                if (namedToy)
                    return askAgain("", "",
                                    t(offeredToyName_ + "! Красивое имя, я его запомню. А теперь скажи:",
                                      offeredToyName_ + "! A lovely name, I'll remember it. Now tell me:"));
                if (react.empty() && isQuestionBack(text))
                    return askAgain("", "", t("У меня пока нет имени, ты мне его скоро придумаешь!",
                                              "I don't have a name yet, you'll give me one soon!"));
                if (react.empty() && isNonAnswer(text))
                    return askAgain("", "", t("Это секрет? Ничего! Но мне очень хочется с тобой познакомиться.",
                                              "Is it a secret? That's okay! But I'd love to know you."));
                return askAgain("Как-как? ", "Sorry? ", react);
            }
            pending_ = name;
            return goTo(Step::ConfirmName, "", {SceneKind::Caption, name, 0, 0});
        }
        case Step::ConfirmName: {
            // The child skipped the confirmation and already named the toy:
            // no objection, so keep the name and confirm the nickname.
            // (The model may call this "no" because it is not a yes; it is only a
            // correction when another name for the child comes with it.)
            if (!toyClaim.empty() && (childClaim.empty() || childClaim == pending_)) {
                offeredToyName_.clear();
                profile_.childName = pending_;
                pending_ = toyClaim;
                save();
                return goTo(Step::ConfirmToyName,
                            t("Очень приятно, " + profile_.childName + "! " + pending_ + "! Какое красивое имя! ",
                              "Nice to meet you, " + profile_.childName + "! " + pending_ + "! What a lovely name! "),
                            {SceneKind::Caption, pending_, 0, 0});
            }
            // Another name for the child, maybe with one for the toy: keep the
            // toy's for later and confirm the child's again.
            if (!toyClaim.empty()) offeredToyName_ = toyClaim;
            const YesNo yn = yesNo();
            const std::string other = fact(u ? u->childName : "", [&] { return parseName(text); });
            // "Да", "ага, правильно", "это я", or the same name again.
            if ((yn == YesNo::Yes && (other.empty() || other == pending_)) || (yn != YesNo::No && other == pending_)) {
                profile_.childName = pending_;
                pending_.clear();
                save();
                if (!offeredToyName_.empty()) {  // named before we asked
                    pending_ = offeredToyName_;
                    offeredToyName_.clear();
                    return goTo(Step::ConfirmToyName,
                                t("Очень приятно, " + profile_.childName + "! ", "Nice to meet you, " + profile_.childName + "! "),
                                {SceneKind::Caption, pending_, 0, 0});
                }
                return goTo(Step::AskToyName,
                            t("Очень приятно, " + profile_.childName +
                                  "! А у меня пока нет имени. Придумай мне имя! ",
                              "Nice to meet you, " + profile_.childName +
                                  "! I don't have a name yet. Please give me one! "),
                            {SceneKind::Caption, profile_.childName, 0, 0});
            }
            if (!other.empty() && other != pending_) {  // "нет, Даша"
                pending_ = other;
                return goTo(Step::ConfirmName, t("Ой, прости! ", "Oops, sorry! "), {SceneKind::Caption, other, 0, 0});
            }
            if (yn == YesNo::No) {
                pending_.clear();
                return goTo(Step::AskName, t("Ой, прости! Скажи ещё раз. ", "Oops, sorry! Tell me again. "));
            }
            return askAgain("Скажи «да» или «нет». ", "Say yes or no. ", react);
        }
        case Step::AskToyName: {
            const std::string fixed = correctChildName();
            const std::string nick = fact(u ? u->toyName : "", [&] { return parseNickname(text); });
            if (nick.empty()) {
                if (!fixed.empty()) return askAgain("", "", fixed + t("А мне придумай имя!", "Now give me a name!"));
                return askAgain("Придумай мне любое имя! ", "Any name you like! ", react);
            }
            pending_ = nick;
            return goTo(Step::ConfirmToyName,
                        fixed + t(nick + "! Какое красивое имя! ", nick + "! What a lovely name! "),
                        {SceneKind::Caption, nick, 0, 0});
        }
        case Step::ConfirmToyName: {
            const std::string fixed = correctChildName();
            const YesNo yn = yesNo();
            const std::string other = fact(u ? u->toyName : "", [&] { return parseNickname(text); });
            if (!fixed.empty() && other.empty() && yn != YesNo::No)  // only corrected the child's name
                return goTo(Step::ConfirmToyName, fixed);
            if ((yn == YesNo::Yes && (other.empty() || other == pending_)) || (yn != YesNo::No && other == pending_)) {
                profile_.toyName = pending_;
                pending_.clear();
                save();
                // A birthday from the parent app already gave the age.
                return goTo(profile_.age > 0 ? Step::AskColour : Step::AskAge,
                            t("Ура! Теперь меня зовут " + profile_.toyName + "! " + profile_.childName + ", а ",
                              "Hooray! My name is " + profile_.toyName + " now! " + profile_.childName + ", "),
                            {SceneKind::Celebrate, profile_.toyName, 0, 0});
            }
            if (!other.empty() && other != pending_) {  // "нет, лучше Пушок", "да, Пушок"
                pending_ = other;
                return goTo(Step::ConfirmToyName, fixed + t(other + "? ", other + "? "), {SceneKind::Caption, other, 0, 0});
            }
            if (yn == YesNo::No) {
                pending_.clear();
                return goTo(Step::AskToyName, fixed + t("Хорошо, придумай другое имя. ", "Okay, think of another name. "));
            }
            return askAgain("Скажи «да» или «нет». ", "Say yes or no. ", react);
        }
        case Step::AskAge: {
            std::optional<int> age = u ? u->age : std::nullopt;
            if (!age && !offTopic && !llmGaveFacts) age = parseAge(text);
            if (!age && react.empty() && isQuestionBack(text))
                return askAgain("", "", t("Я ещё совсем маленькая игрушка! А ты скажи:", "I'm a very new toy! Now you tell me:"));
            if (!age) return askAgain("Скажи цифру. ", "Tell me a number. ", react);
            if (*age < 1 || *age > 14)
                return askAgain(*age < 1 ? "Правда? " : "Ого, так много? ", *age < 1 ? "Really? " : "Wow, that many? ");
            setAge(*age);
            save();
            const std::string n = std::to_string(*age);
            return goTo(Step::AskColour,
                        react.empty() ? t(n + " " + ruYears(*age) + "! Здорово! А ", n + "! That's great! And ")
                                      : t(react + " А ", react + " And "),
                        {SceneKind::Number, t(ruYears(*age), *age == 1 ? "year" : "years"), *age, 0});
        }
        case Step::AskColour: {
            const Colour* c = u ? findColour(u->colourId) : nullptr;
            if (!c && !offTopic && !llmGaveFacts) c = parseColour(text);
            if (!c && react.empty() && isQuestionBack(text))
                return askAgain("", "", t("Мне нравятся все цвета!", "I like every colour!"));
            if (!c && react.empty() && hasRainbow(text))
                return askAgain("", "", t("Как радуга, красиво! Выбери один.", "Like a rainbow, how pretty! Pick just one."));
            if (!c) return askAgain("Такой цвет я пока не знаю. ", "I don't know that colour yet. ", react);
            profile_.colourId = c->id;
            save();
            return goTo(Step::AskAnimal,
                        t(capFirst(c->ru) + "! Смотри, мои глаза теперь " + c->ruPlural + "! А ",
                          capFirst(c->en) + "! Look, my eyes are " + c->en + " now! And "),
                        {SceneKind::Colour, t(c->ru, c->en), 0, c->rgb});
        }
        case Step::AskAnimal: {
            const std::string a = fact(u ? u->animal : "", [&] { return parseAnimal(text); });
            if (a.empty() && react.empty()) {
                if (isQuestionBack(text))
                    return askAgain("", "", t("Мне нравятся все звери!", "I like all animals!"));
                if (isNonAnswer(text) || !words(text).empty())
                    return askAgain("", "", t("Подумай немножко.", "Have a little think."));
            }
            if (a.empty()) return askAgain("Как-как? ", "Sorry? ", react);
            profile_.animal = a;
            save();
            return finish(react.empty() ? t(capFirst(a) + "? Здорово! ", capFirst(a) + "? Great! ") : react + " ");
        }
        case Step::Done:
            // Free talk can update what the toy knows ("теперь я люблю красный").
            // (Not during a game: "лиса" is a guess, not a new favourite.)
            if (u && u->intent != Intent::Chat && !companion_.playing()) {
                bool changed = false;
                if (const Colour* c = findColour(u->colourId); c && profile_.colourId != c->id) {
                    profile_.colourId = c->id;
                    changed = true;
                }
                if (u->age && *u->age >= 1 && *u->age <= 14 && *u->age != profile_.age) {
                    setAge(*u->age);
                    changed = true;
                }
                if (!u->animal.empty() && u->animal != profile_.animal) {
                    profile_.animal = u->animal;
                    changed = true;
                }
                if (changed) save();
            }
            // "Меня зовут Андрюша" after all: the toy had it wrong.
            if (!companion_.playing()) {
                const std::string fixed = correctChildName();
                if (!fixed.empty())
                    return reply(fixed + t("Я запомню! ", "I'll remember! ") + companion_.offer(profile_.lang), true,
                                 {SceneKind::Caption, profile_.childName, 0, 0});
            }
            if (auto c = companion_.turn(text, u, profile_.lang, profile_.childName)) return fromCompanion(*c);
            if (companion_.playing()) {  // a word aside, then back to the game
                const std::string back = companion_.reminder(profile_.lang);
                if (!react.empty() || !back.empty())
                    return reply((react.empty() ? t("Ага! ", "I see! ") : react + " ") + back, true);
            }
            if (!react.empty()) {  // free talk, answered by the LLM
                const bool asks = react.back() == '?';
                return reply(react, asks, {SceneKind::Caption, profile_.childName, 0, 0});
            }
            return reply(t("Я тебя слушаю, " + profile_.childName + "! ", "I'm listening, " + profile_.childName + "! ") +
                             companion_.offer(profile_.lang),
                         true, {SceneKind::Caption, profile_.childName, 0, 0});
    }
    return reply("", false);
}

}  // namespace toy::brain
