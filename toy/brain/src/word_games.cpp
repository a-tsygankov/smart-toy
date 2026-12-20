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

void addChainGames(std::vector<WordGame>& g);  // chain_games.cpp
void addFactGames(std::vector<WordGame>& g);   // facts_games.cpp
void addHeldGames(std::vector<WordGame>& g);   // held_games.cpp
void addMoveGames(std::vector<WordGame>& g);   // move_games.cpp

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
    // Phase 2. Stories with questions (dialogic reading): folk tales retold
    // in our own words, with happy endings for the young.
    g.push_back({"story", Activity::Story, WordEngine::Story, 3, 6,
                 "«сказку с вопросами»", "a story with questions",
                 "Слушай сказку! А я буду тебя спрашивать.", "Listen to a story! I'll ask you questions as we go.",
                 "", "", {}, {},
                 {
                     {"Посадил дед репку. Выросла репка большая-пребольшая!",
                      "Мышка за кошку, кошка за Жучку, Жучка за внучку, внучка за бабку, бабка за дедку, дедка за "
                      "репку — тянут-потянут и вытянули репку! Вот что значит дружно. Конец!",
                      {}, false, 3, 6,
                      {"Стал дед репку тянуть: тянет-потянет, вытянуть не может. Как думаешь, кого он позовёт на "
                       "помощь?",
                       "Позвал дед бабку, бабка — внучку, внучка — Жучку. Тянут-потянут — не вытянут! Кто ещё может "
                       "помочь?",
                       "Позвала Жучка кошку, а кошка — мышку. А мышка совсем маленькая. Как думаешь, получится у них?"}},
                     {"Испекла бабушка колобок и положила на окошко остывать.",
                      "А колобок был умный: «Нет, лиса, мне домой пора!» — и покатился к бабушке и дедушке. Конец!",
                      {}, false, 3, 6,
                      {"Колобок полежал-полежал да и покатился по дорожке! Как думаешь, кого он встретит в лесу?",
                       "Встретил колобок зайчика, потом волка и медведя и от всех укатился с весёлой песенкой. А кто, "
                       "по-твоему, самый хитрый в лесу?",
                       "Вот и лиса! Лиса говорит: «Сядь ко мне на носок, спой ещё разок». Что ты посоветуешь "
                       "колобку?"}},
                     {"Стоит в поле теремок, он не низок, не высок.",
                      "Звери подумали и построили новый теремок, большой-пребольшой, чтобы всем хватило места. Конец!",
                      {}, false, 3, 6,
                      {"Прибежала мышка-норушка: «Кто в теремочке живёт?» Никого! Стала мышка там жить. Кто, как "
                       "думаешь, прибежит следующим?",
                       "Прискакала лягушка-квакушка, потом зайчик-побегайчик и лисичка-сестричка. Всем места хватило! "
                       "А кого ты хочешь позвать в теремок?",
                       "А потом пришёл медведь. Медведь большой, а теремок маленький! Что же делать?"}},
                 },
                 {
                     {"Once upon a time, three little pigs each built a house.",
                      "The wolf huffed and puffed, but the brick house stood strong. The wolf gave up and went away, "
                      "and the three pigs had a party. The end!",
                      {}, false, 3, 6,
                      {"The first pig built a house of straw. Do you think a straw house is strong?",
                       "Whoosh! The wind blew the straw house down, so the pig ran to the house of sticks. What do "
                       "you think happened next?",
                       "The stick house fell down too! So the pigs ran to the house of bricks. What would you build a "
                       "house from?"}},
                     {"A little red hen found some grains of wheat.",
                      "The hen said, \"Next time, help me work, and then we'll all share!\" And next time, everyone "
                      "helped. The end!",
                      {}, false, 3, 6,
                      {"\"Who will help me plant the wheat?\" she asked. \"Not I,\" said the cat, the dog and the duck. "
                       "Was that kind of them?",
                       "So the hen planted it, cut it and made flour all by herself. Then she baked bread. Mmm! How "
                       "do you think it smelled?",
                       "\"Who will help me eat the bread?\" \"I will!\" said everyone. What do you think the hen "
                       "said?"}},
                     {"Goldilocks went for a walk in the woods and found a little house.",
                      "Goldilocks said sorry to the bears, and they all had fresh porridge together. The end!",
                      {}, false, 3, 6,
                      {"Inside were three bowls of porridge: one too hot, one too cold and one just right. Which one "
                       "would you eat?",
                       "Then she sat on three chairs, and the tiny one broke! Oops. What should she do now?",
                       "Then the three bears came home and found Goldilocks asleep in a little bed! How do you think "
                       "she felt when she woke up?"}},
                 }});

    // Pretend play: the toy asks for help, the child leads.
    g.push_back({"pretend", Activity::Pretend, WordEngine::Story, 3, 6,
                 "«понарошку»", "pretend play",
                 "Давай играть понарошку!", "Let's play pretend!",
                 "", "", {}, {},
                 {
                     {"Ой, у меня лапка болит! Ты доктор, а я пациент.",
                      "Ура, лапка совсем не болит! Спасибо, доктор, ты самый лучший доктор!", {}, false, 3, 6,
                      {"Доктор, посмотри мою лапку. Что там?", "А что нужно сделать, чтобы лапка не болела?",
                       "Спасибо, доктор! А что мне делать дома?"}},
                     {"Давай играть в магазин! Ты продавец, а я покупатель.",
                      "Спасибо большое! Приду к вам завтра ещё. До свидания!", {}, false, 3, 6,
                      {"Здравствуйте! Что у вас сегодня продаётся?", "Как интересно! А сколько это стоит?",
                       "Хорошо, беру! А что ещё у вас есть вкусного?"}},
                     {"Давай полетим в космос! Наша ракета уже готова.",
                      "Мягкая посадка! Какое было путешествие! Конец полёта.", {}, false, 3, 6,
                      {"Пристегнись! Считаем вместе: три, два, один… Пуск! Что ты видишь в окошко?",
                       "Мы на Луне! Что будем здесь делать?", "Пора домой! Что ты расскажешь дома про наш полёт?"}},
                 },
                 {
                     {"Ouch, my paw hurts! You be the doctor, and I'll be the patient.",
                      "Hooray, my paw feels all better! Thank you, doctor, you're the best!", {}, false, 3, 6,
                      {"Doctor, can you look at my paw? What do you see?", "What should we do so it stops hurting?",
                       "Thank you, doctor! What should I do at home?"}},
                     {"Let's play shop! You're the shopkeeper, and I'm buying.",
                      "Thank you so much! I'll come back tomorrow. Bye-bye!", {}, false, 3, 6,
                      {"Hello! What are you selling today?", "Ooh, how much is it?",
                       "I'll take it! What else do you have that's yummy?"}},
                     {"Let's fly to space! Our rocket is ready.", "Soft landing! What a trip! The end of our flight.",
                      {}, false, 3, 6,
                      {"Buckle up! Let's count: three, two, one… Blast off! What can you see out of the window?",
                       "We're on the moon! What shall we do here?", "Time to go home! What will you tell everyone "
                       "about our trip?"}},
                 }});

    // «Что лучше?» / would you rather: no right answer. The toy's own choice
    // avoids gendered Russian forms ("я бы выбрал").
    g.push_back({"choose", Activity::Choose, WordEngine::Open, 5, 99,
                 "«что лучше»", "would you rather",
                 "Я спрашиваю, что лучше, а ты выбираешь. Тут нет неправильных ответов!",
                 "I ask which you'd rather, and you choose. There are no wrong answers!",
                 "", "", {}, {},
                 {
                     {"Что лучше: уметь летать или дышать под водой?", "А мне хочется летать и смотреть на всё сверху!"},
                     {"Что лучше: жить в домике на дереве или в замке?", "Мне нравится домик на дереве: там поют птички."},
                     {"Что лучше: дружить с дракончиком или с единорогом?",
                      "Мне больше нравится дракончик: зимой он греет, как печка!"},
                     {"Что лучше: чтобы всегда было лето или всегда зима?",
                      "Мне нравится лето, но без снеговиков было бы грустно!"},
                     {"Что лучше: быть огромным, как слон, или крошечным, как мышка?",
                      "Мне интересно быть мышкой: можно спрятаться где угодно!"},
                     {"Что лучше: разговаривать с животными или становиться невидимкой?",
                      "Мне хочется разговаривать с животными. Интересно, о чём думают котики!"},
                     {"Что лучше: полететь на Луну или опуститься на дно океана?",
                      "Мне хочется на дно океана: там столько рыбок!"},
                     {"Что лучше: каждый день есть только мороженое или только пиццу?",
                      "Мороженое! Но, наверное, через день захочется супа."},
                 },
                 {
                     {"Would you rather fly or breathe underwater?", "I'd rather fly and see everything from above!"},
                     {"Would you rather live in a tree house or a castle?", "I'd pick the tree house: birds sing there."},
                     {"Would you rather have a pet dragon or a unicorn?",
                      "A dragon for me: it would keep me warm in winter!"},
                     {"Would you rather have summer all year or winter all year?",
                      "I like summer, but no snowmen would be sad!"},
                     {"Would you rather be as big as an elephant or as tiny as a mouse?",
                      "I'd be a mouse: I could hide anywhere!"},
                     {"Would you rather talk to animals or be invisible?",
                      "I'd talk to animals. I wonder what cats think about!"},
                     {"Would you rather fly to the moon or dive to the bottom of the sea?",
                      "The bottom of the sea for me: so many fish!"},
                     {"Would you rather eat only ice cream or only pizza for a week?",
                      "Ice cream! But I'd probably miss soup by Tuesday."},
                 }});

    // «Что было бы, если…» / what if: imagination and opinion, from seven.
    g.push_back({"whatif", Activity::WhatIf, WordEngine::Open, 7, 99,
                 "«что было бы, если»", "what if",
                 "Давай пофантазируем! Я спрашиваю, а ты придумываешь.", "Let's imagine! I ask, and you make it up.",
                 "", "", {}, {},
                 {
                     {"Что было бы, если бы кошки умели говорить?",
                      "Мне кажется, они бы всё время просили молока и рассказывали свои сны."},
                     {"Что было бы, если бы не было ночи?", "Наверное, все бы очень устали. Ночь нужна, чтобы отдыхать."},
                     {"Что было бы, если бы у людей были крылья?", "Наверное, никто бы не ездил на автобусе!"},
                     {"Что было бы, если бы игрушки оживали ночью?", "Тогда каждую ночь у нас был бы праздник!"},
                     {"Что было бы, если бы дождь шёл из лимонада?", "Все бы ходили липкие, но довольные!"},
                     {"Что было бы, если бы можно было на один день стать великаном?",
                      "Можно было бы перешагивать через реки!"},
                     {"Что было бы, если бы деревья умели ходить?",
                      "Наверное, лес каждое утро стоял бы на новом месте!"},
                     {"Что было бы, если бы в школе учились динозавры?", "Им бы понадобились очень большие парты!"},
                 },
                 {
                     {"What if cats could talk?", "I think they'd ask for milk all day and tell us their dreams."},
                     {"What if there was no night?", "Everyone would be so tired. Night is for resting."},
                     {"What if people had wings?", "Then nobody would take the bus!"},
                     {"What if toys came alive at night?", "Then every night would be a party!"},
                     {"What if rain was lemonade?", "Everyone would be sticky, but happy!"},
                     {"What if you could be a giant for one day?", "You could step over rivers!"},
                     {"What if trees could walk?", "The forest would be somewhere new every morning!"},
                     {"What if dinosaurs went to school?", "They'd need really big desks!"},
                 }});

    // «Сочиним сказку» / story builder: one sentence each.
    g.push_back({"build", Activity::Build, WordEngine::Builder, 5, 99,
                 "«сочиним сказку»", "make up a story",
                 "Давай сочиним сказку! Я начну, а ты продолжишь.", "Let's make up a story! I'll start, and you go on.",
                 "", "", {}, {},
                 {
                     {"Жил-был маленький дракончик, который боялся темноты.",
                      "И с тех пор дракончик больше не боялся темноты. Конец!", {}, false, 5, 99,
                      {"И тут на небе зажглась первая звёздочка.", "Вдруг из-за куста выглянул ёжик с фонариком.",
                       "А потом подул тёплый ветер и запахло пирогами.", "И все вместе они пошли дальше."}},
                     {"Однажды котёнок нашёл на крыше волшебный ключик.",
                      "Вот так ключик привёл котёнка к самым настоящим друзьям. Конец!", {}, false, 5, 99,
                      {"Ключик вдруг тихонько зазвенел.", "И тут на крышу прилетела весёлая ворона.",
                       "А внизу кто-то постучал в маленькую дверцу.", "И дверца со скрипом открылась."}},
                     {"В одном городе жил робот, который очень хотел научиться смеяться.",
                      "И робот засмеялся так звонко, что засмеялся весь город. Конец!", {}, false, 5, 99,
                      {"Однажды утром он услышал, как смеются дети.", "Тогда робот решил спросить совета у кошки.",
                       "Кошка подумала и показала ему смешной фокус.", "У робота внутри что-то защекотало."}},
                 },
                 {
                     {"Once upon a time there was a little dragon who was afraid of the dark.",
                      "And from then on, the little dragon was never afraid of the dark again. The end!", {}, false, 5,
                      99,
                      {"Just then, the first star lit up in the sky.", "Suddenly a hedgehog with a torch peeked out.",
                       "Then a warm wind blew, and it smelled of pies.", "And they all went on together."}},
                     {"One day a kitten found a magic key on the roof.",
                      "And so the little key led the kitten to real friends. The end!", {}, false, 5, 99,
                      {"The key began to jingle softly.", "Just then a cheerful crow landed on the roof.",
                       "Down below, someone knocked on a tiny door.", "And the door creaked open."}},
                     {"In a big city lived a robot who really wanted to learn to laugh.",
                      "And the robot laughed so loudly that the whole city laughed too. The end!", {}, false, 5, 99,
                      {"One morning he heard children laughing.", "So the robot asked a cat for advice.",
                       "The cat thought hard and showed him a funny trick.", "Something inside the robot tickled."}},
                 }});
    addChainGames(g);
    addFactGames(g);
    addHeldGames(g);
    addMoveGames(g);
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
