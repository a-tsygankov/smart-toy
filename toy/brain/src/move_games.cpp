// Content of the phase 5 movement games (companion.hpp,
// docs/research/games-and-topics.md): «покажи носик», «повторяй за мной» and
// «замри». The toy cannot see the child, so every move is taken on trust:
// the toy waits a moment and praises, whatever it hears or if it hears nothing.
//
// Add new items at the end of a list: marks refer to the position.
#include "toy/brain/companion.hpp"

namespace toy::brain {

void addMoveGames(std::vector<WordGame>& g) {
    // «Покажи носик» / show me your nose: answer = the praise after the pause.
    g.push_back({"showme", Activity::ShowMe, WordEngine::Move, 2, 4,
                 "«покажи носик»", "show me your nose",
                 "Я говорю, а ты показываешь!", "I say it, and you show me!",
                 "", "", {}, {},
                 {
                     {"Покажи, где у тебя носик!", "Вот он, носик! Молодец!"},
                     {"Где у тебя ушки? Покажи!", "Вот ушки! Умница!"},
                     {"Покажи глазки!", "Вот глазки! Хлоп-хлоп!"},
                     {"Где у тебя ротик?", "Вот ротик! Молодец!"},
                     {"Покажи ручки!", "Вот ручки! Помаши ручками!"},
                     {"Где у тебя ножки? Потопай ножками!", "Топ-топ! Вот ножки!"},
                     {"Покажи животик!", "Вот животик! Здорово!"},
                     {"Где у тебя пальчики? Пошевели пальчиками!", "Вот пальчики! Молодец!"},
                     {"Покажи щёчки!", "Вот щёчки! Умница!"},
                     {"Покажи коленки!", "Вот коленки! Молодец!", {}, false, 3},
                     {"Где у тебя локоть?", "Вот локоть! Здорово!", {}, false, 3},
                     {"Покажи, где макушка!", "Вот макушка! Умница!", {}, false, 3},
                 },
                 {
                     {"Show me your nose!", "There's your nose! Well done!"},
                     {"Where are your ears? Show me!", "There they are! Clever you!"},
                     {"Show me your eyes!", "There are your eyes! Blink, blink!"},
                     {"Where is your mouth?", "There's your mouth! Well done!"},
                     {"Show me your hands!", "There are your hands! Wave hello!"},
                     {"Where are your feet? Stamp your feet!", "Stamp, stamp! There they are!"},
                     {"Show me your tummy!", "There's your tummy! Great!"},
                     {"Where are your fingers? Wiggle your fingers!", "Wiggle, wiggle! Well done!"},
                     {"Show me your cheeks!", "There they are! Clever you!"},
                     {"Show me your knees!", "There are your knees! Well done!", {}, false, 3},
                     {"Where is your elbow?", "There's your elbow! Great!", {}, false, 3},
                     {"Show me the top of your head!", "There it is! Clever you!", {}, false, 3},
                 }});

    // «Повторяй за мной» / copy me. Prompts start in lower case: from 5 the
    // toy puts «пожалуйста» / "please" in front, or leaves it out as a trick.
    g.push_back({"copy", Activity::Copy, WordEngine::Move, 3, 8,
                 "«повторяй за мной»", "copy me",
                 "Повторяй за мной! Я говорю, а ты делаешь.", "Copy me! I say it, and you do it.",
                 "", "", {}, {},
                 {
                     {"подпрыгни три раза!", "Вот это прыжки!"},
                     {"похлопай в ладоши!", "Хлоп-хлоп! Здорово!"},
                     {"потопай ногами!", "Топ-топ! Молодец!"},
                     {"дотронься до носа!", "Отлично!"},
                     {"покружись!", "Ух ты, как кружится!"},
                     {"помаши рукой!", "Привет-привет!"},
                     {"присядь и встань!", "Молодец!"},
                     {"подними руки вверх!", "Выше, до самого неба!"},
                     {"помаши руками, как птичка крыльями!", "Летим!"},
                     {"попрыгай, как зайчик!", "Прыг-скок! Здорово!"},
                     {"сделай большие глаза!", "Ой, какие глаза!"},
                     {"постой на одной ноге!", "Вот это равновесие!", {}, false, 5},
                     {"дотронься до пяточки!", "Отлично!", {}, false, 5},
                     {"походи, как медведь!", "Топ-топ, мишка!", {}, false, 3},
                 },
                 {
                     {"jump three times!", "What great jumps!"},
                     {"clap your hands!", "Clap, clap! Great!"},
                     {"stamp your feet!", "Stamp, stamp! Well done!"},
                     {"touch your nose!", "Brilliant!"},
                     {"spin around!", "Wow, look at you spin!"},
                     {"wave hello!", "Hello, hello!"},
                     {"squat down and stand up!", "Well done!"},
                     {"reach up high!", "Up to the sky!"},
                     {"flap your arms like a bird!", "We're flying!"},
                     {"hop like a bunny!", "Hop, hop! Great!"},
                     {"make big eyes!", "Ooh, what big eyes!"},
                     {"stand on one leg!", "What good balance!", {}, false, 5},
                     {"touch your heel!", "Brilliant!", {}, false, 5},
                     {"walk like a bear!", "Stomp, stomp, little bear!", {}, false, 3},
                 }});

    // «Замри» / freeze: the toy sings a line, then stops with the prompt.
    g.push_back({"freeze", Activity::Freeze, WordEngine::Freeze, 3, 6,
                 "«замри»", "freeze",
                 "Танцуем под песенку! Когда я скажу «Замри!», замираем, а на «Отомри!» танцуем дальше.",
                 "Let's dance to a song! When I say \"Freeze!\", we stop still, and on \"Go!\" we dance again.",
                 "", "", {}, {},
                 {
                     {"Замри!", "Отомри!"},
                     {"Замри, как зайчик!", "Отомри!"},
                     {"Замри, как статуя!", "Отомри!"},
                     {"Замри с поднятыми руками!", "Отомри!"},
                     {"Замри на одной ноге!", "Отомри!", {}, false, 5},
                 },
                 {
                     {"Freeze!", "Go!"},
                     {"Freeze like a bunny!", "Go!"},
                     {"Freeze like a statue!", "Go!"},
                     {"Freeze with your hands up!", "Go!"},
                     {"Freeze on one leg!", "Go!", {}, false, 5},
                 }});
}

}  // namespace toy::brain
