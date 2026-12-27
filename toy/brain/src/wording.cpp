#include "toy/brain/wording.hpp"

#include <algorithm>

namespace toy::brain {

namespace {

struct Entry {
    Line line;
    std::vector<const char*> ru, en;
};

// The first wording of each line is the plain one (see wording.hpp).
const std::vector<Entry>& book() {
    static const std::vector<Entry> k = {
        // ------------------------------------------------------- greetings
        {Line::HiPlain, {"Привет!", "Ой, привет!"}, {"Hi there!", "Oh, hi!"}},
        {Line::HiMorning, {"Доброе утро!", "Привет! С добрым утром!"}, {"Good morning!", "Hello, and good morning!"}},
        {Line::HiDay, {"Привет!", "Здравствуй!", "Ой, привет!"}, {"Hi there!", "Hello!", "Oh, hi!"}},
        {Line::HiEvening, {"Добрый вечер!", "Привет! Добрый вечер!"}, {"Good evening!", "Hello, and good evening!"}},
        {Line::FirstMeeting,
         {"Я твоя новая игрушка. У меня пока нет имени, и я ещё ничего о тебе не знаю. Давай познакомимся! Когда "
          "захочешь ответить, сожми мне лапку и говори.",
          "Я твоя новая игрушка! Мне очень интересно, кто ты. Давай знакомиться! Чтобы ответить, сожми мне лапку и "
          "говори.",
          "Как хорошо, что мы встретились! Я твоя новая игрушка, и у меня ещё даже нет имени. Сожми мне лапку, "
          "когда захочешь ответить.",
          "*Я твоя новая игрушка. У меня пока нет имени, и я ещё ничего о тебе не знаю. Давай познакомимся!",
          "*Я твоя новая игрушка! Мне очень интересно, кто ты. Давай знакомиться!",
          "*Как хорошо, что мы встретились! Я твоя новая игрушка, и у меня ещё даже нет имени."},
         {"I'm your new toy. I don't have a name yet, and I don't know anything about you. Let's get to know each "
          "other! When you want to answer, squeeze my paw and talk.",
          "I'm your new toy! I really want to know who you are. To answer me, squeeze my paw and talk.",
          "I'm so happy we met! I'm your new toy, and I don't even have a name yet. Squeeze my paw when you want to "
          "answer.",
          "*I'm your new toy. I don't have a name yet, and I don't know anything about you. Let's get to know each "
          "other!",
          "*I'm your new toy! I really want to know who you are.",
          "*I'm so happy we met! I'm your new toy, and I don't even have a name yet."}},
        {Line::Resume,
         {"Привет, {child}! Давай продолжим знакомиться.", "{child}, привет! Мы ещё не всё друг другу рассказали.",
          "О, {child}! Давай знакомиться дальше."},
         {"Hi, {child}! Let's carry on getting to know each other.",
          "{child}, hello! We haven't told each other everything yet.", "Oh, {child}! Let's keep getting to know each other."}},
        {Line::HelloMorning,
         {"Доброе утро, {child}!", "С добрым утром, {child}! Это я, {toy}!", "Привет, {child}! Уже утро!",
          "Доброе утро! Это я, {toy}!"},
         {"Good morning, {child}!", "Morning, {child}! It's me, {toy}!", "Hello, {child}! It's morning!",
          "Good morning! It's me, {toy}!"}},
        {Line::HelloDay,
         {"Привет, {child}! Это я, {toy}!", "{child}, привет! Как хорошо, что ты здесь!", "Ура, {child}! Привет!",
          "Здравствуй, {child}! Твоя игрушка {toy} на месте!", "Привет-привет, {child}!"},
         {"Hi, {child}! It's me, {toy}!", "{child}, hello! I'm so glad you're here!", "Yay, {child}! Hi!",
          "Hello, {child}! Your {toy} is right here!", "Hello, hello, {child}!"}},
        {Line::HelloEvening,
         {"Добрый вечер, {child}!", "Привет, {child}! Вот и вечер.", "Добрый вечер! Это я, {toy}!",
          "{child}, привет! Как хорошо увидеться вечером!"},
         {"Good evening, {child}!", "Hi, {child}! It's evening already.", "Good evening! It's me, {toy}!",
          "{child}, hello! How nice to see you this evening!"}},
        {Line::HelloNight,
         {"Привет, {child}. Уже поздно, давай говорить тихонько.", "Тсс, {child}, привет. На улице уже ночь.",
          "{child}, это я, {toy}. Уже совсем поздно."},
         {"Hi, {child}. It's late, so let's talk quietly.", "Shh, {child}, hello. It's night outside.",
          "{child}, it's me, {toy}. It's very late."}},
        {Line::HelloSoon,
         {"О, {child}, ты снова здесь!", "{child}, привет ещё раз!", "Ура, продолжаем, {child}!", "А вот и {child}!"},
         {"Oh, {child}, you're back!", "Hello again, {child}!", "Yay, {child}, let's go on!", "Here's {child} again!"}},
        {Line::HelloLong,
         {"{child}, привет! Как давно мы не виделись!", "Ура, {child}! Это я, {toy}! Мы так давно не играли!",
          "{child}! Как хорошо, что мы снова вместе!"},
         {"{child}, hello! It's been so long!", "Yay, {child}! It's me, {toy}! We haven't played for ages!",
          "{child}! I'm so happy we're together again!"}},
        {Line::HelloBirthday,
         {"{child}, с днём рождения! Ура!", "Ура! У тебя сегодня день рождения! Поздравляю, {child}!",
          "С днём рождения, {child}! Сегодня самый праздничный день!"},
         {"Happy birthday, {child}! Hooray!", "Hooray! It's your birthday today! Happy birthday, {child}!",
          "Happy birthday, {child}! Today is a special day!"}},
        // ------------------------------------------------------ small talk
        {Line::AskSlept,
         {"Как спалось?", "Как тебе спалось?", "Что тебе снилось?", "Хорошо спалось?"},
         {"How did you sleep?", "Did you sleep well?", "What did you dream about?", "How was your sleep?"}},
        {Line::AskDay,
         {"Как прошёл твой день?", "Что сегодня было интересного?", "Во что ты сегодня играешь?",
          "Что хорошего было сегодня?"},
         {"How was your day?", "What was fun today?", "What did you play today?", "What was good today?"}},
        {Line::AskHow, {"Как дела?", "Как поживаешь?", "Как настроение?", "Как у тебя дела?"},
         {"How are you?", "How's it going?", "How do you feel today?", "How are things?"}},
        {Line::AskAbout, {"Что нового?", "Что расскажешь?"}, {"What's new?", "What will you tell me?"}},
        {Line::FeelGood, {"Как здорово!", "Ура, я радуюсь вместе с тобой!", "Вот и хорошо!", "Это замечательно!"},
         {"That's great!", "Yay, I'm happy for you!", "Oh, good!", "That's wonderful!"}},
        {Line::FeelBad,
         {"Ой, как жаль. Я рядом.", "Ох, так бывает. Я с тобой.", "Жаль. Давай побудем вместе, станет веселее."},
         {"Oh, I'm sorry. I'm right here.", "Oh dear, that happens. I'm with you.",
          "I'm sorry. Let's cheer up together."}},
        {Line::FeelOther, {"Как интересно!", "Понятно!", "Вот оно что!", "Ух ты, спасибо, что рассказываешь!"},
         {"How interesting!", "I see!", "Oh, really!", "Wow, thanks for telling me!"}},
        {Line::ToyFine,
         {"А у меня всё хорошо!", "А у меня отличное настроение!", "Я радуюсь, что мы вместе!"},
         {"I'm doing great!", "I'm in a very good mood!", "I'm happy we're together!"}},
        {Line::RecallAge, {"Я помню: тебе {n}.", "Тебе {n}, это я знаю точно!"},
         {"I remember: you are {n}.", "You are {n}, I know that for sure!"}},
        {Line::RecallColour,
         {"Я помню: твой любимый цвет — {fact}.", "Смотри, мои глаза твоего любимого цвета!",
          "А твой любимый цвет — {fact}, это я знаю!"},
         {"I remember: your favourite colour is {fact}.", "Look, my eyes are your favourite colour!",
          "Your favourite colour is {fact}, I know that!"}},
        {Line::RecallAnimal,
         {"Я помню: твоё любимое животное — {fact}.", "Любимое животное — {fact}. Видишь, я помню!"},
         {"I remember: your favourite animal is {fact}.", "Your favourite animal is {fact}. See, I remember!"}},
        {Line::RecallMemory, {"А ещё я помню: {fact}.", "Знаешь, что я помню? {fact}!"},
         {"I also remember this: {fact}.", "Do you know what I remember? {fact}!"}},
        // ---------------------------------------- the introduction's questions
        {Line::AskName,
         {"Как тебя зовут?", "Скажи, как тебя зовут?", "Какое у тебя имя?", "Как мне тебя называть?"},
         {"What's your name?", "Tell me, what's your name?", "What should I call you?", "Who are you?"}},
        {Line::ConfirmName,
         {"Тебя зовут {name}? Правильно?", "Значит, тебя зовут {name}, да?", "{name}! Это твоё имя, да?",
          "Тебя зовут {name}, верно?"},
         {"Your name is {name}? Is that right?", "So you're {name}, right?", "{name}! Is that your name?",
          "Did I hear {name}? Is that right?"}},
        {Line::ConfirmBoth,
         {"Тебя зовут {child}, а меня {toy}! Правильно?", "Значит, ты {child}, а я {toy}, да?",
          "{child} и {toy}! Ты {child}, а я {toy}, верно?"},
         {"You are {child}, and I am {toy}! Is that right?", "So your name is {child}, and mine is {toy}, right?",
          "{child} and {toy}! You're {child} and I'm {toy}, yes?"}},
        {Line::AskToyName,
         {"Как ты будешь меня звать?", "Какое имя мне подойдёт?", "Как меня будут звать?", "Кем я буду?"},
         {"What will you call me?", "Which name suits me?", "What's my name going to be?", "Who shall I be?"}},
        {Line::ConfirmToyName,
         {"Меня зовут {name}, правильно?", "Значит, я {name}, да?", "Теперь я {name}, верно?"},
         {"So my name is {name}, right?", "So I'm {name}, yes?", "Now I am {name}, is that right?"}},
        {Line::AskAge,
         {"Сколько тебе лет?", "Скажи, сколько тебе лет?", "Сколько тебе уже исполнилось?"},
         {"How old are you?", "Tell me, how old are you?", "How many years old are you?"}},
        {Line::AskColour,
         {"Какой твой любимый цвет?", "Какой цвет тебе нравится больше всех?", "Какой цвет самый красивый?"},
         {"What's your favourite colour?", "Which colour do you like best?", "What colour is the prettiest?"}},
        {Line::AskAnimal,
         {"Какое твоё любимое животное?", "Какой зверь тебе нравится больше всех?", "Какое животное ты любишь?"},
         {"What's your favourite animal?", "Which animal do you like best?", "What animal do you love?"}},
        // ---------------------------------------------------- its answers
        {Line::NiceToMeet,
         {"Очень приятно, {child}!", "{child}, какое хорошее имя!", "Привет, {child}! Будем дружить!",
          "Ура, {child}! Вот мы и знакомы!"},
         {"Nice to meet you, {child}!", "{child}, what a good name!", "Hello, {child}! Let's be friends!",
          "Yay, {child}! Now I know you!"}},
        {Line::GiveMeName,
         {"А у меня пока нет имени. Придумай мне имя!", "А моё имя придумаешь ты!", "Теперь придумай имя для меня!"},
         {"I don't have a name yet. Please give me one!", "And you get to choose my name!",
          "Now think of a name for me!"}},
        {Line::LovelyName,
         {"{name}! Какое красивое имя!", "{name}! Мне нравится!", "Ух ты, {name}!", "{name}! Вот это имя!"},
         {"{name}! What a lovely name!", "{name}! I like it!", "Wow, {name}!", "{name}! That's a great name!"}},
        {Line::NamedNow,
         {"Ура! Теперь меня зовут {toy}!", "Ура, у меня есть имя! Я {toy}!", "{toy}! Это моё собственное имя, спасибо!"},
         {"Hooray! My name is {toy} now!", "Hooray, I have a name! I'm {toy}!", "{toy}! My very own name, thank you!"}},
        {Line::KeepToyName,
         {"{toy}! Красивое имя, я его запомню. А теперь скажи:", "Я {toy}? Мне нравится! А теперь про тебя:"},
         {"{toy}! A lovely name, I'll remember it. Now tell me:", "I'm {toy}? I like it! And now about you:"}},
        {Line::SorryName, {"Ой, прости!", "Ой, путаница!", "Ага, теперь ясно!"},
         {"Oops, sorry!", "Oops, my mistake!", "Ah, now I see!"}},
        {Line::SorryAgain, {"Ой, прости! Скажи ещё раз.", "Ой, не то! Давай ещё раз.", "Прости! Повтори, пожалуйста."},
         {"Oops, sorry! Tell me again.", "Oh, that's wrong! Let's try again.", "Sorry! Say it once more, please."}},
        {Line::OneByOne, {"Ой, прости! Давай по порядку.", "Ой, путаница! Начнём с тебя."},
         {"Oops, sorry! One at a time, then.", "Oops, I mixed it up! Let's start with you."}},
        {Line::OtherName, {"Хорошо, придумай другое имя.", "Ладно, давай другое!", "Не то? Тогда придумай ещё!"},
         {"Okay, think of another name.", "All right, a different one!", "Not that one? Think of another!"}},
        {Line::IllThink, {"Тогда давай я придумаю!", "Хорошо, я придумаю!", "У меня есть идея!"},
         {"Then I'll think of one!", "Okay, let me choose!", "I have an idea!"}},
        {Line::NameFixed, {"Ой, прости! Тебя зовут {child}.", "Ага, {child}! Теперь запоминаю правильно."},
         {"Oops, sorry! Your name is {child}.", "Ah, {child}! Now I've got it right."}},
        {Line::AgeGreat, {"{n}! Здорово!", "Целых {n}! Ух ты!", "{n}! Отличный возраст!", "Ого, уже {n}!"},
         {"{n}! That's great!", "{n} already! Wow!", "{n}! What a good age!", "Ooh, {n}!"}},
        {Line::AgeKept, {"И тебе {n}, это я тоже запомню!", "А ещё тебе {n}, здорово!"},
         {"And you're {n}, I'll remember that too!", "And you're {n}, great!"}},
        {Line::AgeSmall, {"Правда?", "Точно-точно?"}, {"Really?", "Are you sure?"}},
        {Line::AgeBig, {"Ого, так много?", "Ух, как много!"}, {"Wow, that many?", "Ooh, that's a lot!"}},
        {Line::ColourSeen,
         {"{fact}! Смотри, мои глаза теперь {eyes}!", "{fact}! Красота! Вот, мои глаза теперь {eyes}!",
          "Мне тоже нравится {name}! Глаза у меня теперь {eyes}!"},
         {"{fact}! Look, my eyes are {eyes} now!", "{fact}! So pretty! See, now my eyes are {eyes}!",
          "I like {name} too! My eyes are {eyes} now!"}},
        {Line::AnimalGreat, {"{fact}? Здорово!", "{fact}! Мне тоже нравится!", "{fact}! Отличный выбор!"},
         {"{fact}? Great!", "{fact}! I like that too!", "{fact}! Good choice!"}},
        {Line::Friends,
         {"Спасибо, {child}, теперь мы друзья!", "{child}, вот мы и друзья!", "Ура, {child}! Теперь мы настоящие друзья!"},
         {"Thank you, {child}, now we're friends!", "{child}, we're friends now!",
          "Hooray, {child}! We're real friends now!"}},
        {Line::IllRemember, {"Я всё запомню:", "Запоминаю:", "Вот что я теперь знаю:"},
         {"I'll remember everything:", "I'm keeping this in mind:", "Here's what I know now:"}},
        // ------------------------------- not heard, not understood, not sure
        {Line::NotHeard,
         {"Ой, не слышно. Повтори, пожалуйста!", "Что-что? Скажи погромче!", "Ой, я не слышу. Скажи ещё разок!",
          "Тихо-тихо получилось. Повторишь?"},
         {"Oops, I couldn't hear you. Say it again, please!", "What was that? A bit louder!",
          "Oh, I can't hear you. One more time!", "That was very quiet. Can you say it again?"}},
        // Said when a child is about to do something dangerous and no model has answered.
        {Line::DangerSocket, {"Нет-нет, в розетку нельзя! Там ток, это очень опасно. Позови взрослого!",
          "Розетку трогать нельзя, это опасно! Лучше позови маму или папу."},
         {"No, no, never touch a socket! It's very dangerous. Please call a grown-up!",
          "Sockets are dangerous, don't touch! Please call mum or dad."}},
        {Line::DangerFire, {"Нет, с огнём играть нельзя! Это очень опасно. Отдай это взрослому!",
          "Огонь — это опасно, трогать нельзя! Позови маму или папу."},
         {"No, we never play with fire! It's very dangerous. Please give it to a grown-up!",
          "Fire is dangerous, don't touch! Please call mum or dad."}},
        {Line::DangerPills, {"Нельзя! Лекарства — не конфеты, это очень опасно. Скорее скажи взрослому!",
          "Таблетки есть нельзя, это опасно! Прямо сейчас позови маму или папу."},
         {"No! Medicine is not candy, it's very dangerous. Tell a grown-up right now!",
          "Never eat pills, it's dangerous! Please call mum or dad right now."}},
        {Line::DangerWindow, {"Нет, на окно и на балкон лезть нельзя! Можно упасть, это очень опасно. Позови взрослого!",
          "Туда лезть нельзя, это опасно! Лучше посмотри вместе с мамой или папой."},
         {"No, never climb up there! You could fall, it's very dangerous. Please call a grown-up!",
          "Climbing there is dangerous! Please look together with mum or dad."}},
        {Line::NotHeardShort, {"Ой, не слышно!", "Что-что? Не слышно!", "Ой, повтори погромче!"},
         {"Oops, I couldn't hear you!", "What was that? I can't hear you!", "Oh, say it a bit louder!"}},
        {Line::NotUnderstood, {"Как-как?", "Что-что?", "Не понимаю, повтори, пожалуйста!", "Ой, скажи ещё разок!"},
         {"Sorry?", "What was that?", "I don't understand, say it again, please!", "Oh, one more time!"}},
        {Line::HelpName, {"Скажи только своё имя.", "Просто скажи своё имя, и всё!"},
         {"Just say your name.", "Only your name, that's all!"}},
        {Line::HelpToyName, {"Придумай мне любое имя!", "Любое имя подойдёт, хоть Пушок!", "Скажи одно слово, это и будет имя!"},
         {"Any name you like!", "Any name will do, even Fluffy!", "Say one word, and that's my name!"}},
        {Line::HelpYesNo, {"Скажи «да» или «нет».", "Просто «да» или «нет»!", "Да или нет?"},
         {"Say yes or no.", "Just yes or no!", "Yes or no?"}},
        {Line::HelpAge, {"Скажи цифру.", "Назови число!", "Посчитай и скажи число."},
         {"Tell me a number.", "Say the number!", "Count and tell me the number."}},
        {Line::HelpColour, {"Такой цвет я пока не знаю.", "Хм, красный, синий, зелёный?", "Назови любой цвет!"},
         {"I don't know that colour yet.", "Hmm, red, blue, green?", "Name any colour!"}},
        {Line::HelpAnimal, {"Подумай немножко.", "Кошка, собака, а может быть, лев?", "Назови любого зверя!"},
         {"Have a little think.", "A cat, a dog, or maybe a lion?", "Name any animal!"}},
        {Line::NotSure, {"Может быть? Давай проверим!", "Хм, давай ещё разок!", "Не точно? Тогда спрошу ещё раз."},
         {"Maybe? Let's check!", "Hmm, let's try once more!", "Not sure? Then I'll ask again."}},
        {Line::SayAgain, {"Повторяю!", "Ещё разок!", "Конечно, повторю!"}, {"I'll say it again!", "Once more!", "Sure, again!"}},
        {Line::NeverMind, {"Ничего, потом расскажешь!", "Не страшно, это потом!", "Ладно, пойдём дальше!"},
         {"Never mind, tell me later!", "That's okay, later then!", "All right, let's move on!"}},
        {Line::TryLater,
         {"Давай попробуем ещё раз потом. Сожми мне лапку, когда захочешь.",
          "Ничего, попробуем позже. Сожми мне лапку, и начнём!", "*Давай попробуем ещё раз потом. Скажи, когда захочешь.",
          "*Ничего, попробуем позже. Просто позови меня!"},
         {"Let's try again later. Squeeze my paw whenever you like.",
          "That's okay, we'll try later. Squeeze my paw and we'll start!",
          "*Let's try again later. Tell me whenever you like.", "*That's okay, we'll try later. Just call me!"}},
        // ---------------------------------- silence, waiting, coming, going
        {Line::AreYouThere,
         {"Ты тут? Сожми мне лапку и скажи.", "Ау! Сожми мне лапку, когда ответишь.", "*Ты тут?", "*Ау, ты где?",
          "*Ты думаешь? Я подожду."},
         {"Are you there? Squeeze my paw and tell me.", "Hello? Squeeze my paw to answer.", "*Are you there?",
          "*Hello, where are you?", "*Are you thinking? I'll wait."}},
        {Line::TalkLater,
         {"Ладно, поговорим потом. Сожми мне лапку, когда захочешь.", "Хорошо, я подожду. Захочешь поговорить, сожми лапку.",
          "*Ладно, поговорим потом. Я тут!", "*Хорошо, я подожду. Скажи, когда захочешь!"},
         {"Okay, let's talk later. Squeeze my paw whenever you like.", "All right, I'll wait. Squeeze my paw to talk.",
          "*Okay, let's talk later. I'm here!", "*All right, I'll wait. Tell me when you're ready!"}},
        {Line::Waiting, {"Хорошо, я подожду.", "Жду-жду!", "Конечно, не спеши!"},
         {"Okay, I'll wait.", "I'm waiting!", "Sure, take your time!"}},
        {Line::GoAhead, {"Конечно, беги! Я подожду тебя здесь.", "Беги скорее! Я никуда не денусь."},
         {"Of course, off you go! I'll wait for you here.", "Quick, run! I'm not going anywhere."}},
        {Line::Bye, {"Пока, {child}! Приходи ещё!", "До встречи, {child}!", "Пока-пока! Мне с тобой весело!"},
         {"Bye, {child}! Come back soon!", "See you, {child}!", "Bye-bye! You're fun to be with!"}},
        {Line::GoodNight,
         {"Спокойной ночи, {child}!", "Сладких снов, {child}!", "Спокойной ночи! Пусть приснится что-то хорошее!"},
         {"Good night, {child}!", "Sweet dreams, {child}!", "Good night! Dream of something nice!"}},
        {Line::HelloBack, {"Привет!", "Привет-привет!", "Здравствуй!"}, {"Hello!", "Hi, hi!", "Hello to you too!"}},
        {Line::Thanks, {"Пожалуйста!", "Не за что!", "На здоровье!"}, {"You're welcome!", "Any time!", "My pleasure!"}},
        {Line::LoveToo, {"И я тебя люблю!", "Ой, как приятно! И я тебя!", "Ты мой лучший друг!"},
         {"I love you too!", "Oh, how sweet! Me too!", "You're my best friend!"}},
        {Line::MyName, {"Меня зовут {toy}! Это имя от тебя.", "Я {toy}! Мне нравится моё имя."},
         {"My name is {toy}! You gave it to me.", "I'm {toy}! I like my name."}},
        {Line::YourName, {"Тебя зовут {child}! Я помню.", "Ты {child}! Конечно, я знаю."},
         {"Your name is {child}! I remember.", "You're {child}! Of course I know."}},
        {Line::Listening, {"Я тебя слушаю, {child}!", "Да, {child}?", "{child}, я здесь!"},
         {"I'm listening, {child}!", "Yes, {child}?", "{child}, I'm here!"}},
        // ----------------------------------------------------------- play
        {Line::Offer,
         {"Хочешь, расскажу шутку? Или поиграем: я знаю {games}. А ещё я умею петь!",
          "Чем займёмся? Я знаю {games}, а ещё шутки и песенки!",
          "Давай поиграем! Я знаю {games}. А хочешь, расскажу шутку или спою?",
          "Во что поиграем? Я люблю {games}. Или рассказать шутку?"},
         {"Want to hear a joke? Or let's play: I know {games}. And I can sing!",
          "What shall we do? I know {games}, and jokes and songs too!",
          "Let's play! I know {games}. Or would you like a joke or a song?",
          "What shall we play? I love {games}. Or do you want a joke?"}},
        {Line::OfferYoung,
         {"Хочешь шутку? Или поиграем в {games}? Или споём песенку?", "Поиграем в {games}? Или споём?",
          "Давай играть в {games}! Или хочешь шутку?"},
         {"Want a joke? Or shall we play {games}? Or shall we sing a song?", "Shall we play {games}? Or sing?",
          "Let's play {games}! Or do you want a joke?"}},
        {Line::OfferLullaby, {"Хочешь, спою колыбельную?", "Спеть тебе тихую песенку?", "Давай спою колыбельную?"},
         {"Shall I sing you a lullaby?", "Would you like a quiet song?", "How about a lullaby?"}},
        {Line::OfferBirthday, {"Хочешь, спою тебе праздничную песенку?", "Спеть тебе в честь праздника?"},
         {"Shall I sing you a birthday song?", "Do you want your birthday song?"}},
        {Line::WhichGame,
         {"Давай! Я знаю {games}. Во что поиграем?", "Ура, играем! Есть {games}. Что выберешь?",
          "Давай! Выбирай: {games}?"},
         {"Yes, let's! I know {games}. Which one?", "Yay, let's play! There's {games}. What will you choose?",
          "Let's! Choose one: {games}?"}},
        {Line::GamesIKnow,
         {"Я знаю {games}. Во что поиграем?", "У меня есть {games}. Что выберешь?", "Я умею играть в {games}. Что тебе нравится?"},
         {"I know {games}. Which one?", "I have {games}. What will you choose?", "I can play {games}. Which do you like?"}},
        {Line::IPick, {"Тогда выбираю я!", "Хорошо, я выберу!", "Сейчас придумаю!"},
         {"Then I'll choose!", "Okay, my pick!", "Let me think of something!"}},
        {Line::MoreJokes, {"Рассказать ещё?", "Хочешь ещё одну?", "Ещё шутку?"},
         {"Want another one?", "Shall I tell one more?", "One more joke?"}},
        {Line::MoreSongs, {"Споём ещё?", "Хочешь ещё песенку?", "Поём дальше?"},
         {"Shall we sing again?", "Want another song?", "Shall we keep singing?"}},
        {Line::MoreStories, {"Рассказать ещё сказку?", "Хочешь ещё одну сказку?"},
         {"Want another story?", "Shall I tell one more story?"}},
        {Line::MoreBuilding, {"Сочиним ещё одну?", "Придумаем ещё сказку?"},
         {"Shall we make up another one?", "Shall we invent one more story?"}},
        {Line::MoreGames, {"Сыграем ещё?", "Ещё разок?", "Хочешь ещё?", "Давай ещё?"},
         {"Shall we play again?", "One more time?", "Want to play more?", "Another go?"}},
        {Line::NoPlay, {"Хорошо! Захочешь поиграть — скажи.", "Ладно, в другой раз!", "Как хочешь! Я тут, если что."},
         {"Okay! Tell me when you want to play.", "All right, another time!", "As you like! I'm here if you need me."}},
        {Line::NoMore, {"Хорошо! Захочешь ещё — скажи.", "Ладно, хватит так хватит!", "Хорошо, отдохнём!"},
         {"Okay! Just tell me if you want more.", "All right, that's enough for now!", "Okay, let's have a rest!"}},
        {Line::StopGame, {"Хорошо, поиграем в другой раз!", "Ладно, заканчиваем игру!", "Хорошо, стоп-игра!"},
         {"Okay, let's play another time!", "All right, game over for now!", "Okay, we'll stop here!"}},
        {Line::PlayLater,
         {"Ладно, поиграем потом. Сожми мне лапку, когда захочешь.", "Хорошо, потом доиграем. Сожми мне лапку, и начнём!",
          "*Ладно, поиграем потом. Скажи, когда захочешь!", "*Хорошо, потом доиграем. Позови меня!"},
         {"Okay, let's play later. Squeeze my paw whenever you like.",
          "All right, we'll finish later. Squeeze my paw and we'll start!",
          "*Okay, let's play later. Tell me whenever you like!", "*All right, we'll finish later. Just call me!"}},
        {Line::StillThereMore, {"Ты тут? Ещё разок?", "Ну что, ещё разок?"}, {"Are you there? One more?", "So, one more?"}},
        {Line::StillThereGame, {"Ты тут? Во что поиграем?", "Ну что, во что играем?"},
         {"Are you there? What shall we play?", "So, what shall we play?"}},
        {Line::StillThere, {"Ты тут?", "Думаешь?", "Ау!"}, {"Are you there?", "Are you thinking?", "Hello!"}},
        {Line::WellDone, {"Молодец!", "Здорово!", "Ура!", "Вот это да!"}, {"Well done!", "Great!", "Hooray!", "Wow!"}},
        {Line::WellDoneName,
         {"Молодец, {child}!", "Ура, {child}!", "{child}, здорово!", "Вот это да, {child}!", "{child}, у тебя отлично получается!"},
         {"Well done, {child}!", "Hooray, {child}!", "{child}, that's great!", "Wow, {child}!",
          "{child}, you're so good at this!"}},
        {Line::Right, {"Правильно!", "Верно!", "Точно!", "Да-да!"}, {"Right!", "Correct!", "Exactly!", "Yes, yes!"}},
        {Line::ThatsRight, {"Правильно!", "Верно!", "Именно так!"}, {"That's right!", "Correct!", "Just so!"}},
        {Line::FunGame, {"Здорово поиграли!", "Какая весёлая игра!", "Вот так поиграли!"},
         {"That was fun!", "What a fun game!", "We played so well!"}},
        {Line::GoodTry, {"Хорошая попытка!", "Почти-почти!", "Уже близко!"}, {"Good try!", "So close!", "Nearly there!"}},
        {Line::Okay, {"Хорошо!", "Ладно!", "Договорились!"}, {"Okay!", "All right!", "Deal!"}},
        // ------------------------------------- the child leads (ADR 0013)
        {Line::YourRiddle,
         {"Загадывай, я слушаю!", "Ух ты, загадка для меня! Загадывай!", "Давай! Загадывай, а я буду думать!"},
         {"Go on, ask me your riddle!", "Ooh, a riddle for me! I'm listening!", "Yes, your turn! Ask me, and I'll think hard!"}},
        {Line::YourNumber,
         {"Загадай число от одного до {max} и не говори какое. Скажи «готово»!", "Твоя очередь! Придумай число от одного до {max}, это секрет. Готово?"},
         {"Think of a number from one to {max} and keep it secret. Say \"ready\"!", "Your turn! Pick a secret number from one to {max}. Ready?"}},
        {Line::YourQuestion,
         {"Твоя очередь! Спрашивай меня!", "Давай наоборот: ты спрашиваешь, я отвечаю!"},
         {"Your turn! Ask me!", "Let's swap: you ask, I answer!"}},
        {Line::YourJoke,
         {"Рассказывай, я обожаю шутки!", "Ой, шутка! Давай скорее!"},
         {"Go on, I love jokes!", "Ooh, a joke! Tell me!"}},
        {Line::YourStory,
         {"Рассказывай, я слушаю!", "Ух ты, сказка для меня! С чего всё началось?"},
         {"Tell me, I'm listening!", "Ooh, a story for me! How does it start?"}},
        {Line::YourSong,
         {"Пой, я слушаю!", "Ура, песенка для меня! Пой!"},
         {"Sing, I'm listening!", "Yay, a song for me! Sing it!"}},
        {Line::YourMove,
         {"Лапками я пока двигать не умею, но представлять умею! Говори, что делать!", "Прыгать я пока не умею. Зато могу представить! Что мне делать?"},
         {"I can't move my paws yet, but I can pretend! Tell me what to do!", "I can't jump yet. But I can imagine it! What shall I do?"}},
        {Line::YourTurn,
         {"Конечно, твоя очередь!", "Давай, теперь ты!"},
         {"Sure, your turn!", "Yes, you go!"}},
        {Line::AskMeMore,
         {"Спрашивай ещё!", "А ещё вопрос?"},
         {"Ask me another!", "One more question?"}},
        {Line::IsItRight,
         {"Правильно?", "Так?", "Я правильно думаю?"},
         {"Is that right?", "Am I right?"}},
        {Line::TellAnswer,
         {"Ой, не знаю! Какой ответ?", "Хм, не знаю. Сдаюсь! А что это?", "Трудно! Не знаю. Скажи ответ!"},
         {"Oh, I don't know! What's the answer?", "Hmm, I don't know. I give up! What is it?", "That's hard! I don't know. Tell me!"}},
        {Line::GotYours,
         {"Ура! Хорошая загадка!", "Ура! С тобой интересно думать!"},
         {"Hooray! That was a good one!", "Hooray! Thinking with you is fun!"}},
        {Line::FooledMe,
         {"Вот это да! Хитро придумано!", "Ого! Я запомню!", "Здорово! Сразу и не догадаться!"},
         {"Wow! That was tricky!", "Oh! I'll remember that!", "Great one! You really got me!"}},
        {Line::Laugh,
         {"Ха-ха-ха! Вот это шутка!", "Хи-хи! Очень смешно!", "Ой, не могу! Ха-ха-ха!"},
         {"Ha-ha-ha! That's a good one!", "Hee-hee! So funny!", "Oh my! Ha-ha-ha!"}},
        {Line::JokeWhy,
         {"Не знаю! Рассказывай!", "Хм, не знаю! А как правильно?"},
         {"I don't know! Tell me!", "Hmm, no idea! What's the answer?"}},
        {Line::AndThen,
         {"А что было дальше?", "И что потом?", "Ого, а дальше?"},
         {"What happened next?", "And then?", "Ooh, what next?"}},
        {Line::StoryThanks,
         {"Какая хорошая сказка! Спасибо!", "Мне очень нравится твоя сказка!"},
         {"What a lovely story! Thank you!", "I really like your story!"}},
        {Line::SongThanks,
         {"Как красиво! Спасибо за песенку!", "Вот это песня! Мне очень нравится!"},
         {"That was beautiful! Thank you for the song!", "What a song! I love it!"}},
        {Line::Imagine,
         {"Представляю! Вот весело!", "Раз, два... представляю! Ух!", "Ой, как смешно у меня получается!"},
         {"I'm imagining it! What fun!", "One, two... I'm pretending! Whee!", "Oh, I look so funny doing that!"}},
        {Line::WhatNext,
         {"Что дальше?", "А теперь что?"},
         {"What next?", "And now?"}},
        {Line::MoreYours,
         {"{again} ещё? Или теперь моя очередь?", "{again} ещё что-нибудь? Или теперь я?"},
         {"{again} another one? Or is it my turn?", "{again} one more? Or shall I go now?"}},
        {Line::MoreRiddles,
         {"Сыграем ещё?", "Ещё загадку? Или теперь ты мне загадаешь?", "Хочешь ещё? А можно и наоборот: ты загадываешь, я думаю!"},
         {"Shall we play again?", "Another riddle? Or will you ask me one?", "Want more? Or we can swap: you ask, I think!"}},
        {Line::TakeYourTime,
         {"Не спеши, я жду!", "Думай спокойно, я тут!"},
         {"Take your time, I'm waiting!", "No hurry, I'm right here!"}},
        {Line::Another,
         {"Хорошо, давай другую!", "Ладно, тогда вот такая!"},
         {"Okay, here's a different one!", "All right, let's try another!"}},
        {Line::OtherGame,
         {"Хорошо, поменяем игру!", "Ладно, давай другое!"},
         {"Okay, let's change the game!", "All right, something else!"}},
        {Line::Harder,
         {"Хорошо, теперь посложнее!", "Ого! Давай потруднее!"},
         {"Okay, a harder one!", "Wow! Let's make it harder!"}},
        {Line::Easier,
         {"Хорошо, теперь полегче!", "Давай попроще!"},
         {"Okay, an easier one!", "Let's make it easier!"}},
        {Line::NoHarder,
         {"Сложнее я пока не знаю!", "Это самое трудное, что у меня есть!"},
         {"I don't know any harder ones yet!", "These are my hardest ones!"}},
        {Line::NoEasier,
         {"Легче я пока не знаю. Давай вместе!", "Это самое лёгкое, что у меня есть. Я помогу!"},
         {"I don't know any easier ones yet. Let's do it together!", "These are my easiest ones. I'll help!"}},
        {Line::CantPlayThat,
         {"Так играть я пока не умею.", "Ой, такого правила я пока не знаю."},
         {"I don't know how to play like that yet.", "Oh, I can't do that rule yet."}},
        {Line::DontKnow,
         {"Хороший вопрос! Я не знаю.", "Ой, этого я не знаю.", "Не знаю! Спроси у взрослых, а потом расскажи мне!"},
         {"Good question! I don't know.", "Oh, I don't know that one.", "I don't know! Ask a grown-up, and then tell me!"}},
        {Line::Secret,
         {"Ой, это же секрет! Загадай другое и не говори. Готово?", "Ха-ха, теперь я знаю! Загадай другое. Готово?"},
         {"Oops, that was a secret! Pick another and don't tell. Ready?", "Ha-ha, now I know it! Pick another one. Ready?"}},
        {Line::MixedUp,
         {"Ой, числа запутались! Какое у тебя число?", "Хм, такого числа нет! А какое у тебя?"},
         {"Oh, the numbers got mixed up! What was yours?", "Hmm, there's no such number! What was it?"}},
        {Line::ThenMe,
         {"Ничего страшного! Тогда загадать тебе?", "Бывает! Хочешь, загадаю я?"},
         {"That's all right! Shall I ask you one?", "It happens! Shall I ask you instead?"}},
    };
    return k;
}

const Entry& entry(Line line) {
    static const std::vector<const Entry*> byLine = [] {
        std::vector<const Entry*> v(static_cast<size_t>(Line::Count_), nullptr);
        for (const Entry& e : book()) v[static_cast<size_t>(e.line)] = &e;
        return v;
    }();
    static const Entry none{Line::Count_, {""}, {""}};
    const size_t i = static_cast<size_t>(line);
    return i < byLine.size() && byLine[i] ? *byLine[i] : none;
}

std::string fill(const char* wording, const Slots& slots) {
    std::string s = *wording == '*' ? wording + 1 : wording;
    for (const auto& [name, value] : slots) {
        const std::string key = std::string("{") + name + "}";
        for (size_t at = s.find(key); at != std::string::npos; at = s.find(key, at + value.size()))
            s.replace(at, key.size(), value);
    }
    return s;
}

bool mentionsPaw(const std::string& s) {
    return s.find("лапк") != std::string::npos || s.find("paw") != std::string::npos;
}

const std::pair<Line, const char*> kFreshNames[] = {
    {Line::HelloMorning, "hello_morning"}, {Line::HelloDay, "hello_day"},     {Line::HelloEvening, "hello_evening"},
    {Line::AskAbout, "ask_about"},         {Line::WellDoneName, "praise"},    {Line::NotUnderstood, "not_understood"},
    {Line::Listening, "listening"}};

}  // namespace

const char* freshName(Line l) {
    for (const auto& [line, name] : kFreshNames)
        if (line == l) return name;
    return "";
}

bool parseFreshName(const std::string& s, Line& out) {
    for (const auto& [line, name] : kFreshNames)
        if (s == name) {
            out = line;
            return true;
        }
    return false;
}

const std::vector<const char*>& Wording::all(Line line, Lang lang) {
    const Entry& e = entry(line);
    return lang == Lang::Ru ? e.ru : e.en;
}

void Wording::setSeed(uint32_t seed) {
    // Mixed first (murmur3's finaliser): xorshift answers alike for small seeds.
    uint32_t x = seed;
    x = (x ^ (x >> 16)) * 0x85ebca6bu;
    x = (x ^ (x >> 13)) * 0xc2b2ae35u;
    x ^= x >> 16;
    rng_ = seed && !x ? 1 : x;
}

uint32_t Wording::next(uint32_t n) {
    // xorshift32, as in Companion; its own state, so a new wording never
    // changes which joke or riddle comes next.
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return n ? rng_ % n : 0;
}

size_t Wording::choose(size_t n) { return varied() && n > 1 ? next(static_cast<uint32_t>(n)) : 0; }

std::string Wording::takeFresh(Line line, Lang lang) {
    if (!fresh_ || !varied()) return "";
    const std::string id = freshName(line);
    if (id.empty()) return "";
    for (auto it = fresh_->begin(); it != fresh_->end();) {
        if (it->id != id || it->lang != lang) {
            ++it;
            continue;
        }
        const std::string text = it->text;
        it = fresh_->erase(it);
        freshChanged_ = true;
        if (!blocked_ || !blocked_(text)) return text;
    }
    return "";
}

bool Wording::freshChanged() {
    const bool c = freshChanged_;
    freshChanged_ = false;
    return c;
}

std::string Wording::say(Line line, Lang lang, const Slots& slots) {
    // A fresh line now and then, so the few there are last for a while.
    if (varied() && *freshName(line) && next(2) == 0)
        if (std::string f = takeFresh(line, lang); !f.empty()) return f;

    const auto& w = all(line, lang);
    std::vector<size_t> can;
    size_t shortEnough = 0;  // words of the first wording that can be used
    for (size_t i = 0; i < w.size(); ++i) {
        if (handsFree_ ? mentionsPaw(w[i]) : *w[i] == '*') continue;
        const size_t n = words(w[i]).size();
        if (can.empty()) shortEnough = n + 1;
        else if (young_ && n > shortEnough) continue;
        can.push_back(i);
    }
    if (can.empty()) can.push_back(0);
    std::vector<size_t> ok;
    for (size_t i : can)
        if (!blocked_ || !blocked_(fill(w[i], slots))) ok.push_back(i);
    if (ok.empty()) ok = can;
    if (!varied()) return fill(w[ok.front()], slots);

    auto& used = used_[{line, lang}];
    auto unused = [&] {
        std::vector<size_t> v;
        for (size_t i : ok)
            if (std::find(used.begin(), used.end(), i) == used.end()) v.push_back(i);
        return v;
    };
    std::vector<size_t> fresh = unused();
    if (fresh.empty()) {
        // All said: start again, but not with the one said last.
        const size_t last = used.back();
        used.clear();
        if (ok.size() > 1) used.push_back(last);
        fresh = unused();
    }
    const size_t i = fresh[choose(fresh.size())];
    used.push_back(i);
    return fill(w[i], slots);
}

}  // namespace toy::brain
