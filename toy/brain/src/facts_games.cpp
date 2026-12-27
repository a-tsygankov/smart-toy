// Content of the phase 4 games (companion.hpp, docs/research/
// games-and-topics.md): odd one out, a quiz from checked facts, words on a
// sound, and maths (made up as it goes, so no list).
//
// Quiz facts are only ones that are settled and easy to check; nothing about
// records that change or that sources disagree on (the longest river…).
// A numeric answer is written in digits and the child's number is compared.
//
// Add new items at the end of a list: marks refer to the position.
#include "toy/brain/companion.hpp"

namespace toy::brain {

void addFactGames(std::vector<WordGame>& g) {
    // «Что лишнее?» / odd one out.
    g.push_back({"odd", Activity::Odd, WordEngine::Transform, 5, 8,
                 "«что лишнее»", "odd one out",
                 "Я называю три слова, а ты говоришь, какое лишнее.",
                 "I say three words, and you tell me which one doesn't belong.",
                 "", "", {}, {},
                 {
                     {"Что лишнее: яблоко, груша, мяч?", "мяч", {"мяч"}},
                     {"Что лишнее: кошка, собака, машина?", "машина", {"машин"}},
                     {"Что лишнее: красный, синий, стул?", "стул", {"стул"}},
                     {"Что лишнее: ложка, вилка, кукла?", "кукла", {"кукл"}},
                     {"Что лишнее: шапка, шарф, огурец?", "огурец", {"огур"}},
                     {"Что лишнее: самолёт, вертолёт, корова?", "корова", {"коров"}},
                     {"Что лишнее: роза, ромашка, ботинок?", "ботинок", {"ботин"}},
                     {"Что лишнее: один, два, кот?", "кот", {"кот"}},
                     {"Что лишнее: зима, лето, стол?", "стол", {"стол"}},
                     {"Что лишнее: молоко, сок, камень?", "камень", {"камен", "камн"}},
                     {"Что лишнее: воробей, ворона, рыба?", "рыба", {"рыб"}},
                     {"Что лишнее: карандаш, ручка, банан?", "банан", {"банан"}},
                     {"Что лишнее: лев, тигр, автобус?", "автобус", {"автобус"}},
                     {"Что лишнее: морковь, капуста, утюг?", "утюг", {"утюг"}},
                     {"Что лишнее: снег, лёд, огонь?", "огонь", {"огон", "огн"}, false, 6},
                     {"Что лишнее: кит, дельфин, акула? Подумай, кто из них не зверь.", "акула", {"акул"}, false, 8},
                 },
                 {
                     {"Which one doesn't belong: apple, pear, ball?", "ball", {"ball"}},
                     {"Which one doesn't belong: cat, dog, car?", "car", {"car"}},
                     {"Which one doesn't belong: red, blue, chair?", "chair", {"chair"}},
                     {"Which one doesn't belong: spoon, fork, doll?", "doll", {"doll"}},
                     {"Which one doesn't belong: hat, scarf, cucumber?", "cucumber", {"cucumber"}},
                     {"Which one doesn't belong: plane, helicopter, cow?", "cow", {"cow"}},
                     {"Which one doesn't belong: rose, daisy, boot?", "boot", {"boot"}},
                     {"Which one doesn't belong: one, two, cat?", "cat", {"cat"}},
                     {"Which one doesn't belong: winter, summer, table?", "table", {"table"}},
                     {"Which one doesn't belong: milk, juice, stone?", "stone", {"stone", "rock"}},
                     {"Which one doesn't belong: sparrow, crow, fish?", "fish", {"fish"}},
                     {"Which one doesn't belong: pencil, pen, banana?", "banana", {"banana"}},
                     {"Which one doesn't belong: lion, tiger, bus?", "bus", {"bus"}},
                     {"Which one doesn't belong: carrot, cabbage, iron?", "iron", {"iron"}},
                     {"Which one doesn't belong: snow, ice, fire?", "fire", {"fire"}, false, 6},
                     {"Which one doesn't belong: whale, dolphin, shark? Think which one isn't a mammal.", "shark",
                      {"shark"}, false, 8},
                 }});

    // «Викторина» / quiz: checked facts only.
    g.push_back({"quiz", Activity::Quiz, WordEngine::Transform, 7, 99,
                 "«викторину»", "a quiz",
                 "Викторина! Я задаю вопрос, а ты отвечаешь.", "Quiz time! I ask, and you answer.",
                 "", "", {}, {},
                 {
                     {"Какая планета самая большая в Солнечной системе?", "Юпитер", {"юпитер"}},
                     {"Сколько ног у паука?", "8", {}},
                     {"Какое животное самое большое на Земле?", "синий кит", {"кит"}},
                     {"Как называется звезда, которая ближе всех к Земле?", "Солнце", {"солнц"}},
                     {"Сколько дней в неделе?", "7", {}},
                     {"Сколько месяцев в году?", "12", {}},
                     {"Какая птица не умеет летать, но отлично плавает?", "пингвин", {"пингвин"}},
                     {"Из чего делают сыр?", "из молока", {"молок"}},
                     {"Как называется спутник Земли, который светит ночью?", "Луна", {"лун"}},
                     {"Сколько цветов у радуги?", "7", {}},
                     {"Какой океан самый большой?", "Тихий", {"тих"}},
                     {"Какое время года наступает после зимы?", "весна", {"весн"}},
                     {"Какое животное называют кораблём пустыни?", "верблюд", {"верблюд"}},
                     {"Как называется домик пчёл?", "улей", {"уле", "ульи", "улья"}},
                     {"Сколько сторон у треугольника?", "3", {}},
                     {"Как называется самая высокая гора в мире?", "Эверест", {"эверест", "джомолунгм"}, false, 8},
                     {"Какая страна самая большая в мире?", "Россия", {"росси"}, false, 8},
                     {"Сколько лапок у насекомого?", "6", {}, false, 8},
                     {"Какой газ нам нужно вдыхать, чтобы жить?", "кислород", {"кислород"}, false, 9},
                     {"Сколько минут в одном часе?", "60", {}},
                 },
                 {
                     {"Which planet is the biggest in our solar system?", "Jupiter", {"jupiter"}},
                     {"How many legs does a spider have?", "8", {}},
                     {"What is the biggest animal on Earth?", "the blue whale", {"whale"}},
                     {"What is the star closest to Earth called?", "the Sun", {"sun"}},
                     {"How many days are there in a week?", "7", {}},
                     {"How many months are there in a year?", "12", {}},
                     {"Which bird can't fly but swims really well?", "a penguin", {"penguin"}},
                     {"What is cheese made from?", "milk", {"milk"}},
                     {"What do we call the Earth's moon that shines at night?", "the Moon", {"moon"}},
                     {"How many colours are in a rainbow?", "7", {}},
                     {"Which ocean is the biggest?", "the Pacific", {"pacific"}},
                     {"Which season comes after winter?", "spring", {"spring"}},
                     {"Which animal is called the ship of the desert?", "the camel", {"camel"}},
                     {"What do we call the home of bees?", "a hive", {"hive", "beehive"}},
                     {"How many sides does a triangle have?", "3", {}},
                     {"What is the highest mountain in the world?", "Mount Everest", {"everest"}, false, 8},
                     {"Which country is the biggest in the world?", "Russia", {"russia"}, false, 8},
                     {"How many legs does an insect have?", "6", {}, false, 8},
                     {"Which gas do we need to breathe in to live?", "oxygen", {"oxygen"}, false, 9},
                     {"How many minutes are there in an hour?", "60", {}},
                 }});

    // «Слово на звук» / a word starting with a sound (the answer is the letter).
    g.push_back({"sounds", Activity::Sounds, WordEngine::Letter, 5, 8,
                 "«слово на звук»", "words on a sound",
                 "Я называю звук, а ты придумываешь слово, которое на него начинается.",
                 "I say a sound, and you think of a word that starts with it.",
                 "", "", {}, {},
                 {
                     {"Назови слово, которое начинается на звук «м»!", "м"},
                     {"Назови слово, которое начинается на звук «с»!", "с"},
                     {"Назови слово, которое начинается на звук «к»!", "к"},
                     {"Назови слово, которое начинается на звук «п»!", "п"},
                     {"Назови слово, которое начинается на звук «б»!", "б"},
                     {"Назови слово, которое начинается на звук «д»!", "д"},
                     {"Назови слово, которое начинается на звук «л»!", "л"},
                     {"Назови слово, которое начинается на звук «р»!", "р"},
                     {"Назови слово, которое начинается на звук «т»!", "т"},
                     {"Назови слово, которое начинается на звук «н»!", "н"},
                     {"Назови слово, которое начинается на звук «а»!", "а"},
                     {"Назови слово, которое начинается на звук «о»!", "о"},
                     {"Назови слово, которое начинается на звук «ш»!", "ш"},
                     {"Назови слово, которое начинается на звук «з»!", "з"},
                 },
                 {
                     {"Say a word that starts with the sound \"m\"!", "m"},
                     {"Say a word that starts with the sound \"s\"!", "s"},
                     {"Say a word that starts with the sound \"b\"!", "b"},
                     {"Say a word that starts with the sound \"d\"!", "d"},
                     {"Say a word that starts with the sound \"p\"!", "p"},
                     {"Say a word that starts with the sound \"t\"!", "t"},
                     {"Say a word that starts with the sound \"r\"!", "r"},
                     {"Say a word that starts with the sound \"l\"!", "l"},
                     {"Say a word that starts with the sound \"f\"!", "f"},
                     {"Say a word that starts with the sound \"h\"!", "h"},
                     {"Say a word that starts with the sound \"g\"!", "g"},
                     {"Say a word that starts with the sound \"w\"!", "w"},
                     {"Say a word that starts with the sound \"n\"!", "n"},
                 }});

    // «Посчитаем» / maths: questions made up for the band as the game goes.
    g.push_back({"maths", Activity::Maths, WordEngine::Maths, 5, 99,
                 "«посчитаем»", "maths",
                 "Давай посчитаем! Я спрашиваю, а ты считаешь.", "Let's do some sums! I ask, and you work it out.",
                 "", "", {}, {}, {}, {}});
    // Homework: the child brings the sums (ADR 0021). No items, so it is never offered.
    g.push_back({"homework", Activity::Homework, WordEngine::Homework, 7, 99, "«домашка»", "homework", "", "", "", "", {}, {}, {}, {}});
}

}  // namespace toy::brain
