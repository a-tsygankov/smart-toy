// Homework with sums (ADR 0021): the child says a sum from school, the toy says
// back what it heard and waits for a try, then helps step by step: what to do
// first, a similar sum worked out, all but the last step, and at last the answer
// (unless a grown-up switched that off), followed by a similar sum to do alone.
// The numbers are the code's; a model may only chat in between.
#include <algorithm>

#include "companion_words.hpp"
#include "toy/brain/companion.hpp"
#include "toy/brain/nlu.hpp"

namespace toy::brain {
using namespace games;
namespace {

// step_: what the toy waits for.
constexpr int kAskSum = 0, kAskAnswer = 1, kAskLeft = 2;
constexpr uint32_t kThinkMs = 20000;
constexpr int kLastHint = 3;

std::string sentence(const std::string& s) { return capitalised(s); }

bool wantsHelp(const std::string& utterance) {
    const auto ws = words(utterance);
    return asksHint(ws) || hasStem(ws, {"объясни", "непонят", "сложно", "трудно", "stuck", "explain"}) ||
           hasPhrase(joined(ws), {"не знаю", "не понимаю", "не понял", "не поняла", "не получается", "не могу", "а как", "как это", "что дальше", "а дальше",
                                  "и что", "don't know", "don't understand", "don't get it", "can't do it", "how do i", "what next", "no idea",
                                  "not sure"});
}

bool wantsResult(const std::string& utterance) {
    return wantsAnswer(utterance) || hasPhrase(joined(words(utterance)), {"скажи сразу", "просто скажи", "скажи сколько", "говори ответ", "назови ответ",
                                                                      "дай ответ", "just tell", "the answer", "say the answer"});
}

// A game or a story asked for in plain words; a word from a sum ("в магазине") is not.
bool wantsAway(const std::string& utterance, const Understanding* u) {
    Activity a = activityRequest(utterance);
    if (a == Activity::None && u) a = u->activity;
    if (gameWish(utterance).wish == Wish::Other) return true;
    if (a == Activity::None || a == Activity::Homework || a == Activity::Stop) return false;
    return hasStem(words(utterance), {"давай", "хочу", "поигра", "игра", "сыгра", "расскаж", "загадай", "спой", "let's", "lets", "want", "play", "tell", "sing"});
}

}  // namespace

CompanionReply Companion::homeworkSays(const std::string& say, bool showSum) const {
    CompanionReply r;
    r.say = say;
    r.expectAnswer = true;
    r.answerWaitMs = kThinkMs;
    r.source = "game.homework";
    if (showSum && work_.op && step_ != kAskSum) {
        r.show = CompanionReply::Show::Caption;
        r.caption = work_.caption();
    }
    return r;
}

CompanionReply Companion::startHomework(Lang lang, const std::string& lead) {
    game_ = lastGame_ = Game::Word;
    word_ = lastWord_ = findWordGame("homework");
    lang_ = lang;
    round_ = silences_ = 0;
    danceSong_ = false;
    source_ = "game.homework";
    return askExercise(lang, lead);
}

// Waits for the next sum.
CompanionReply Companion::askExercise(Lang lang, const std::string& lead) {
    step_ = kAskSum;
    tries_ = clue_ = 0;
    work_ = {};
    workOwn_ = false;
    question_ = round_ ? t(lang, "Какой пример следующий?", "What's the next sum?")
                       : t(lang, "Скажи пример, например: 7 умножить на 4.", "Tell me the sum, like: 7 times 4.");
    return homeworkSays(lead + question_);
}

// What to do with a sum that was, or was not, understood.
CompanionReply Companion::takeExercise(const HeardExercise& h, const std::string& utterance, Lang lang, const std::string& lead) {
    auto again = [&](const std::string& why) {
        CompanionReply r = askExercise(lang, "");
        r.say = lead + why;
        return r;
    };
    if (h.several) return again(t(lang, "Тут несколько действий. Давай по одному! Какое первое?", "That's more than one step. One at a time! What's the first?"));
    if (h.decimals) return again(t(lang, "Дроби с запятой я пока не умею. Давай другой пример!", "I can't do decimals yet. Let's try another sum!"));
    if (h.tooBig) return again(t(lang, "Это слишком большое число для меня. Я считаю до тысячи.", "That number is too big for me. I count up to a thousand."));
    if (h.noSign) return again(t(lang, "Числа слышу! А что с ними делать: прибавить, отнять, умножить или разделить?",
                                 "I hear the numbers! What do we do with them: add, take away, multiply or divide?"));
    if (!h.exercise) return again(question_);
    const Exercise& e = *h.exercise;
    if (e.op == ':' && e.b.n == 0) return again(t(lang, "На ноль делить нельзя! Посмотри, правильно ли записан пример.", "We can't divide by zero! Check how the sum is written."));
    if (!e.possible())
        return again(sentence(e.say(lang)) + t(lang, "? Первое число меньше второго. Посмотри, правильно ли записан пример.",
                                               "? The first number is smaller than the second. Check how the sum is written."));
    work_ = e;
    workOwn_ = false;
    step_ = kAskAnswer;
    tries_ = clue_ = 0;
    question_ = t(lang, "Сколько будет ", "What is ") + work_.say(lang) + "?";
    if (h.answer) {
        CompanionReply r = judgeWork(*h.answer, utterance, lang);
        // Say back what was heard, so a wrong ear shows at once.
        r.say = lead + sentence(e.say(lang)) + ". " + r.say;
        return r;
    }
    return homeworkSays(lead + t(lang, "Слышу: ", "I heard: ") + work_.say(lang) + ". " +
                        t(lang, "Попробуй! Сколько получится?", "Have a go! What do you get?"));
}

void Companion::noteWork(SumOutcome o) {
    const auto s = work_.forPractice();
    if (!s || !practising()) return;
    practice_->record(*s, o, today_);
    practiceChanged_ = true;
}

CompanionReply Companion::nextExercise(Lang lang, const std::string& lead) {
    ++round_;
    // A break is offered now and then, never pressed.
    const std::string rest = round_ % 6 == 0 ? t(lang, "Можно и передохнуть: скажи «хватит». ", "We can take a break: just say stop. ") : "";
    CompanionReply r = askExercise(lang, lead + rest);
    r.show = CompanionReply::Show::Celebrate;
    return r;
}

CompanionReply Companion::judgeWork(const WorkAnswer& w, const std::string& utterance, Lang lang) {
    const int left = work_.remainder();
    // First the whole part, then what is left over.
    if (left && step_ == kAskAnswer && !w.remainder && w.value.equals(work_.value())) {
        step_ = kAskLeft;
        question_ = work_.say(lang) + t(lang, ": какой остаток?", ": what is the remainder?");
        question_ = sentence(question_);
        return homeworkSays(t(lang, "Верно, ", "Right, ") + sayRatio(w.value, lang) + t(lang, ". А какой остаток?", ". And the remainder?"));
    }
    const bool right = work_.right(w) || (step_ == kAskLeft && !w.remainder && w.value.equals({left, 1}));
    if (right) {
        const bool saidSo = hasPhrase(joined(words(utterance)), {"я сказал", "я сказала", "я же сказал", "я же сказала", "я говорил", "я говорила",
                                                                 "я говорю", "i said", "i told you"});
        const bool alone = clue_ == 0 && (tries_ == 0 || saidSo);
        noteWork(alone ? SumOutcome::Alone : SumOutcome::Helped);
        const Ratio best = work_.value();
        std::string say = t(lang, "Правильно, ", "Right, ") + (left || w.value.d == 1 ? work_.sayAnswer(lang) : sayRatio(w.value, lang)) + "! ";
        if (!left && w.value.d != best.d) say += t(lang, "Это то же самое, что ", "That's the same as ") + sayRatio(best, lang) + ". ";
        if (workOwn_) say += t(lang, "Вот и получилось! ", "You've got it now! ");
        return nextExercise(lang, say);
    }
    ++tries_;
    // Said back, so the child notices when the toy misheard.
    std::string heard = sayRatio(w.value, lang) + (w.remainder ? t(lang, ", остаток ", ", remainder ") + std::to_string(*w.remainder) : "") + "? ";
    const Ratio want = step_ == kAskLeft ? Ratio{left, 1} : work_.value();
    if (w.value.equals(want)) heard += t(lang, "Проверь остаток. ", "Check the remainder. ");
    else heard += w.value.lessThan(want) ? t(lang, "Нужно побольше. ", "It should be more. ") : t(lang, "Нужно поменьше. ", "It should be less. ");
    return homeworkHint(lang, sentence(heard));
}

CompanionReply Companion::homeworkHint(Lang lang, const std::string& lead) {
    if (step_ == kAskLeft) {  // one hint is all there is
        if (clue_ >= kLastHint) return tellWork(lang, lead);
        clue_ = kLastHint;
        return homeworkSays(lead + work_.almost(lang));
    }
    const std::string first = work_.idea(lang), last = work_.almost(lang);
    if (++clue_ > kLastHint) return tellWork(lang, lead);
    if (clue_ == 1) return homeworkSays(lead + first + " " + question_);
    if (clue_ == 2) {
        const auto like = work_.similar([this](uint32_t n) { return next(n); });
        if (like)
            return homeworkSays(lead + t(lang, "Вот похожий пример: ", "Here's one like it: ") + like->say(lang) + ". " + like->almost(lang) + " " +
                                t(lang, "Получится ", "That makes ") + like->sayAnswer(lang) + t(lang, ". А теперь твой: ", ". Now yours: ") + work_.say(lang) + "?");
        ++clue_;
    }
    if (first == last) return tellWork(lang, lead);  // nothing more to say
    return homeworkSays(lead + last + " " + question_);
}

CompanionReply Companion::tellWork(Lang lang, const std::string& lead) {
    if (!workOwn_ && !tellsAnswers())
        // Not noted: the sums game would tell the answer tomorrow.
        return askExercise(lang, lead + t(lang, "Давай отложим этот пример и покажем его взрослым. ", "Let's leave this one and show it to a grown-up. "));
    noteWork(SumOutcome::Told);
    const std::string say = lead + t(lang, "Смотри: ", "Look: ") + work_.almost(lang) + " " + sentence(work_.say(lang)) + t(lang, " будет ", " is ") +
                            work_.sayAnswer(lang) + ". ";
    if (!workOwn_)
        if (const auto like = work_.similar([this](uint32_t n) { return next(n); })) {
            work_ = *like;
            workOwn_ = true;
            step_ = kAskAnswer;
            tries_ = clue_ = 0;
            question_ = t(lang, "Сколько будет ", "What is ") + work_.say(lang) + "?";
            return homeworkSays(say + t(lang, "А теперь твоя очередь, похожий: ", "Your turn, one like it: ") + work_.say(lang) + "?");
        }
    CompanionReply r = nextExercise(lang, say);
    r.show = CompanionReply::Show::Eyes;
    return r;
}

CompanionReply Companion::endHomework(Lang lang) {
    game_ = Game::None;
    work_ = {};
    CompanionReply r = said(round_ ? t(lang, "Хорошо, на сегодня всё! Здорово мы посчитали.", "Okay, that's all for today! Good work.")
                                   : t(lang, "Хорошо! Позови, если понадобится помощь.", "Okay! Call me if you need help."));
    r.source = "game.homework";
    return r;
}

// Working on paper takes time: the toy waits, and the sum stays.
CompanionReply Companion::homeworkSilence(Lang lang) {
    CompanionReply r = homeworkSays(++silences_ == 1 ? t(lang, "Не спеши, я подожду.", "Take your time, I'll wait.")
                                                     : t(lang, "Я тут. Скажи, когда посчитаешь!", "I'm here. Tell me when you're ready!"));
    if (silences_ >= 2) {
        r.expectAnswer = false;
        silences_ = 0;
    }
    return r;
}

std::optional<CompanionReply> Companion::homework(const std::string& utterance, const Understanding* u, Lang lang) {
    if (homeworking()) {
        if (wantsAway(utterance, u) && !hearExercise(utterance).exercise) {
            game_ = Game::None;
            return std::nullopt;
        }
        return homeworkTurn(utterance, u, lang);
    }
    if (game_ == Game::Song || game_ == Game::Lead) return std::nullopt;
    const bool help = asksHomeworkHelp(utterance) || (u && u->activity == Activity::Homework && !playing());
    if (help && schoolAge()) {
        const HeardExercise h = hearExercise(utterance);
        if (!h.exercise && otherSubject(utterance)) {
            if (u && !u->reaction.empty()) return std::nullopt;
            return said(t(lang, "С этим я пока не умею помогать. Я умею только примеры по математике.",
                          "I can't help with that yet. I can only do sums."));
        }
        CompanionReply r = startHomework(lang, t(lang, "Давай вместе! ", "Let's do it together! "));
        return h.exercise || h.several || h.tooBig || h.decimals || h.noSign ? takeExercise(h, utterance, lang, t(lang, "Давай вместе! ", "Let's do it together! ")) : r;
    }
    // "Проверь: семь на четыре двадцать восемь", "помоги: 47 плюс 38".
    const bool nudge = hasStem(words(utterance), {"помо", "проверь", "help", "check"});
    const bool asks = asksResult(utterance);
    if (!nudge && !asks) return std::nullopt;
    // The sums game answers a question in between itself.
    if (game_ == Game::Word && word_ && word_->engine == WordEngine::Maths && !nudge) return std::nullopt;
    const HeardExercise h = hearExercise(utterance);
    if (!h.exercise) return std::nullopt;
    if (schoolAge() && (nudge || h.answer || !tellsAnswers())) {
        startHomework(lang, "");
        return takeExercise(h, utterance, lang, "");
    }
    if (!asks || !h.exercise->possible()) return std::nullopt;
    // Just curious: the answer, worked out here and not by a model.
    if (u && !u->reaction.empty() && !h.exercise->remainder() && saysNumber(u->reaction, h.exercise->value())) return std::nullopt;
    CompanionReply r;
    r.say = sentence(h.exercise->say(lang)) + t(lang, " будет ", " is ") + h.exercise->sayAnswer(lang) + "!";
    r.source = "game.homework";
    if (playing()) {
        r.say += " " + reminder(lang);
        r.expectAnswer = true;
    }
    return r;
}

std::optional<CompanionReply> Companion::homeworkTurn(const std::string& utterance, const Understanding* u, Lang lang) {
    lang_ = lang;
    const auto ws = words(utterance);
    const std::string j = joined(ws);
    const HeardExercise h = hearExercise(utterance);
    const auto answer = parseWorkAnswer(utterance);
    const bool numbers = h.exercise || answer;

    if (!numbers) {
        if (activityRequest(utterance) == Activity::Stop || (u && u->activity == Activity::Stop) ||
            hasPhrase(j, {"не хочу", "давай потом", "мы закончили", "больше нет", "это все", "на сегодня все", "все спасибо", "i'm done", "that's all",
                          "all done", "no more", "i'm tired"}) ||
            hasStem(ws, {"устал"}) ||
            (step_ == kAskSum && ws.size() <= 3 && (parseYesNo(utterance) == YesNo::No || hasWord(ws, {"все", "готово", "спасибо", "done", "finished", "thanks"}))))
            return endHomework(lang);
    }

    const bool help = wantsHelp(utterance);
    if (step_ == kAskSum) {
        if (numbers || h.several || h.tooBig || h.decimals || h.noSign) {
            // A problem told in words: which sum it makes is the child's to find.
            if (!h.exercise && !h.several && !h.tooBig && !h.decimals && ws.size() >= 6)
                return homeworkSays(t(lang, "Это задача! Подумай: что тут делать, прибавлять, отнимать, умножать или делить? Скажи мне пример.",
                                      "That's a word problem! Think: do we add, take away, multiply or divide? Tell me the sum."));
            return takeExercise(h, utterance, lang, "");
        }
    } else {
        const bool wrongEar = hasPhrase(j, {"не так", "не то", "неправильно", "не тот пример", "that's not it", "wrong sum", "not that"}) ||
                              (ws.size() <= 2 && parseYesNo(utterance) == YesNo::No);
        if (!numbers && !help && wrongEar) return askExercise(lang, t(lang, "Ой, прости! ", "Oops, sorry! "));
        if (hasPhrase(j, {"следующий пример", "другой пример", "next sum", "another sum", "next one", "дальше"}) && !h.exercise && !answer)
            return askExercise(lang, t(lang, "Хорошо! ", "Okay! "));
        if (h.exercise && !h.exercise->same(work_)) {
            const Exercise& e = *h.exercise;
            // A step on the way: "47 плюс 30 будет 77".
            if (h.answer && !asksResult(utterance)) {
                if (work_.right(*h.answer)) return judgeWork(*h.answer, utterance, lang);
                if (e.possible() && (e.op == work_.op || e.a.equals(work_.a))) {
                    if (e.right(*h.answer)) return homeworkSays(t(lang, "Верно, ", "Right, ") + e.sayAnswer(lang) + t(lang, "! А дальше? ", "! And then? ") + question_);
                    ++tries_;
                    return homeworkHint(lang, sentence(e.say(lang)) + t(lang, "? Посчитай ещё раз. ", "? Count that again. "));
                }
            }
            return takeExercise(h, utterance, lang, "");
        }
        if (h.exercise && h.answer) return judgeWork(*h.answer, utterance, lang);
        if (wantsResult(utterance) || (h.exercise && asksResult(utterance))) {
            // Asked once, a hint; asked again, the answer.
            if (clue_ == 0 || !tellsAnswers()) return homeworkHint(lang, t(lang, "Сначала подсказка! ", "A hint first! "));
            return tellWork(lang, "");
        }
        if (answer && !h.exercise) return judgeWork(*answer, utterance, lang);
        if (answer && !answer->value.equals(work_.a) && !answer->value.equals(work_.b)) return judgeWork(*answer, utterance, lang);
        if (help) return homeworkHint(lang, t(lang, "Помогу! ", "I'll help! "));
        if (hasPhrase(j, {"готово", "я посчитал", "я посчитала", "все", "done", "i've got it", "got it"}))
            return homeworkSays(t(lang, "И сколько получилось?", "So what did you get?"));
    }

    // Something else said in between: a model may answer it, but not with numbers.
    if (u && !u->reaction.empty() && (u->intent == Intent::Chat || u->concern) && !parseWorkAnswer(u->reaction))
        return homeworkSays(u->reaction + " " + question_);
    if (help) return homeworkSays(t(lang, "Помогу! ", "I'll help! ") + question_);
    if (parseYesNo(utterance) == YesNo::Yes) return homeworkSays(question_);
    return homeworkSays((step_ == kAskSum ? "" : t(lang, "Скажи число. ", "Say a number. ")) + question_);
}

}  // namespace toy::brain
