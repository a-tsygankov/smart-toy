// Content of the word games (companion.hpp, docs/research/games-and-topics.md
// phase 1). Russian and English lists are written separately, not translated.
// Rhymes are folk (Russian) or traditional nursery rhymes (English) or our
// own lines; nothing here is from a living or recent author.
//
// Add new items at the end of a list: marks refer to the position.
#include <algorithm>

#include "toy/brain/companion.hpp"
#include "toy/brain/nlu.hpp"

namespace toy::brain {

namespace {

std::vector<WordGame> makeGames() {
    std::vector<WordGame> g;

    // «Съедобное — несъедобное» without the ball.
    g.push_back({"eat", Activity::Eat, WordEngine::YesNo, 2, 6,
                 "«съедобное — несъедобное»", "can you eat it",
                 "Я называю слово, а ты говоришь: едят это или нет.",
                 "I say a word, and you tell me: can you eat it or not?",
                 "Это едят?", "Can you eat it?",
                 {"съедоб", "едят", "можно", "вкусн", "кушают", "yes", "edible", "yummy", "can"},
                 {"несъедоб", "не едят", "нельзя", "не кушают", "no", "not", "can t", "cannot", "yuck"},
                 {
                     {"Яблоко.", "Яблоко едят, оно вкусное!", {}, true, 2},
                     {"Камень.", "Камень не едят, он твёрдый!", {}, false, 2},
                     {"Банан.", "Банан едят!", {}, true, 2},
                     {"Ботинок.", "Ботинок не едят, его надевают на ногу!", {}, false, 2},
                     {"Морковка.", "Морковку едят, и зайчики тоже!", {}, true, 2},
                     {"Мячик.", "Мячик не едят, с ним играют!", {}, false, 2},
                     {"Хлеб.", "Хлеб едят!", {}, true, 2},
                     {"Стул.", "Стул не едят, на нём сидят!", {}, false, 2},
                     {"Суп.", "Суп едят ложкой!", {}, true, 2},
                     {"Мыло.", "Мыло не едят, им моют руки!", {}, false, 3},
                     {"Огурец.", "Огурец едят!", {}, true, 2},
                     {"Карандаш.", "Карандаш не едят, им рисуют!", {}, false, 3},
                     {"Сыр.", "Сыр едят, его любят мышки!", {}, true, 2},
                     {"Подушка.", "Подушку не едят, на ней спят!", {}, false, 2},
                     {"Каша.", "Кашу едят!", {}, true, 2},
                     {"Кубик.", "Кубик не едят, из кубиков строят!", {}, false, 2},
                     {"Груша.", "Грушу едят!", {}, true, 2},
                     {"Шапка.", "Шапку не едят, её надевают на голову!", {}, false, 2},
                 },
                 {
                     {"An apple.", "We eat apples, they're yummy!", {}, true, 2},
                     {"A rock.", "We don't eat rocks, they're hard!", {}, false, 2},
                     {"A banana.", "We eat bananas!", {}, true, 2},
                     {"A shoe.", "We don't eat shoes, we wear them!", {}, false, 2},
                     {"A carrot.", "We eat carrots, and bunnies do too!", {}, true, 2},
                     {"A ball.", "We don't eat balls, we play with them!", {}, false, 2},
                     {"Bread.", "We eat bread!", {}, true, 2},
                     {"A chair.", "We don't eat chairs, we sit on them!", {}, false, 2},
                     {"Soup.", "We eat soup with a spoon!", {}, true, 2},
                     {"Soap.", "We don't eat soap, we wash our hands with it!", {}, false, 3},
                     {"A cucumber.", "We eat cucumbers!", {}, true, 2},
                     {"A crayon.", "We don't eat crayons, we draw with them!", {}, false, 3},
                     {"Cheese.", "We eat cheese, and mice love it!", {}, true, 2},
                     {"A pillow.", "We don't eat pillows, we sleep on them!", {}, false, 2},
                     {"A cookie.", "We eat cookies!", {}, true, 2},
                     {"A block.", "We don't eat blocks, we build with them!", {}, false, 2},
                     {"A pear.", "We eat pears!", {}, true, 2},
                     {"A hat.", "We don't eat hats, we wear them on our heads!", {}, false, 2},
                 }});

    // «Бывает — не бывает»: true and silly claims; the older the child, the
    // more the claims need real knowledge.
    g.push_back({"silly", Activity::Silly, WordEngine::YesNo, 3, 8,
                 "«бывает — не бывает»", "silly or true",
                 "Я говорю, а ты отвечаешь: бывает так или не бывает.",
                 "I say something, and you tell me: is it true or silly?",
                 "Бывает?", "True or silly?",
                 {"бывает", "правда", "так", "true", "yes", "right", "real"},
                 {"не бывает", "небыва", "неправда", "не так", "не правда", "silly", "no", "not", "false", "wrong",
                  "isn t"},
                 {
                     {"Кошка говорит «мяу».", "Да, кошка мяукает!", {}, true, 3, 5},
                     {"Корова лает.", "Не бывает! Корова говорит «му-у»!", {}, false, 3, 5},
                     {"Рыбка плавает в воде.", "Бывает! Рыбки живут в воде.", {}, true, 3, 5},
                     {"Слон летает по небу.", "Не бывает! Слоны ходят по земле.", {}, false, 3},
                     {"Зимой идёт снег.", "Бывает! Зимой снежно.", {}, true, 3},
                     {"Шапку надевают на ногу.", "Не бывает! Шапку надевают на голову.", {}, false, 3, 5},
                     {"Ночью мы спим.", "Бывает! Ночью все спят.", {}, true, 3, 5},
                     {"Машина ест кашу.", "Не бывает! Машине нужен бензин, а не каша.", {}, false, 3, 6},
                     {"Зайчик любит морковку.", "Бывает! Зайчики любят морковку.", {}, true, 3, 5},
                     {"Летом на ёлке растут конфеты.", "Не бывает! На ёлке растут шишки.", {}, false, 4},
                     {"Птички вьют гнёзда.", "Бывает! В гнезде птички выводят птенцов.", {}, true, 4},
                     {"Рыбы ходят по дороге.", "Не бывает! Рыбы плавают.", {}, false, 3, 6},
                     {"У паука восемь лапок.", "Бывает! У паука восемь лапок.", {}, true, 6},
                     {"Пингвины живут в жаркой пустыне.", "Не бывает! Пингвины живут там, где холодно.", {}, false,
                      6},
                     {"Кит — это рыба.", "Не так! Кит — это зверь, он дышит воздухом.", {}, false, 7},
                     {"Солнце — это звезда.", "Бывает! Солнце — самая близкая к нам звезда.", {}, true, 7},
                     {"Летучая мышь — это птица.", "Не так! Летучая мышь — это зверь.", {}, false, 7},
                     {"Лёд тает, когда тепло.", "Бывает! В тепле лёд становится водой.", {}, true, 4},
                 },
                 {
                     {"A cat says meow.", "True! Cats say meow.", {}, true, 3, 5},
                     {"A cow says woof.", "Silly! A cow says moo.", {}, false, 3, 5},
                     {"Fish swim in water.", "True! Fish live in water.", {}, true, 3, 5},
                     {"Elephants fly in the sky.", "Silly! Elephants walk on the ground.", {}, false, 3},
                     {"Snow falls in winter.", "True! Winter is snowy.", {}, true, 3},
                     {"We wear hats on our feet.", "Silly! Hats go on our heads.", {}, false, 3, 5},
                     {"We sleep at night.", "True! Night is for sleeping.", {}, true, 3, 5},
                     {"Cars eat porridge.", "Silly! Cars need fuel, not porridge.", {}, false, 3, 6},
                     {"Bunnies like carrots.", "True! Bunnies love carrots.", {}, true, 3, 5},
                     {"Candy grows on pine trees.", "Silly! Pine cones grow on pine trees.", {}, false, 4},
                     {"Birds build nests.", "True! Baby birds hatch in nests.", {}, true, 4},
                     {"Fish walk down the street.", "Silly! Fish swim.", {}, false, 3, 6},
                     {"A spider has eight legs.", "True! Spiders have eight legs.", {}, true, 6},
                     {"Penguins live in the hot desert.", "Silly! Penguins live where it's cold.", {}, false, 6},
                     {"A whale is a fish.", "Not true! A whale is a mammal, it breathes air.", {}, false, 7},
                     {"The sun is a star.", "True! The sun is the star closest to us.", {}, true, 7},
                     {"A bat is a bird.", "Not true! A bat is a mammal.", {}, false, 7},
                     {"Ice melts when it's warm.", "True! Warm ice turns into water.", {}, true, 4},
                 }});

    // «Доскажи словечко»: folk «потешки» and traditional English nursery
    // rhymes, the last word left for the child.
    g.push_back({"rhyme", Activity::Rhyme, WordEngine::Gap, 3, 6,
                 "«доскажи словечко»", "finish the rhyme",
                 "Я начинаю стишок, а ты говоришь последнее словечко.",
                 "I start a rhyme, and you say the last word.",
                 "", "", {}, {},
                 {
                     {"Ладушки, ладушки! Где были? У …", "бабушки", {"бабуш", "бабул"}},
                     {"Сорока-белобока кашку варила, деток …", "кормила", {"корми", "накорми"}},
                     {"Идёт коза рогатая за малыми …", "ребятами", {"ребят", "ребятк", "детк", "детьм"}},
                     {"Тили-тили-тили-бом! Загорелся кошкин …", "дом", {"дом"}},
                     {"Как у нашего кота шубка очень …", "хороша", {"хорош", "красив"}},
                     {"Солнышко-вёдрышко, выгляни в …", "окошечко", {"окош", "окн"}},
                     {"Петушок, петушок, золотой …", "гребешок", {"гребеш", "гребешок"}},
                     {"Баю-баюшки-баю, не ложися на …", "краю", {"краю", "край"}},
                     {"Водичка, водичка, умой моё …", "личико", {"личик", "лицо", "лиц"}},
                     {"Киска, киска, киска, брысь! На дорожку не …", "садись", {"сади", "сад"}},
                     {"Еду-еду к бабе, к деду на лошадке в красной …", "шапке", {"шапк", "шапоч"}},
                     {"Говорит корова «му»: молока налить …", "кому", {"кому"}},
                     {"Бу-бу-бу, сидит ворон на …", "дубу", {"дуб"}},
                     {"Тень-тень-потетень, выше города …", "плетень", {"плетен", "плетн"}, false, 5},
                 },
                 {
                     {"Twinkle, twinkle, little …", "star", {"star"}},
                     {"Humpty Dumpty sat on a …", "wall", {"wall"}},
                     {"Hickory dickory dock, the mouse ran up the …", "clock", {"clock"}},
                     {"Baa, baa, black sheep, have you any …", "wool", {"wool"}},
                     {"Jack and Jill went up the …", "hill", {"hill"}},
                     {"Hey diddle diddle, the cat and the …", "fiddle", {"fiddle", "violin"}},
                     {"Old MacDonald had a …", "farm", {"farm"}},
                     {"Row, row, row your …", "boat", {"boat"}},
                     {"Rain, rain, go …", "away", {"away"}},
                     {"Pat-a-cake, pat-a-cake, baker's …", "man", {"man"}},
                     {"One, two, buckle my …", "shoe", {"shoe"}},
                     {"Mary had a little …", "lamb", {"lamb"}},
                     {"Little Bo-Peep has lost her …", "sheep", {"sheep"}},
                     {"The itsy bitsy spider went up the water …", "spout", {"spout"}, false, 4},
                 }});

    // «Чей малыш?»: baby animals.
    g.push_back({"babies", Activity::Babies, WordEngine::Transform, 3, 7,
                 "«чей малыш»", "baby animals",
                 "Я называю животное, а ты говоришь, как зовут его малыша.",
                 "I name an animal, and you tell me what its baby is called.",
                 "", "", {}, {},
                 {
                     {"У кошки малыш — это кто?", "котёнок", {"котен", "котят", "котёнок"}},
                     {"У собаки малыш — это кто?", "щенок", {"щен"}},
                     {"У коровы малыш — это кто?", "телёнок", {"телен", "телят", "телоч"}},
                     {"У курицы малыш — это кто?", "цыплёнок", {"цыпл", "цып"}},
                     {"У утки малыш — это кто?", "утёнок", {"утен", "утят"}},
                     {"У свиньи малыш — это кто?", "поросёнок", {"порос"}},
                     {"У лошади малыш — это кто?", "жеребёнок", {"жереб"}},
                     {"У овечки малыш — это кто?", "ягнёнок", {"ягн", "ягненок", "барашек"}},
                     {"У козы малыш — это кто?", "козлёнок", {"козлен", "козлят"}},
                     {"У медведицы малыш — это кто?", "медвежонок", {"медвеж"}},
                     {"У лисы малыш — это кто?", "лисёнок", {"лисен", "лисят"}},
                     {"У зайчихи малыш — это кто?", "зайчонок", {"зайчон", "зайчат", "зайчик"}},
                     {"У лягушки малыш — это кто?", "головастик", {"головаст"}, false, 6},
                 },
                 {
                     {"A cat's baby is called a …?", "kitten", {"kitten", "kitty"}},
                     {"A dog's baby is called a …?", "puppy", {"pupp", "pup"}},
                     {"A cow's baby is called a …?", "calf", {"calf", "calves"}},
                     {"A hen's baby is called a …?", "chick", {"chick"}},
                     {"A duck's baby is called a …?", "duckling", {"duckling"}},
                     {"A pig's baby is called a …?", "piglet", {"piglet"}},
                     {"A horse's baby is called a …?", "foal", {"foal", "colt", "filly"}},
                     {"A sheep's baby is called a …?", "lamb", {"lamb"}},
                     {"A goat's baby is called a …?", "kid", {"kid"}, false, 5},
                     {"A bear's baby is called a …?", "cub", {"cub"}},
                     {"A frog's baby is called a …?", "tadpole", {"tadpole", "froglet"}, false, 6},
                     {"A kangaroo's baby is called a …?", "joey", {"joey"}, false, 7},
                 }});

    // «Скажи наоборот»: opposites.
    g.push_back({"opposites", Activity::Opposites, WordEngine::Transform, 4, 8,
                 "«скажи наоборот»", "opposites",
                 "Я говорю слово, а ты — наоборот.", "I say a word, and you say the opposite.",
                 "", "", {}, {},
                 {
                     {"Большой — а наоборот?", "маленький", {"мален", "мал", "крошеч"}},
                     {"Горячий — а наоборот?", "холодный", {"холод"}},
                     {"День — а наоборот?", "ночь", {"ноч"}},
                     {"Высокий — а наоборот?", "низкий", {"низк", "низен"}},
                     {"Быстрый — а наоборот?", "медленный", {"медлен"}},
                     {"Светлый — а наоборот?", "тёмный", {"темн"}},
                     {"Весёлый — а наоборот?", "грустный", {"грустн", "печальн", "скучн"}},
                     {"Длинный — а наоборот?", "короткий", {"корот"}},
                     {"Мокрый — а наоборот?", "сухой", {"сух"}},
                     {"Громко — а наоборот?", "тихо", {"тих"}},
                     {"Открыть — а наоборот?", "закрыть", {"закр"}},
                     {"Тяжёлый — а наоборот?", "лёгкий", {"легк", "легон"}},
                     {"Старый — а наоборот?", "новый", {"нов", "молод"}},
                     {"Полный — а наоборот?", "пустой", {"пуст"}},
                     {"Вверх — а наоборот?", "вниз", {"вниз", "низ"}},
                     {"Начало — а наоборот?", "конец", {"конец", "конц", "окончан"}, false, 6},
                 },
                 {
                     {"Big. What's the opposite?", "small", {"small", "little", "tiny"}},
                     {"Hot. What's the opposite?", "cold", {"cold", "cool", "freez"}},
                     {"Day. What's the opposite?", "night", {"night"}},
                     {"Tall. What's the opposite?", "short", {"short"}},
                     {"Fast. What's the opposite?", "slow", {"slow"}},
                     {"Light. What's the opposite?", "dark", {"dark", "heavy"}},
                     {"Happy. What's the opposite?", "sad", {"sad", "unhapp", "grump"}},
                     {"Wet. What's the opposite?", "dry", {"dry"}},
                     {"Loud. What's the opposite?", "quiet", {"quiet", "soft", "silent"}},
                     {"Up. What's the opposite?", "down", {"down"}},
                     {"Open. What's the opposite?", "closed", {"clos", "shut"}},
                     {"Full. What's the opposite?", "empty", {"empty"}},
                     {"In. What's the opposite?", "out", {"out"}},
                     {"Old. What's the opposite?", "new", {"new", "young"}},
                     {"Heavy. What's the opposite?", "light", {"light"}},
                     {"Begin. What's the opposite?", "end", {"end", "finish", "stop"}, false, 6},
                 }});

    // «Назови ласково»: Russian diminutives; there is no English game.
    g.push_back({"diminutive", Activity::Diminutive, WordEngine::Transform, 3, 6,
                 "«назови ласково»", "",
                 "Я говорю слово, а ты называешь его ласково, как маленькое.", "",
                 "", "", {}, {},
                 {
                     {"Кот — а ласково?", "котик", {"котик", "котен", "котеноч", "котейк"}},
                     {"Дом — а ласково?", "домик", {"домик", "домиш"}},
                     {"Мяч — а ласково?", "мячик", {"мячик"}},
                     {"Нос — а ласково?", "носик", {"носик"}},
                     {"Стол — а ласково?", "столик", {"столик"}},
                     {"Солнце — а ласково?", "солнышко", {"солныш"}},
                     {"Рука — а ласково?", "ручка", {"ручк", "ручен"}},
                     {"Заяц — а ласково?", "зайчик", {"зайч", "заин", "заюш", "зайк"}},
                     {"Книга — а ласково?", "книжка", {"книжк", "книжеч"}},
                     {"Ложка — а ласково?", "ложечка", {"ложеч"}},
                     {"Гриб — а ласково?", "грибок", {"грибок", "грибоч", "грибк"}},
                     {"Лиса — а ласково?", "лисичка", {"лисич", "лисонь", "лисоньк"}},
                     {"Звезда — а ласково?", "звёздочка", {"звездоч", "звездочк"}},
                     {"Нога — а ласково?", "ножка", {"ножк", "ноженьк"}},
                 },
                 {}});

    // «Один — много»: plural forms, the hard ones included.
    g.push_back({"plural", Activity::Plural, WordEngine::Transform, 5, 8,
                 "«один — много»", "one and many",
                 "Я говорю про одну вещь, а ты — про много.", "I say one thing, and you say many.",
                 "", "", {}, {},
                 {
                     {"Один стул, а много — …?", "стулья", {"стуль"}},
                     {"Один кот, а много — …?", "коты", {"коты", "котов", "котик"}},
                     {"Один дом, а много — …?", "дома", {"дома", "домов", "домик"}},
                     {"Одно ухо, а много — …?", "уши", {"уши", "ушей"}},
                     {"Один человек, а много — …?", "люди", {"люд"}},
                     {"Один ребёнок, а много — …?", "дети", {"дети", "детей", "ребят"}},
                     {"Один глаз, а много — …?", "глаза", {"глаза", "глаз"}},
                     {"Один лист, а много — …?", "листья", {"листь", "листы"}},
                     {"Один друг, а много — …?", "друзья", {"друз"}},
                     {"Одно яблоко, а много — …?", "яблоки", {"яблок"}},
                     {"Одно окно, а много — …?", "окна", {"окна", "окон"}},
                     {"Одно ведро, а много — …?", "вёдра", {"ведра", "ведер"}},
                 },
                 {
                     {"One mouse, and many …?", "mice", {"mice"}},
                     {"One foot, and two …?", "feet", {"feet"}},
                     {"One tooth, and many …?", "teeth", {"teeth"}},
                     {"One child, and many …?", "children", {"children"}},
                     {"One man, and many …?", "men", {"men"}},
                     {"One goose, and many …?", "geese", {"geese"}},
                     {"One sheep, and many …?", "sheep", {"sheep"}},
                     {"One box, and many …?", "boxes", {"boxes"}},
                     {"One leaf, and many …?", "leaves", {"leaves"}},
                     {"One fish, and many …?", "fish", {"fish"}},
                     {"One person, and many …?", "people", {"people", "persons"}},
                     {"One cat, and many …?", "cats", {"cats"}},
                 }});

    // «Какого цвета?»: the screen shows a colour.
    g.push_back({"colour", Activity::Colour, WordEngine::Colour, 2, 4,
                 "«какого цвета»", "what colour",
                 "Смотри на мой экран и говори, какой это цвет.", "Look at my screen and tell me the colour.",
                 "", "", {}, {}, {}, {}});
    return g;
}

// The colours a small child knows, built from colours().
std::vector<WordItem> colourItems(Lang lang) {
    static const char* const ids[] = {"red", "yellow", "green", "blue", "orange", "pink", "white", "black", "purple",
                                       "brown"};
    std::vector<WordItem> v;
    for (const char* id : ids) {
        const Colour* c = findColour(id);
        if (!c) continue;
        const bool late = std::string(id) == "purple" || std::string(id) == "brown";
        v.push_back({lang == Lang::Ru ? "Какой это цвет?" : "What colour is this?", lang == Lang::Ru ? c->ru : c->en,
                     {c->id}, false, late ? 3 : 2});
    }
    return v;
}

}  // namespace

const std::vector<WordGame>& wordGames() {
    static const std::vector<WordGame> k = makeGames();
    return k;
}

const WordGame* findWordGame(Activity a) {
    for (const auto& g : wordGames())
        if (g.activity == a) return &g;
    return nullptr;
}

const WordGame* findWordGame(const std::string& id) {
    for (const auto& g : wordGames())
        if (id == g.id) return &g;
    return nullptr;
}

const std::vector<WordItem>& wordItems(const WordGame& g, Lang lang) {
    if (g.engine == WordEngine::Colour) {
        static const std::vector<WordItem> ru = colourItems(Lang::Ru), en = colourItems(Lang::En);
        return lang == Lang::Ru ? ru : en;
    }
    return lang == Lang::Ru ? g.ru : g.en;
}

}  // namespace toy::brain
