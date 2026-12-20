// Content of the phase 3 word games (companion.hpp, docs/research/
// games-and-topics.md): the toy's vocabulary for word chains and «Города»,
// categories for «Назови три», and things to take for «Я беру в поход».
// Words are lower case, nominative (things to take: the form said after
// "беру"). Places that are disputed or at war are left out of the city lists.
//
// Add new items at the end of a list: marks refer to the position.
#include "toy/brain/companion.hpp"

namespace toy::brain {

namespace {

std::vector<WordItem> wordsOf(std::initializer_list<const char*> ws, int minAge = 2) {
    std::vector<WordItem> v;
    for (const char* w : ws) v.push_back({w, w, {}, false, minAge});
    return v;
}

}  // namespace

void addChainGames(std::vector<WordGame>& g) {
    // «Слова по цепочке» with animals: the next word starts with the last
    // letter of the one before.
    g.push_back({"chain", Activity::Chain, WordEngine::Chain, 6, 99,
                 "«цепочку из животных»", "the animal chain",
                 "Я называю животное, а ты — животное на последнюю букву моего. Потом я на твою!",
                 "I name an animal, and you name one starting with my last letter. Then it's my turn again!",
                 "", "", {}, {},
                 wordsOf({"акула",    "антилопа", "аист",     "альпака",  "бабочка",  "барсук",   "баран",
                          "белка",    "бегемот",  "бобр",     "буйвол",   "бык",      "верблюд",  "волк",
                          "воробей",  "ворона",   "выдра",    "гепард",   "гиена",    "голубь",   "горилла",
                          "гусеница", "гусь",     "дельфин",  "дикобраз", "дятел",    "енот",     "ёж",
                          "ёрш",      "жаба",     "жираф",    "жук",      "журавль",  "заяц",     "зебра",
                          "змея",     "зубр",     "игуана",   "индюк",    "кабан",    "кальмар",  "канарейка",
                          "кенгуру",  "кит",      "коала",    "коза",     "корова",   "кот",      "краб",
                          "крокодил", "кролик",   "крот",     "курица",   "лама",     "лебедь",   "лев",
                          "леопард",  "лиса",     "лось",     "лошадь",   "лягушка",  "медведь",  "морж",
                          "мышь",     "муравей",  "носорог",  "норка",    "обезьяна", "овца",     "окунь",
                          "олень",    "орёл",     "осёл",     "оса",      "осьминог", "павлин",   "панда",
                          "паук",     "пеликан",  "пингвин",  "петух",    "попугай",  "рысь",     "рак",
                          "сова",     "сокол",    "слон",     "собака",   "сом",      "суслик",   "страус",
                          "тигр",     "тюлень",   "тукан",    "утка",     "улитка",   "удав",     "уж",
                          "фазан",    "филин",    "фламинго", "хомяк",    "хорёк",    "цапля",    "цыплёнок",
                          "чайка",    "черепаха", "червяк",   "шакал",    "шимпанзе", "шиншилла", "щука",
                          "щенок",    "эму",      "ящерица",  "як",       "ягуар",    "ястреб",   "ёжик"}),
                 wordsOf({"ant",      "antelope", "alligator", "bat",     "bear",     "beaver",   "bee",
                          "bison",    "butterfly", "camel",    "cat",     "cheetah",  "chicken",  "cow",
                          "crab",     "crocodile", "crow",     "deer",    "dog",      "dolphin",  "donkey",
                          "duck",     "eagle",    "eel",       "elephant", "elk",     "emu",      "falcon",
                          "ferret",   "flamingo", "fox",       "frog",    "giraffe",  "goat",     "goose",
                          "gorilla",  "hamster",  "hedgehog",  "hippo",   "horse",    "hyena",    "iguana",
                          "impala",   "jaguar",   "jellyfish", "kangaroo", "koala",   "ladybird", "lamb",
                          "leopard",  "lion",     "lizard",    "llama",   "lobster",  "mole",     "monkey",
                          "moose",    "mouse",    "newt",      "octopus", "ostrich",  "otter",    "owl",
                          "ox",       "panda",    "parrot",    "peacock", "pelican",  "penguin",  "pig",
                          "pigeon",   "puffin",   "quail",     "rabbit",  "raccoon",  "rat",      "raven",
                          "rhino",    "robin",    "salmon",    "seal",    "shark",    "sheep",    "skunk",
                          "snail",    "snake",    "spider",    "squirrel", "swan",    "tiger",    "toad",
                          "tortoise", "toucan",   "turkey",    "turtle",  "vulture",  "walrus",   "wasp",
                          "whale",    "wolf",     "wombat",    "worm",    "yak",      "zebra",
                          "earthworm", "ermine",  "yellowhammer", "gecko", "kiwi",    "kitten",   "nightingale"})});

    // «Города»: Russian and world cities.
    g.push_back({"cities", Activity::Cities, WordEngine::Chain, 8, 99,
                 "«города»", "cities",
                 "Играем в «Города»: я называю город, а ты — город на его последнюю букву.",
                 "Let's play cities: I name a city, and you name one starting with its last letter.",
                 "", "", {}, {},
                 wordsOf({"москва",       "архангельск",   "астрахань",   "анапа",       "абакан",
                          "амстердам",    "афины",         "анкара",      "берлин",      "барнаул",
                          "белгород",     "брянск",        "бостон",      "брюссель",    "бангкок",
                          "владивосток",  "волгоград",     "воронеж",     "вологда",     "вена",
                          "варшава",      "вашингтон",     "владимир",    "владикавказ", "великий новгород",
                          "гамбург",      "геленджик",     "гатчина",     "гродно",      "дубай",
                          "дублин",       "дели",          "дубна",       "дербент",     "дмитров",
                          "екатеринбург", "ереван",        "ейск",        "женева",      "железноводск",
                          "казань",       "калининград",   "красноярск",  "краснодар",   "киров",
                          "каир",         "киото",         "калуга",      "курск",       "кострома",
                          "лондон",       "лиссабон",      "липецк",      "мурманск",    "минск",
                          "мадрид",       "милан",         "махачкала",   "магадан",     "майкоп",
                          "мюнхен",       "нижний новгород", "новосибирск", "норильск",  "нью-йорк",
                          "ницца",        "нальчик",       "находка",     "неаполь",     "омск",
                          "орёл",         "оренбург",      "осло",        "оттава",      "обнинск",
                          "одинцово",     "пермь",         "псков",       "пенза",       "париж",
                          "прага",        "пекин",         "рим",         "рязань",      "ростов",
                          "рига",         "самара",        "саратов",     "сочи",        "сургут",
                          "смоленск",     "стокгольм",     "сидней",      "тула",        "тверь",
                          "томск",        "тюмень",        "токио",       "торонто",     "таллин",
                          "тамбов",       "таганрог",      "тбилиси",     "уфа",         "ульяновск",
                          "улан-удэ",     "ухта",          "хабаровск",   "хельсинки",   "хьюстон",
                          "ханты-мансийск", "цюрих",       "чебоксары",   "челябинск",   "чита",
                          "череповец",    "шанхай",        "шахты",       "щёлково",     "элиста",
                          "электросталь", "эдинбург",      "юрмала",      "южно-сахалинск", "юрга",
                          "якутск",       "ярославль",     "иркутск",     "ижевск",      "иваново",
                          "флоренция",    "франкфурт",     "златоуст",    "зеленоград",  "гонконг",
                          "оймякон",      "йошкар-ола",    "лас-вегас"}),
                 wordsOf({"amsterdam",  "athens",     "atlanta",    "auckland",      "berlin",     "boston",
                          "bristol",    "brussels",   "cairo",      "chicago",       "cardiff",    "copenhagen",
                          "dallas",     "denver",     "dublin",     "delhi",         "dubai",      "edinburgh",
                          "exeter",     "edmonton",   "florence",   "frankfurt",     "geneva",     "glasgow",
                          "hamburg",    "houston",    "helsinki",   "istanbul",      "inverness",  "jakarta",
                          "kyoto",      "kingston",   "lisbon",     "london",        "leeds",      "liverpool",
                          "lagos",      "lima",       "madrid",     "miami",         "moscow",     "montreal",
                          "manchester", "melbourne",  "mumbai",     "nairobi",       "naples",     "nashville",
                          "nice",       "nottingham", "new york",   "oslo",          "oxford",     "ottawa",
                          "orlando",    "paris",      "prague",     "perth",         "phoenix",    "quebec",
                          "rome",       "riga",       "rio de janeiro", "seattle",   "sydney",     "stockholm",
                          "seoul",      "singapore",  "san francisco", "tokyo",      "toronto",    "tallinn",
                          "utrecht",    "vienna",     "venice",     "vancouver",     "warsaw",     "washington",
                          "wellington", "york",       "yokohama",   "zurich",        "detroit",    "toulouse",
                          "kansas city", "hong kong", "lyon",          "nagoya",
                          "accra",      "algiers",    "riyadh",     "hanoi",         "rotterdam"})});

    // «Назови три…»: a category; steps are words of it the toy can say.
    g.push_back({"three", Activity::Three, WordEngine::Three, 5, 8,
                 "«назови три»", "name three",
                 "Я называю, что искать, а ты называешь три таких слова. Потом я!",
                 "I say a kind of thing, and you name three of them. Then it's my turn!",
                 "", "", {}, {},
                 {
                     {"Назови три фрукта!", "фрукты", {}, false, 5, 99,
                      {"яблоко", "груша", "банан", "апельсин", "мандарин", "персик", "абрикос", "слива", "виноград",
                       "ананас", "киви", "лимон", "манго", "хурма", "гранат", "арбуз", "дыня"}},
                     {"Назови три овоща!", "овощи", {}, false, 5, 99,
                      {"морковь", "картошка", "капуста", "огурец", "помидор", "лук", "свёкла", "кабачок", "перец",
                       "тыква", "редиска", "чеснок", "баклажан", "горох", "кукуруза", "картофель"}},
                     {"Назови трёх птиц!", "птицы", {}, false, 5, 99,
                      {"воробей", "ворона", "голубь", "сова", "орёл", "синица", "снегирь", "ласточка", "аист", "утка",
                       "гусь", "лебедь", "пингвин", "попугай", "курица", "петух", "дятел", "чайка", "страус",
                       "павлин", "фламинго"}},
                     {"Назови три вида транспорта!", "транспорт", {}, false, 6, 99,
                      {"машина", "автобус", "трамвай", "троллейбус", "поезд", "самолёт", "вертолёт", "корабль",
                       "лодка", "велосипед", "самокат", "метро", "ракета", "такси", "мотоцикл", "грузовик",
                       "электричка", "трактор"}},
                     {"Назови три вещи, которые мы надеваем!", "одежда", {}, false, 5, 99,
                      {"куртка", "шапка", "шарф", "варежки", "перчатки", "штаны", "брюки", "платье", "юбка",
                       "футболка", "рубашка", "свитер", "кофта", "носки", "ботинки", "сапоги", "туфли", "кроссовки",
                       "пальто", "шорты", "майка", "пижама", "колготки"}},
                     {"Назови три игрушки!", "игрушки", {}, false, 5, 99,
                      {"мяч", "кукла", "машинка", "кубики", "пирамидка", "мишка", "конструктор", "юла", "паровозик",
                       "мозаика", "пазл", "робот", "барабан", "погремушка", "кораблик", "самолётик", "зайчик"}},
                     {"Назови трёх диких животных!", "дикие животные", {}, false, 5, 99,
                      {"волк", "лиса", "медведь", "заяц", "ёж", "белка", "лось", "кабан", "тигр", "лев", "слон",
                       "жираф", "зебра", "обезьяна", "крокодил", "бегемот", "носорог", "барсук", "енот", "олень"}},
                     {"Назови три вещи на кухне!", "кухня", {}, false, 6, 99,
                      {"ложка", "вилка", "нож", "тарелка", "чашка", "кастрюля", "сковородка", "чайник", "плита",
                       "холодильник", "стол", "стул", "кружка", "миска", "половник", "раковина"}},
                 },
                 {
                     {"Name three fruits!", "fruits", {}, false, 5, 99,
                      {"apple", "pear", "banana", "orange", "peach", "plum", "grape", "pineapple", "kiwi", "lemon",
                       "mango", "cherry", "strawberry", "watermelon", "melon", "apricot", "blueberry", "raspberry"}},
                     {"Name three vegetables!", "vegetables", {}, false, 5, 99,
                      {"carrot", "potato", "cabbage", "cucumber", "tomato", "onion", "beetroot", "pepper", "pumpkin",
                       "peas", "corn", "broccoli", "lettuce", "spinach", "celery", "garlic", "courgette", "zucchini",
                       "beans"}},
                     {"Name three birds!", "birds", {}, false, 5, 99,
                      {"sparrow", "crow", "pigeon", "owl", "eagle", "robin", "duck", "goose", "swan", "penguin",
                       "parrot", "chicken", "hen", "rooster", "woodpecker", "seagull", "ostrich", "peacock",
                       "flamingo", "blackbird"}},
                     {"Name three things that take you places!", "vehicles", {}, false, 6, 99,
                      {"car", "bus", "train", "plane", "helicopter", "ship", "boat", "bike", "bicycle", "scooter",
                       "tram", "truck", "lorry", "taxi", "rocket", "motorbike", "van", "tractor", "subway"}},
                     {"Name three things we wear!", "clothes", {}, false, 5, 99,
                      {"coat", "hat", "scarf", "gloves", "mittens", "trousers", "pants", "jeans", "dress", "skirt",
                       "shirt", "sweater", "jumper", "socks", "shoes", "boots", "trainers", "sneakers", "pyjamas",
                       "jacket", "shorts", "hoodie", "tights"}},
                     {"Name three toys!", "toys", {}, false, 5, 99,
                      {"ball", "doll", "blocks", "teddy", "car", "puzzle", "robot", "train", "kite", "drum",
                       "spinning top", "rattle", "boat", "plane", "bunny", "dinosaur"}},
                     {"Name three wild animals!", "wild animals", {}, false, 5, 99,
                      {"wolf", "fox", "bear", "rabbit", "hedgehog", "squirrel", "moose", "deer", "tiger", "lion",
                       "elephant", "giraffe", "zebra", "monkey", "crocodile", "hippo", "rhino", "badger", "raccoon"}},
                     {"Name three things in a kitchen!", "kitchen", {}, false, 6, 99,
                      {"spoon", "fork", "knife", "plate", "cup", "pan", "pot", "kettle", "cooker", "oven", "fridge",
                       "table", "chair", "mug", "bowl", "sink", "ladle"}},
                 }});

    // «Я беру с собой в поход…»: a list that grows; each says it all again.
    g.push_back({"picnic", Activity::Picnic, WordEngine::Picnic, 5, 10,
                 "«я беру в поход»", "I'm going on a picnic",
                 "Собираемся в поход! Каждый повторяет, что уже взяли, и добавляет своё.",
                 "We're going on a picnic! Each of us says everything already packed and adds one more thing.",
                 "", "", {}, {},
                 wordsOf({"яблоко", "мяч", "панамку", "бутерброд", "сок", "плед", "зонтик", "фонарик", "книжку",
                          "банан", "кепку", "бинокль", "печенье", "воду", "палатку", "удочку", "лопатку", "ведёрко",
                          "компас", "термос"}),
                 wordsOf({"an apple", "a ball", "a sun hat", "a sandwich", "some juice", "a blanket", "an umbrella",
                          "a torch", "a book", "a banana", "a cap", "binoculars", "some cookies", "some water",
                          "a tent", "a fishing rod", "a spade", "a bucket", "a compass", "a flask"})});
}

}  // namespace toy::brain
