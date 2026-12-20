// Content of the games held back from phases 3 and 4 (companion.hpp,
// docs/research/games-and-topics.md): twenty questions both ways, the secret
// rule and spelling. All of them work offline: the toy's questions and answers
// come from a table of animal traits, rules are checked letter by letter, and
// spelling is a choice between two options shown on the screen.
//
// Add new items at the end of a list: marks refer to the position.
#include "toy/brain/companion.hpp"

namespace toy::brain {

namespace {

// Bits of WordItem::traits, in the order of animalTraits().
enum : uint32_t {
    Insect = 1u << 0, Feathers = 1u << 1, Fly = 1u << 2, Water = 1u << 3, Fur = 1u << 4, Small = 1u << 5,
    Big = 1u << 6, Home = 1u << 7, Meat = 1u << 8, Forest = 1u << 9, Four = 1u << 10, Hot = 1u << 11,
    Pattern = 1u << 12
};

struct Animal {
    const char* ru;
    std::vector<const char*> stemsRu;
    const char* en;  // with an article: "a cat"
    std::vector<const char*> stemsEn;
    uint32_t traits;
};

// Traits are what a child would answer: a hen does not really fly, a dolphin
// eats fish (meat), a cow has spots, a tiger lives in forests and where it is hot.
const std::vector<Animal>& animals() {
    static const std::vector<Animal> k = {
        {"кошка", {"кош", "котик", "котён", "котен"}, "a cat", {"cat", "kitten", "kitty"}, Fur | Home | Meat | Four},
        {"собака", {"собак", "собач", "пёс", "пес"}, "a dog", {"dog", "puppy"}, Fur | Home | Meat | Four},
        {"корова", {"коров"}, "a cow", {"cow"}, Fur | Big | Home | Four | Pattern},
        {"лошадь", {"лошад", "конь", "коня", "лошадк"}, "a horse", {"horse", "pony"}, Fur | Big | Home | Four},
        {"свинья", {"свин", "поросён", "поросен", "хрюш"}, "a pig", {"pig", "piggy"}, Home | Four},
        {"курица", {"куриц", "курочк", "петух"}, "a hen", {"hen", "chicken"}, Feathers | Home},
        {"утка", {"утк", "уточк"}, "a duck", {"duck"}, Feathers | Fly | Water},
        {"овца", {"овц", "овеч", "барашек", "баран"}, "a sheep", {"sheep", "lamb"}, Fur | Home | Four},
        {"коза", {"коза", "козы", "козу", "козоч", "козл"}, "a goat", {"goat"}, Fur | Home | Four},
        {"кролик", {"крол"}, "a rabbit", {"rabbit", "bunny"}, Fur | Home | Four},
        {"волк", {"волк", "волч"}, "a wolf", {"wolf", "wolves"}, Fur | Meat | Forest | Four},
        {"лиса", {"лиса", "лисы", "лису", "лисиц", "лисич"}, "a fox", {"fox"}, Fur | Meat | Forest | Four},
        {"медведь", {"медвед", "мишк"}, "a bear", {"bear"}, Fur | Big | Meat | Forest | Four},
        {"заяц", {"заяц", "зайц", "зайк", "зайч"}, "a hare", {"hare"}, Fur | Forest | Four},
        {"ёж", {"ёж", "ежик", "ёжик", "ежа", "ежи"}, "a hedgehog", {"hedgehog"}, Small | Forest | Four},
        {"белка", {"белк", "бельч"}, "a squirrel", {"squirrel"}, Fur | Small | Forest | Four},
        {"мышь", {"мыш"}, "a mouse", {"mouse", "mice"}, Fur | Small | Four},
        {"лев", {"лев", "льв", "львён"}, "a lion", {"lion"}, Fur | Big | Meat | Four | Hot},
        {"тигр", {"тигр"}, "a tiger", {"tiger"}, Fur | Big | Meat | Forest | Four | Hot | Pattern},
        {"слон", {"слон"}, "an elephant", {"elephant"}, Big | Four | Hot},
        {"жираф", {"жираф"}, "a giraffe", {"giraffe"}, Big | Four | Hot | Pattern},
        {"зебра", {"зебр"}, "a zebra", {"zebra"}, Fur | Big | Four | Hot | Pattern},
        {"обезьяна", {"обезьян", "мартышк"}, "a monkey", {"monkey"}, Fur | Forest | Hot},
        {"крокодил", {"крокодил"}, "a crocodile", {"crocodile", "alligator"}, Water | Big | Meat | Four | Hot},
        {"рыба", {"рыб"}, "a fish", {"fish"}, Water},
        {"акула", {"акул"}, "a shark", {"shark"}, Water | Big | Meat},
        {"кит", {"кит"}, "a whale", {"whale"}, Water | Big},
        {"дельфин", {"дельфин"}, "a dolphin", {"dolphin"}, Water | Big | Meat},
        {"лягушка", {"лягуш", "жаб"}, "a frog", {"frog", "toad"}, Water | Small | Four},
        {"черепаха", {"черепах"}, "a turtle", {"turtle", "tortoise"}, Water | Four},
        {"змея", {"зме", "уж"}, "a snake", {"snake"}, Meat | Hot},
        {"воробей", {"вороб"}, "a sparrow", {"sparrow"}, Feathers | Fly | Small},
        {"ворона", {"ворон"}, "a crow", {"crow"}, Feathers | Fly},
        {"сова", {"сова", "совы", "сову", "совуш", "филин"}, "an owl", {"owl"}, Feathers | Fly | Meat | Forest},
        {"орёл", {"орёл", "орел", "орл"}, "an eagle", {"eagle"}, Feathers | Fly | Meat},
        {"пингвин", {"пингвин"}, "a penguin", {"penguin"}, Water | Feathers | Meat},
        {"пчела", {"пчел"}, "a bee", {"bee", "bees", "bumblebee"}, Insect | Fly | Small | Pattern},
        {"бабочка", {"бабоч"}, "a butterfly", {"butterfl"}, Insect | Fly | Small},
        {"муравей", {"мурав"}, "an ant", {"ant", "ants"}, Insect | Small | Forest},
    };
    return k;
}

std::vector<WordItem> animalItems(Lang lang) {
    std::vector<WordItem> v;
    for (const auto& a : animals()) {
        WordItem it{lang == Lang::Ru ? a.ru : a.en, lang == Lang::Ru ? a.ru : a.en,
                    lang == Lang::Ru ? a.stemsRu : a.stemsEn};
        it.traits = a.traits;
        v.push_back(it);
    }
    return v;
}

}  // namespace

const std::vector<AnimalTrait>& animalTraits() {
    // In the order a child's question is matched: "у него есть перья?" is
    // about feathers before flying, "маленькое" before "больше".
    static const std::vector<AnimalTrait> k = {
        {"Это насекомое?", "Is it an insect?", {"насеком", "жук"}, {"insect", "bug"}},
        {"У него есть перья?", "Does it have feathers?", {"перь", "перо", "птиц"}, {"feather", "bird"}},
        {"Оно умеет летать?", "Can it fly?", {"лета", "летит", "крыл", "полет"}, {"fly", "flies", "flying", "wing"}},
        {"Оно живёт в воде?", "Does it live in water?", {"вод", "плава", "море", "морск", "реке", "речк", "озер"},
         {"water", "swim", "sea", "ocean", "river", "pond"}},
        {"Оно пушистое, с шерстью?", "Does it have fur?", {"шерст", "пушист", "мех", "мохнат"},
         {"fur", "furry", "hair", "hairy", "fluffy"}},
        {"Оно меньше кошки?", "Is it smaller than a cat?", {"маленьк", "меньше", "крошечн", "мелк"},
         {"small", "smaller", "little", "tiny"}},
        {"Оно больше человека?", "Is it bigger than a person?", {"больш", "огромн", "крупн", "высок"},
         {"big", "bigger", "large", "huge", "tall"}},
        {"Оно живёт у людей, дома или на ферме?", "Does it live with people, at home or on a farm?",
         {"домашн", "дом", "ферм", "у людей", "питом"}, {"pet", "farm", "home", "house"}},
        {"Оно ест мясо?", "Does it eat meat?", {"мяс", "хищн", "охот"}, {"meat", "hunt"}},
        {"Оно живёт в лесу?", "Does it live in a forest?", {"лес", "лесу", "джунгл"}, {"forest", "wood", "woods", "jungle"}},
        {"У него четыре лапы?", "Does it have four legs?", {"четыр", "лап", "ног", "копыт"}, {"four", "legs", "paws"}},
        {"Оно живёт там, где жарко?", "Does it live where it's hot?", {"жарк", "африк", "юг", "тропик", "пустын"},
         {"hot", "africa", "desert", "warm"}},
        {"Оно полосатое или пятнистое?", "Does it have stripes or spots?", {"полос", "пятн"}, {"stripe", "spot"}},
    };
    return k;
}

void addHeldGames(std::vector<WordGame>& g) {
    // Twenty questions, the toy guessing: the child thinks of an animal.
    g.push_back({"twenty", Activity::Twenty, WordEngine::Guesser, 7, 99,
                 "«двадцать вопросов»", "twenty questions",
                 "Загадай животное и не говори какое. Я задаю вопросы, а ты отвечаешь «да» или «нет».",
                 "Think of an animal and keep it secret. I'll ask questions, and you answer yes or no.",
                 "", "", {}, {}, animalItems(Lang::Ru), animalItems(Lang::En)});

    // The other way round: the toy has an animal, the child asks.
    g.push_back({"askme", Activity::AskMe, WordEngine::Hider, 9, 99,
                 "«спроси и угадай»", "ask and guess",
                 "Я загадываю животное, а ты задаёшь вопросы, на которые можно ответить «да» или «нет». "
                 "У тебя двадцать вопросов!",
                 "I'm thinking of an animal. Ask me questions I can answer with yes or no. You have twenty questions!",
                 "", "", {}, {}, animalItems(Lang::Ru), animalItems(Lang::En)});

    // «Тайное правило»: «я беру в поход» with a rule the child finds. Prompt:
    // the first examples; answer: the rule said at the end; steps: hints.
    // Russian rules are about letters a word starts with or has, never its
    // ending: "беру машину" changes the ending.
    g.push_back({"rule", Activity::Rule, WordEngine::Rule, 9, 99,
                 "«тайное правило»", "the secret rule",
                 "У меня тайное правило: что-то я беру в поход, а что-то нет. Называй вещи, а я скажу, беру или нет. "
                 "Догадайся, какое правило!",
                 "I have a secret rule: some things can come on my picnic and some can't. Name things, and I'll say "
                 "yes or no. Can you find the rule?",
                 "", "", {}, {},
                 {
                     {"Я беру в поход кошку и кепку, но не беру собаку и шапку.",
                      "беру только то, что начинается на «к».", {}, false, 2, 99,
                      {"компас", "котлету", "корзинку"}, "start:к"},
                     {"Я беру в поход мяч и маму, но не беру папу и куклу.",
                      "беру только то, что начинается на «м».", {}, false, 2, 99,
                      {"морковку", "мыло", "миску"}, "start:м"},
                     {"Я беру в поход рыбу и ручку, но не беру кошку и сок.",
                      "беру только то, где есть буква «р».", {}, false, 2, 99,
                      {"сыр", "карандаш", "термос"}, "has:р"},
                     {"Я беру в поход сок и собаку, но не беру воду и кошку.",
                      "беру только то, что начинается на «с».", {}, false, 2, 99,
                      {"сумку", "сыр", "свитер"}, "start:с"},
                 },
                 {
                     {"I'm taking a ball and a banana, but not an apple or a cake.",
                      "only things that start with B.", {}, false, 2, 99,
                      {"a book", "a bucket", "a blanket"}, "start:b"},
                     {"I'm taking an apple and a balloon, but not a pear or a kite.",
                      "only things with a double letter, like the two Ps in apple.", {}, false, 2, 99,
                      {"a teddy", "some cookies", "a kitten"}, "double"},
                     {"I'm taking a sandwich and some socks, but not a hat or some juice.",
                      "only things that start with S.", {}, false, 2, 99,
                      {"a spoon", "some soap", "a scarf"}, "start:s"},
                     {"I'm taking a puppy and some candy, but not a cat or a cake.",
                      "only things that end with Y.", {}, false, 2, 99,
                      {"a teddy", "some honey", "a pony"}, "end:y"},
                 }});

    // «Как пишется?» / spelling: two options on the screen. Steps: the two
    // options as a child says them, then the explanation; answer: the right
    // option; spec: the caption.
    g.push_back({"spell", Activity::Spell, WordEngine::Spell, 7, 99,
                 "«как пишется»", "spelling",
                 "Проверим, как пишутся слова! Я называю слово, а ты выбираешь букву.",
                 "Let's check some spellings! I say a word, and you choose how it's spelled.",
                 "", "", {}, {},
                 {
                     {"Как пишется «молоко»: через «а» или через «о»?", "о", {}, false, 7, 99,
                      {"а", "о", "«Молоко» пишется через «о»: м-о-локо."}, "м?локо: а или о?"},
                     {"Как пишется «корова»: через «а» или через «о»?", "о", {}, false, 7, 99,
                      {"а", "о", "«Корова» пишется через «о»: к-о-рова."}, "к?рова: а или о?"},
                     {"Как пишется «собака»: через «а» или через «о»?", "о", {}, false, 7, 99,
                      {"а", "о", "«Собака» пишется через «о»: с-о-бака."}, "с?бака: а или о?"},
                     {"Как пишется «медведь»: через «е» или через «и»?", "е", {}, false, 7, 99,
                      {"е", "и", "«Медведь» пишется через «е»: м-е-дведь, он ест мёд."}, "м?дведь: е или и?"},
                     {"Как пишется «лисица»: через «и» или через «е»?", "и", {}, false, 7, 99,
                      {"и", "е", "«Лисица» пишется через «и»: проверяем словом «лис»."}, "л?сица: и или е?"},
                     {"Как пишется «дуб»: на конце «б» или «п»?", "б", {}, false, 7, 99,
                      {"б", "п", "«Дуб» пишется с «б»: проверяем словом «дубы»."}, "ду?: б или п?"},
                     {"Как пишется «гриб»: на конце «б» или «п»?", "б", {}, false, 7, 99,
                      {"б", "п", "«Гриб» пишется с «б»: проверяем словом «грибы»."}, "гри?: б или п?"},
                     {"Как пишется «снег»: на конце «г» или «к»?", "г", {}, false, 7, 99,
                      {"г", "к", "«Снег» пишется с «г»: проверяем словом «снега»."}, "сне?: г или к?"},
                     {"Как пишется «трава»: через «а» или через «о»?", "а", {}, false, 7, 99,
                      {"а", "о", "«Трава» пишется через «а»: проверяем словом «травы»."}, "тр?ва: а или о?"},
                     {"Как пишется «вода»: через «а» или через «о»?", "о", {}, false, 7, 99,
                      {"а", "о", "«Вода» пишется через «о»: проверяем словом «воды»."}, "в?да: а или о?"},
                     {"Как пишется «зима»: через «и» или через «е»?", "и", {}, false, 7, 99,
                      {"и", "е", "«Зима» пишется через «и»: проверяем словом «зимы»."}, "з?ма: и или е?"},
                     {"Как пишется «жираф»: «жи» с буквой «и» или с буквой «ы»?", "и", {}, false, 7, 99,
                      {"и", "ы", "«Жи» и «ши» пишем с буквой «и»: жираф."}, "ж?раф: и или ы?"},
                     {"Как пишется «машина»: «ши» с буквой «и» или с буквой «ы»?", "и", {}, false, 7, 99,
                      {"и", "ы", "«Жи» и «ши» пишем с буквой «и»: машина."}, "маш?на: и или ы?"},
                     {"Как пишется «часы»: «ча» с буквой «а» или с буквой «я»?", "а", {}, false, 7, 99,
                      {"а", "я", "«Ча» и «ща» пишем с буквой «а»: часы."}, "ч?сы: а или я?"},
                     {"Как пишется «щука»: «щу» с буквой «у» или с буквой «ю»?", "у", {}, false, 7, 99,
                      {"у", "ю", "«Чу» и «щу» пишем с буквой «у»: щука."}, "щ?ка: у или ю?"},
                 },
                 {
                     {"How do you spell friend: is it I then E, or E then I?", "ie", {}, false, 7, 99,
                      {"ie", "ei", "Friend is F, R, I, E, N, D: I before E."}, "fr??nd: ie or ei?"},
                     {"How do you spell little: with one T or two?", "two", {}, false, 7, 99,
                      {"one", "two", "Little has two Ts: L, I, T, T, L, E."}, "li?le: t or tt?"},
                     {"How do you spell apple: with one P or two?", "two", {}, false, 7, 99,
                      {"one", "two", "Apple has two Ps: A, P, P, L, E."}, "a?le: p or pp?"},
                     {"How do you spell rabbit: with one B or two?", "two", {}, false, 7, 99,
                      {"one", "two", "Rabbit has two Bs: R, A, B, B, I, T."}, "ra?it: b or bb?"},
                     {"How do you spell happy: with one P or two?", "two", {}, false, 7, 99,
                      {"one", "two", "Happy has two Ps: H, A, P, P, Y."}, "ha?y: p or pp?"},
                     {"How does because end: with S E or with Z E?", "se", {}, false, 7, 99,
                      {"se", "ze", "Because ends with S, E: B, E, C, A, U, S, E."}, "becau?e: s or z?"},
                     {"How do you spell water: with an A or an O after the W?", "a", {}, false, 7, 99,
                      {"a", "o", "Water is W, A, T, E, R."}, "w?ter: a or o?"},
                     {"How does school start: S C H, or S K?", "sch", {}, false, 7, 99,
                      {"sch", "sk", "School starts with S, C, H: S, C, H, O, O, L."}, "s??ool: sch or sk?"},
                     {"How do you spell people: P E O, or P O E?", "eo", {}, false, 7, 99,
                      {"eo", "oe", "People is P, E, O, P, L, E."}, "p??ple: eo or oe?"},
                     {"How do you spell said: with A I, or just E?", "ai", {}, false, 7, 99,
                      {"ai", "e", "Said is S, A, I, D."}, "s?d: ai or e?"},
                 }});
}

}  // namespace toy::brain
