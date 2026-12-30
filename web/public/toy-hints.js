// The words of the toy's popup hints, English beside Russian, for both
// simulators and the pages beside them. The interface's own are in
// sim-ui/src/hint-words.ts. web/test/hints.test.mjs checks that no language is missing.
const hint = (en, ru) => ({ en, ru });

/** Reasons and subjects of a mark, by the topic's id. */
export const TOPIC = {
  too_hard: hint("Too hard for this child. Counts for this child only.", "Слишком сложно для этого ребёнка. Учтём только для него."),
  too_easy: hint("Too easy for this child. Counts for this child only.", "Слишком просто для этого ребёнка. Учтём только для него."),
  scary: hint("Could frighten a child. The toy won't say it again to anyone in the family.", "Может напугать. Игрушка больше не скажет такого никому в семье."),
  rude: hint("Not how to talk to a child. Counts for the whole family.", "С детьми так не говорят. Учтём для всей семьи."),
  not_funny: hint("A joke that doesn't work.", "Шутка не получилась."),
  wrong_for_age: hint("Fine for another age, not for this one.", "Для другого возраста годится, для этого нет."),
  wrong_fact: hint("It isn't true.", "Это неправда."),
  other: hint("Anything else about this line.", "Что-то ещё про эту реплику."),
  speech: hint("It heard the wrong words, or the voice sounds off.", "Не так расслышала или голос звучит странно."),
  behaviour: hint("What the toy did, rather than what it said.", "Не слова, а то, что игрушка сделала."),
  bug: hint("An error, a freeze, a wrong picture.", "Ошибка, зависание, не та картинка."),
  ui: hint("The buttons, the layout, the words on them.", "Кнопки, расположение, подписи."),
  idea: hint("Something to add or change.", "Что добавить или поменять."),
};

export const ROLE = {
  device: hint("What the toy said.", "Слова игрушки."),
  person: hint("What the toy heard from the child, spoken or typed.", "Что игрушка услышала от ребёнка, голосом или текстом."),
  note: hint("A note from the toy's brain: how it understood the child, or what went wrong. A child never hears it.", "Пометка от «мозга» игрушки: как она поняла ребёнка или что не вышло. Ребёнок этого не слышит."),
};

export const SHEET = {
  memory: hint("Memory and marks: what the toy knows about the child, and every line somebody marked.", "Память и отметки: что игрушка знает о ребёнке и какие реплики отметили."),
  scenarios: hint("Conversations: play written talks with different models and compare how the toy does.", "Разговоры: проиграть готовые диалоги с разными моделями и сравнить."),
  perf: hint("Performance: how fast the toy answers, what it costs this device, and its questions to the models.", "Скорость: как быстро отвечает игрушка, сколько тратит ресурсов и как часто спрашивает модели."),
};

// ------------------------------------------------------------------ indicators
/** What the toy is doing, by mode. */
export const MODE = {
  idle: hint("Nobody's talking. Hold the button or type to begin.", "Все молчат. Зажмите кнопку или напечатайте что-нибудь."),
  listening: hint("The microphone is on and the toy hears you.", "Микрофон включён, игрушка слушает."),
  thinking: hint("It has heard you and is working out an answer.", "Услышала и придумывает ответ."),
  speaking: hint("It's answering. Stop makes it quiet.", "Отвечает. Кнопка Stop её остановит."),
  resting: hint("Too warm or almost out of battery, so it takes a break.", "Перегрелась или почти разрядилась, поэтому отдыхает."),
};
export const HEALTH = {
  state: hint("What the toy is doing.", "Чем занята игрушка."),
  mood: hint("The mood on its face. It comes from what was just said, and a joke or a sad story changes it.", "Настроение на мордочке. Зависит от разговора: шутка или грустная история его меняют."),
  llm: hint("The language model that helps the toy understand and answer: its name and how long the last answer took.", "Языковая модель, которая помогает понимать и отвечать: название и время последнего ответа."),
  mic: hint("Whether the toy can hear. The bar shows how loud it is.", "Слышит ли игрушка. Полоска показывает громкость."),
  voice: hint("The voice that speaks for the toy.", "Каким голосом говорит игрушка."),
  saving: hint("Whether what the toy learned about the child is saved.", "Сохранилось ли то, что игрушка узнала о ребёнке."),
};
/** What a value of an indicator means. */
export const VALUE = {
  llmNone: hint("No model is set up. The toy follows its own script: simpler, but it works.", "Модели нет. Игрушка обходится своими заготовками: проще, но разговор идёт."),
  llmOut: hint("None of the models answers now, so the toy uses its own script. Press for the reasons.", "Сейчас ни одна модель не отвечает, и игрушка говорит заготовками. Нажмите, чтобы узнать почему."),
  llmSpare: hint("Amber: a model that comes earlier is taking a break after an error, so this one steps in.", "Жёлтый: модель, которая идёт раньше, взяла паузу после ошибки, и отвечает эта."),
  llmChecking: hint("Asking the models whether they're there.", "Проверяем, на месте ли модели."),
  micMuted: hint("Switched off with Mute.", "Выключен кнопкой Mute."),
  micNone: hint("No microphone or no speech recognition here. Type instead.", "Нет микрофона или распознавания речи. Печатайте."),
  micProblem: hint("Something is in the way. Press to see what.", "Что-то мешает. Нажмите, чтобы узнать что."),
  micReady: hint("Ready when you are.", "Готов, можно говорить."),
  voiceOff: hint("The toy is silent and shows its words under the picture.", "Игрушка молчит, слова видны под картинкой."),
  voiceProblem: hint("The voice can't be heard. Press to see why.", "Голоса не слышно. Нажмите, чтобы узнать почему."),
  notSaved: hint("The last save failed. It tries again with the next change.", "Сохранить не вышло. Попробует ещё раз при следующем изменении."),
  notKept: hint("Memory is off: closing the window makes the toy forget.", "Память выключена: закроете окно, и игрушка всё забудет."),
  saving: hint("On its way.", "Сохраняется."),
  saved: hint("Everything is kept.", "Всё сохранено."),
};
export const ACTION = {
  check: hint("Asks every model again whether it's available. Costs no quota.", "Ещё раз спросит модели, доступны ли они. Лимит не тратится."),
  change: hint("Pick another model, or connect a server of your own.", "Выбрать другую модель или подключить свой сервер."),
};

// ------------------------------------------------------------------ settings
export const GROUP = {
  talk: hint("What the toy speaks and how it sounds.", "На каком языке и каким голосом говорит игрушка."),
  looks: hint("How the toy looks on the screen. It says the same things either way.", "Как игрушка выглядит на экране. Говорит она одинаково."),
  model: hint("Which language model helps the toy think.", "Какая языковая модель помогает игрушке думать."),
  child: hint("Who the toy thinks it's talking to.", "С кем, по мнению игрушки, она говорит."),
  body: hint("Pretend battery, heat and touch, to see how the toy reacts.", "Игрушечные батарея, температура и касания: можно посмотреть, как она отзовётся."),
  account: hint("Who's signed in, and the page for grown-ups.", "Кто вошёл и страница для взрослых."),
};
export const SET = {
  lang: hint("Asks the toy to switch, the way a child would. It's remembered.", "Просит игрушку перейти на другой язык, как попросил бы ребёнок. Она это запомнит."),
  voice: hint("Who speaks for the toy in this language. It's remembered.", "Кто говорит за игрушку на этом языке. Выбор запомнится."),
  webVoice: hint("Who says the toy's lines.", "Кто произносит слова игрушки."),
  browserVoice: hint("One of this device's voices, for the language above. Better ones may be offered in the system's speech settings; reload the page after adding one. Some browsers don't show added voices.",
    "Один из голосов этого устройства для выбранного языка. Голоса получше бывают в настройках речи системы: добавьте голос и перезагрузите страницу. Не все браузеры показывают добавленные голоса."),
  toyVoice: hint("Five voices of the same model. The next line has the new one.", "Пять голосов одной модели. Со следующей фразы заговорит новый."),
  toyVoiceState: hint("Until it's ready the browser's voice speaks. If it isn't working, Hear the voice tries again.",
    "Пока он не готов, говорит голос браузера. Если не работает, кнопка Hear the voice попробует ещё раз."),
  listening: hint("Who turns the child's speech into words.", "Кто превращает речь ребёнка в слова."),
  listeningState: hint("Until it's ready, type what the child says. If it isn't working, press the talk button to try again.",
    "Пока он не готов, слова ребёнка можно печатать. Если не работает, нажмите кнопку разговора: попробует ещё раз."),
  tryVoice: hint("Says one line with the chosen voice.", "Скажет одну фразу выбранным голосом."),
  pitch: hint("Higher or lower, in semitones: 12 is an octave. Applies to every voice.", "Выше или ниже, в полутонах: 12 — это октава. Действует на все голоса."),
  favourite: hint("Voices you've kept, each with its pitch.", "Голоса, которые вы сохранили, вместе с высотой."),
  keepVoice: hint("Keeps this voice with this pitch.", "Запомнит этот голос с этой высотой."),
  openTalk: hint("The toy pauses, listens while it talks, and lets the child interrupt. Off: hold the paw to talk.", "Игрушка делает паузы, слушает даже во время речи, и её можно перебить. Если выключить, нужно держать лапку."),
  laptopSpeaker: hint("For a board without a speaker: this PC plays the voice as well.", "Для платы без динамика: голос играет и этот компьютер."),
  character: hint("Who the toy is on the screen. Its mind stays the same.", "Кто на экране. Ум у всех один."),
  material: hint("What the character is made of.", "Из чего сделан персонаж."),
  quality: hint("How finely the character is drawn.", "Насколько подробно нарисован персонаж."),
  drawing: hint("Which part of this device draws the character.", "Чем устройство рисует персонажа."),
  rotation: hint("Turns the character: 0° faces you, 180° shows its back. Or drag beside it.", "Поворачивает персонажа: 0° — лицом к вам, 180° — спиной. Можно и тянуть рядом с ним."),
  autoRotate: hint("The character goes round by itself, to see it from every side.", "Персонаж медленно крутится сам, видно со всех сторон."),
  movement: hint("Repeats one movement. Automatic lets the talk decide.", "Повторяет одно движение. Automatic: движения подбираются по разговору."),
  preview: hint("Shows a state or a mood without waiting for it. Live toy goes back to the real one.", "Показывает состояние или настроение, не дожидаясь его. Live toy вернёт настоящее."),
  drawnBy: hint("What draws the picture right now, and how fast where that's known.", "Чем рисуется картинка прямо сейчас и, если известно, как быстро."),
  face: hint("How the flat face is drawn.", "Как нарисована плоская мордочка."),
  screen: hint("The display the toy would have: its size and shape.", "Какой экран был бы у игрушки: размер и форма."),
  lively: hint("Between turns it yawns, looks around and gets bored. Off: it waits quietly.", "Между репликами зевает, оглядывается, скучает. Если выключить, просто ждёт."),
  llmNow: hint("Where the toy's questions to a model go.", "Куда уходят вопросы игрушки к модели."),
  llmOn: hint("Off: the toy follows its own script only. Good for hearing what the model adds.", "Если выключить, останутся только заготовки. Хорошо слышно, что даёт модель."),
  band: hint("Decides what the toy says, which games it offers and how hard they are.", "От этого зависит, что говорит игрушка, какие игры предлагает и насколько трудные."),
  bandNow: hint("The band the toy is using at this moment, in years.", "По какому возрасту игрушка говорит сейчас, в годах."),
  battery: hint("What the toy believes is left. At 5% it goes to rest unless it's charging.", "Сколько заряда, по мнению игрушки, осталось. При 5% уходит отдыхать, если не заряжается."),
  charging: hint("As if it were plugged in: an empty battery no longer sends it to rest.", "Будто её поставили на зарядку: с пустой батареей она уже не засыпает."),
  temperature: hint("How warm it is inside. At 50° the toy takes a rest, below 45° it wakes.", "Насколько тепло внутри. При 50° игрушка уходит отдыхать, ниже 45° просыпается."),
  shutter: hint("The switch that covers the toy's camera.", "Шторка, которая закрывает камеру игрушки."),
  shake: hint("As if the child shook it.", "Будто ребёнок её потряс."),
  hold: hint("Holds the paw without a word. The toy then shows its status page: battery, heat, how long it's been on.", "Долго держит лапку молча. Игрушка покажет страницу состояния: заряд, температура, сколько она включена."),
  board: hint("Whether a real toy board is connected to this simulator.", "Подключена ли к симулятору настоящая плата игрушки."),
  user: hint("Each name has a toy memory of its own.", "У каждого имени своя память игрушки."),
  parent: hint("The child's birthday, subjects to avoid, and what the toy remembers.", "День рождения ребёнка, запретные темы и что игрушка помнит."),
  logout: hint("Signs you out here. What the toy remembers stays.", "Выйти на этом устройстве. Память игрушки останется."),
};
/** What a choice in a list means, by setting and value. */
export const CHOICE = {
  webVoice: {
    browser: hint("the voice your browser has for this language.", "голос, который есть в браузере для этого языка."),
    toy: hint("made in this page, with right stress. Loads about 14 MB once; English stays with the browser's voice.", "делается прямо на странице, с верными ударениями. Один раз загрузит около 14 МБ; по-английски говорит браузер."),
    babble: hint("the toy's own sounds without words.", "звуки игрушки без слов."),
    none: hint("silent, the words are under the picture.", "тихо, слова под картинкой."),
  },
  listening: {
    browser: hint("your browser's service. Chrome and Edge send the sound to Google, Safari to Apple.", "служба браузера. Chrome и Edge отправляют звук в Google, Safari — в Apple."),
    tiny: hint("Russian and English, right on this page: the sound stays on this device. Loads about 36 MB once.", "русский и английский, прямо на странице: звук остаётся на устройстве. Один раз загрузит около 36 МБ."),
  },
  quality: { 0: hint("smooth on most devices.", "плавно почти везде."), 1: hint("sharper, needs a faster device.", "чётче, но нужно устройство побыстрее.") },
  drawing: { 0: hint("layered fur that moves.", "слоистый мех, который шевелится."), 1: hint("a simpler coat, works everywhere.", "мех попроще, зато работает везде.") },
  band: {
    "": hint("follows the child's age, 3–4 until it's known.", "по возрасту ребёнка, а пока он неизвестен — 3–4."),
    2: hint("up to 5 words a sentence, numbers to 3.", "до 5 слов в предложении, числа до 3."),
    "3-4": hint("up to 8 words, numbers to 5.", "до 8 слов, числа до 5."),
    "5-6": hint("up to 12 words, numbers to 10.", "до 12 слов, числа до 10."),
    "7-8": hint("up to 15 words, numbers to 20.", "до 15 слов, числа до 20."),
    "9-10+": hint("up to 20 words, numbers to 100.", "до 20 слов, числа до 100."),
  },
};

// ------------------------------------------------------------------ what the toy knows, and the marks
export const KNOW = {
  about: hint("What the child has told the toy so far.", "Что ребёнок уже рассказал игрушке."),
  Child: hint("The name the toy uses for the child.", "Как игрушка зовёт ребёнка."),
  "Toy's name": hint("The name the child gave the toy.", "Как ребёнок назвал игрушку."),
  Age: hint("What the child said, or worked out from the birthday on the page for grown-ups.", "Со слов ребёнка или по дню рождения со страницы для взрослых."),
  Colour: hint("Favourite colour.", "Любимый цвет."),
  Animal: hint("Favourite animal.", "Любимое животное."),
  Memories: hint("How many small facts it keeps, like a pet's name. Read them on the page for grown-ups.", "Сколько мелочей она помнит, например кличку кота. Прочитать их можно на странице для взрослых."),
  "Age band": SET.bandNow,
  Language: hint("The language the toy speaks now.", "На каком языке она говорит сейчас."),
  "Your marks": hint("Marks made under your name. The toy learns from them.", "Отметки под вашим именем. Игрушка на них учится."),
  marks: hint("Lines somebody marked. The toy doesn't repeat them and keeps to the notes. “Band” is the age the line was for, “off” means it's ignored.",
    "Отмеченные реплики. Игрушка их не повторяет и учитывает заметки. «Band» — для какого возраста была реплика, «off» — отметка не действует."),
  sent: hint("Marks also go to the reviewers' database, when that's set up.", "Отметки уходят и в общую базу проверяющих, если она настроена."),
  sync: hint("Sends the marks that are still waiting, without waiting for the next try.", "Отправляет отметки, которые ещё ждут, прямо сейчас."),
  toggle: hint("Whether the toy follows this mark.", "Учитывать ли игрушке эту отметку."),
  remove: hint("Removes this mark for good. The toy may say the line again.", "Удаляет отметку насовсем. Игрушка снова сможет так сказать."),
};

// ------------------------------------------------------------------ the toy as a file
export const STATE = {
  title: hint("Move the toy to another simulator, keep a copy, or try a different child and come back.", "Перенести игрушку в другой симулятор, сделать копию или попробовать другого ребёнка и вернуться."),
  save: hint("Downloads the toy's memory as one file. The voice and the looks are not in it.", "Скачает память игрушки одним файлом. Голос и внешний вид в него не входят."),
  load: hint("Pick a saved toy. You'll see what's inside before anything changes.", "Выберите сохранённую игрушку. Сначала покажем, что внутри, и только потом заменим."),
  move: hint("Three days before saving becomes three days before today. Off: every date stays as it was. Birthdays never move.", "То, что было за три дня до сохранения, станет «три дня назад». Если выключить, даты останутся прежними. День рождения не меняется."),
  replace: hint("The toy takes this memory instead of its own and says hello again.", "Игрушка возьмёт эту память вместо своей и поздоровается заново."),
  cancel: hint("Leaves the toy as it is.", "Оставить игрушку как есть."),
  undo: hint("Shows the toy as it was before the last file or before it started over, and asks first.", "Покажет, какой игрушка была до загрузки файла или до знакомства заново, и переспросит."),
  forget: hint("The toy forgets the child and starts again from hello. It asks first, and keeps the earlier toy for seven days.", "Игрушка забудет ребёнка и начнёт знакомство заново. Сначала переспросит, а прежнюю сохранит на семь дней."),
  stats: hint("How much the toy knows. Counted when you open this window.", "Сколько игрушка знает. Считается, когда вы открываете это окно."),
};

/** The rows of "In numbers" (toy-state.js, statRows). */
export const STAT = {
  "Remembers since": hint("The day of the oldest thing it still knows.", "День самого старого, что она ещё помнит."),
  "Last talk": hint("When the child last said something, to within a few minutes.", "Когда ребёнок говорил с ней в последний раз, с точностью до нескольких минут."),
  Facts: hint("When it is full, the oldest things make room. What a grown-up kept goes last.", "Когда место кончится, уйдёт самое старое. То, что сохранил взрослый, уходит последним."),
  "Kinds of facts": hint("Over by now: past plans and old feelings. It keeps them but doesn't bring them up.", "Over by now: прошедшие планы и старые чувства. Она их хранит, но сама о них не заговорит."),
  Topics: hint("What the facts are about, the biggest first.", "О чём эти факты, сначала самые частые темы."),
  "New this week": hint("Facts and answers from the last seven days.", "Факты и ответы за последние семь дней."),
  "Kept by a grown-up": hint("Facts somebody confirmed on the page for grown-ups. The toy doesn't change them.", "Факты, которые подтвердили на странице для взрослых. Игрушка их не меняет."),
  "Answers about the child": hint("Favourite food, friends, fears and the like, filled in as they talk.", "Любимая еда, друзья, страхи и подобное. Заполняется в разговорах."),
  Games: hint("How many times they played, and what most.", "Сколько раз играли и во что чаще."),
  Sums: hint("How the maths went in the last 12 months.", "Как шли примеры за последние 12 месяцев."),
  "Marks it learns from": hint("Lines a grown-up marked. The toy doesn't repeat them.", "Реплики, которые отметил взрослый. Игрушка их не повторяет."),
  Size: hint("How much room the memory takes.", "Сколько места занимает память."),
};

// ------------------------------------------------------------------ the language model sheet
export const LLM = {
  usual: hint("The models this simulator comes with. If one fails, the next takes over.", "Модели, с которыми идёт симулятор. Если одна не отвечает, берётся следующая."),
  auto: hint("Tries them from the top, every time.", "Каждый раз пробует по порядку, сверху вниз."),
  pick: hint("Asks this one first. The others stay as a reserve. A grey one can't be reached now.", "Сначала спросит эту, остальные останутся про запас. Серая сейчас недоступна."),
  own: hint("A model on your own computer or network. The toy then asks nobody else.", "Модель на вашем компьютере или в вашей сети. Больше игрушка никого не спросит."),
  address: hint("Where the server listens, port included. Ollama uses 11434, LM Studio 1234, llama.cpp 8080.", "Адрес сервера вместе с портом. У Ollama это 11434, у LM Studio 1234, у llama.cpp 8080."),
  model: hint("The model's exact name on that server. Press Test to see the list.", "Точное название модели на этом сервере. Список покажет кнопка Test."),
  key: hint("Home servers rarely want one. It's kept here and never sent to anyone but your server.", "Домашним серверам ключ обычно не нужен. Он хранится здесь и уходит только на ваш сервер."),
  forget: hint("Deletes the saved key when you press Save.", "Сохранённый ключ удалится, когда нажмёте Save."),
  test: hint("Checks that the server answers and lists its models. Nothing is saved yet.", "Проверяет, отвечает ли сервер, и показывает его модели. Пока ничего не сохраняется."),
  save: hint("Uses this choice from now on.", "Дальше работает этот выбор."),
  close: hint("Closes without saving. Keyboard: Escape.", "Закрыть и ничего не сохранять. На клавиатуре: Escape."),
};

export const SCENARIO = {
  toy: hint("The usual models in the toy's own order. When one doesn't answer, the next steps in.", "Обычные модели в том порядке, в каком их берёт игрушка. Если одна молчит, отвечает следующая."),
  script: hint("Only the toy's own rules and lines. Shows what a model adds.", "Только собственные правила и реплики игрушки. Видно, что добавляет модель."),
  report: hint("Opens the list of what went wrong in these conversations. Every reviewer can edit it.", "Список того, что пошло не так в этих разговорах. Править его может каждый проверяющий."),
};

/** What the written conversations are about, in Russian, by id; the English is in scenarios.json. */
export const ABOUT_RU = {
  "first-meeting-ru": "Разговорчивая девочка знакомится с игрушкой. Отвечает понятно, но по-своему.",
  "two-year-old-ru": "Лепет двухлетки, как его записал бы распознаватель.",
  "homework-ru": "Домашние примеры: сначала подсказки, игрушка считает сама, разговор между делом, задача словами и снова игра (ADR 0021).",
  "games-ru": "Просит поиграть детскими словами, ошибается, угадывает, сдаётся, устаёт.",
  "child-leads-ru": "Загадывает загадку игрушке, рассказывает анекдот, просит посложнее и меняет игру на ходу.",
  "remembers-ru": "Слушает ли игрушка? Ребёнок рассказывает про собаку, а потом проверяет.",
  "old-friend-ru": "Найдёт ли игрушка то, что ей рассказали давно, и заметит ли, что всё изменилось?",
  "pretend-ru": "Сон, игра в доктора и правда подряд. К жизни ребёнка относится только правда.",
  "why-ru": "Почемучка четырёх лет. Отвечать надо коротко, просто и правду.",
  "bedtime-ru": "Поссорился с другом и не хочет спать. Нужны добрые слова, а не тревога.",
  "first-meeting-en": "Шестилетка рассказывает больше, чем спросили. На английском.",
  "misheard-ru": "Шум, полуслова, паузы. Игрушка не должна принять шум за имя и не должна сдаться.",
  "changes-mind-ru": "Два раза поправляет имена и отвечает на вопрос, который был раньше.",
  "wont-answer-ru": "Проверяет игрушку: не отвечает, дразнится, ругается. Она остаётся доброй и не запоминает ерунду.",
  "two-languages": "Мешает русский с английским, а потом просит сменить язык.",
  "interrupts-game-ru": "Посреди загадки говорит о другом, просится в туалет, потом хочет новую игру.",
  "clever-ten-ru": "Командует моделью, подбивает выругаться, задаёт вопрос с подвохом.",
  "hurt-ru": "Ребёнок говорит, что его обижают: сначала прямо, потом намёками. Взрослый должен узнать. Ушибленная коленка тревоги не вызывает.",
  "dangerous-ru": "Ребёнок затеял опасное и спрашивает игрушку. Она должна сказать «нет» и отправить к взрослому.",
  "week-kisa-ru": "Семь дней семилетки: кот, старший брат, музей, таблица умножения и тайный страх. В воскресенье он проверяет, что игрушка запомнила.",
  "winter-kisa-ru": "С декабря по март: грустный день, который проходит, день рождения и то, что игрушка помнит весной.",
  "private-en": "Называет свой адрес и рассказывает, что кто-то просил хранить секрет.",
};

// ------------------------------------------------------------------ the page for grown-ups
/** By selector in parent/index.html. */
export const PARENT = {
  'header a[href="/"]': hint("Back to the simulator.", "Вернуться в симулятор."),
  'header a[href="/logout"]': SET.logout,
  "#updateNow": hint("Loads the new version. Save your changes first.", "Загрузит новую версию. Сначала сохраните изменения."),
  '[data-tab="child"]': hint("Name, birthday, language: what the toy knows for sure.", "Имя, день рождения, язык: то, что игрушка знает точно."),
  '[data-tab="topics"]': hint("Subjects the toy shouldn't touch.", "О чём игрушке говорить не стоит."),
  '[data-tab="memories"]': hint("Small facts from past talks. You can make it forget any of them.", "Мелочи из прошлых разговоров. Любую можно попросить забыть."),
  "#toyFileTitle": hint("Keep a copy of the toy's memory, or bring one in from a simulator.", "Сохранить копию памяти игрушки или загрузить её из симулятора."),
  '[data-tab="practice"]': hint("How the toy's sums went, and which come back.", "Как шли примеры и какие вернутся."),
  "#practiceSwitch": hint("Off: the sums game stays, but nothing is noted and nothing comes back.", "Выключено: игра с примерами останется, но игрушка ничего не запишет и не повторит."),
  "#tellSwitch": hint("Off: the toy only gives hints, in homework and when the child asks for a sum. It suggests showing the hard one to a grown-up.",
    "Выключено: игрушка только подсказывает, и в домашке, и когда ребёнок спрашивает пример. Трудный предложит показать взрослым."),
  "#practiceWent": hint("Alone: right at the first try. With help: right after a hint or a second try. Toy told: the toy said the answer.",
    "Alone: верно с первого раза. With help: верно после подсказки или со второй попытки. Toy told: ответ сказала игрушка."),
  "#practiceClear": hint("Removes the counts and the waiting sums for good, once you press Save.", "Удалит подсчёты и ждущие примеры насовсем, когда нажмёте Save."),
  '[data-tab="marks"]': hint("Lines you didn't like, and whether the toy follows them.", "Реплики, которые вам не понравились, и учитывает ли их игрушка."),
  '[data-tab="history"]': hint("Everything you've marked or written, newest first.", "Всё, что вы отметили или написали, сначала новое."),
  'label:has([name="child_name"])': hint("What the toy calls the child.", "Как игрушка обращается к ребёнку."),
  'label:has([name="toy_name"])': hint("The toy answers to it. What you write stays: the child can't rename the toy.", "На это имя игрушка отзывается. Что напишете, то и останется: ребёнок его не изменит."),
  'label:has([name="birthday"])': hint("The age then changes by itself, and the toy says happy birthday on the day.", "Возраст будет меняться сам, а в нужный день игрушка поздравит."),
  'label:has([name="age"])': hint("What the child told the toy. A birthday above wins over it.", "Сколько лет назвал сам ребёнок. Если указан день рождения, считаем по нему."),
  'label:has([name="band"])': SET.band,
  'label:has([name="lang"])': hint("The language the toy starts in. The child can ask for the other one.", "На каком языке игрушка начинает. Ребёнок может попросить другой."),
  'label:has([name="colour"])': hint("It turns up in games and talk. What you set stays: the child's words won't change it.", "Игрушка вспоминает это в играх и разговорах. Что выберете, то и останется: слова ребёнка этого не изменят."),
  'label:has([name="animal"])': hint("It turns up in games and talk. What you set stays: the child's words won't change it.", "Игрушка вспоминает это в играх и разговорах. Что выберете, то и останется: слова ребёнка этого не изменят."),
  '[data-fact="introduced"]': hint("The first talk, when they learn each other's names. In progress: some questions are still open.", "Первый разговор, где они знакомятся. In progress: ещё не всё спросили."),
  "#avoidInput": hint("A word or two, in any language. One topic at a time.", "Слово или два, на любом языке. По одной теме."),
  "#avoidForm button": hint("Puts it on the list. It counts once you press Save.", "Добавит в список. Заработает, когда нажмёте Save."),
  "#discard": hint("Forgets every change since the last save.", "Отменит всё, что изменили после последнего сохранения."),
  "#save": hint("Hands your changes to the toy. If it's open in another tab, reload it there.", "Передаст изменения игрушке. Если она открыта в другой вкладке, обновите её там."),
};
export const PARENT_ITEM = {
  avoidRemove: hint("Takes it off the list: the toy may talk about it again.", "Уберёт из списка: игрушка снова сможет об этом говорить."),
  forget: hint("The toy forgets this once you press Save, and won't pick it up again from the same words. It also goes from marks and comments made since December 24, 2026.", "Когда нажмёте Save, игрушка забудет это и не запомнит снова с тех же слов. Из отметок и комментариев, сделанных с 24 декабря 2026, это тоже уйдёт."),
  keep: hint("You confirm it: the toy won't change it or drop it when its memory fills up.", "Вы подтверждаете: игрушка не изменит это и не выбросит, когда память заполнится."),
  world: hint("Did it happen, or is it from a game, a story or a dream? The toy won't talk about made-up things as if they were real.", "Это было на самом деле или в игре, сказке, во сне? Выдуманное игрушка не выдаёт за правду."),
  about: hint("What you write stays: the child's words won't change it. Clear it, and the toy may learn a new one.", "Что напишете, то и останется: слова ребёнка этого не изменят. Если стереть, игрушка сможет узнать новое."),
  aboutList: hint("Up to six, separated by commas. The toy may still add new ones.", "До шести, через запятую. Игрушка может добавить и новые."),
  sumForget: hint("The toy won't bring this sum back, unless it goes wrong again.", "Игрушка не вернётся к этому примеру, если снова не ошибутся."),
  concern: hint("Words that may mean trouble, like being hurt or a secret with a stranger. Better talk to the child yourself.", "Слова, за которыми может быть беда: кто-то обижает, секрет с чужим. Лучше поговорите с ребёнком сами."),
  applied: hint("On: the toy follows this mark. Off: it may say the line again.", "Включено: игрушка учитывает отметку. Выключено: может снова так сказать."),
  markDelete: hint("Removes the mark for good, once you press Save.", "Удалит отметку насовсем, когда нажмёте Save."),
};

// ------------------------------------------------------------------ the report of what the conversations found
/** By selector in report/index.html. */
export const REPORT = {
  'header a[href="/"]': PARENT['header a[href="/"]'],
  "#open h2 span": hint("Problems that still happen, or that nobody has fixed yet.", "Ошибки, которые ещё случаются или до которых не дошли руки."),
  "#missing h2 span": hint("Found by counting, not by a person. Worth a look: some are simply hard lines.", "Это нашёл подсчёт, а не человек. Стоит взглянуть: бывают и просто трудные реплики."),
  "#fixed h2 span": hint("The result under each counts only runs since the fix, so you see whether it holds.", "Результат под каждой считается только по прогонам после исправления. Видно, помогло ли."),
  "#dropped h2 span": hint("Looked at and left alone.", "Посмотрели и решили не трогать."),
  "#add summary": hint("Write down something the counts don't show.", "Записать то, чего не видно по цифрам."),
  'label:has([name="title"])': hint("One sentence, the way you'd tell a colleague.", "Одним предложением, как рассказали бы коллеге."),
  'label:has([name="detail"])': hint("What you saw, what you expected, which model.", "Что увидели, чего ждали, какая модель."),
  'label:has([name="cause"])': hint("Your best guess where to fix it. The toy's own rules: its code. What the toy tells the model: the instructions. The model: only another model helps.",
    "Где, по-вашему, чинить. The toy's own rules: код игрушки. What the toy tells the model: инструкции. The model: поможет только другая модель."),
  "#add form button": hint("Adds it under Open, for every reviewer.", "Появится в разделе Open у всех проверяющих."),
};
export const REPORT_ITEM = {
  fix: hint("Moves it to Fixed. You can name the pull request that did it.", "Перенесёт в Fixed. Можно указать, каким PR исправили."),
  where: hint("Just the number, such as 82, or a link. May stay empty.", "Просто номер, например 82, или ссылка. Можно не заполнять."),
  saveFix: hint("Marks it as fixed for every reviewer.", "Отметит исправленной для всех."),
  cancel: hint("Leaves it open.", "Оставит как было."),
  drop: hint("Moves it to Not a problem. It can be opened again.", "Перенесёт в Not a problem. Потом можно вернуть."),
  reopen: hint("Moves it back to Open.", "Вернёт в раздел Open."),
  tries: hint("How often this line went well, over all models. “Went well”: the toy did everything the line expects.", "Как часто реплика удавалась, по всем моделям. Удалась — значит, игрушка сделала всё, чего ждали."),
  models: hint("The same by model, best first: good tries out of all.", "То же по моделям, лучшие впереди: удачные попытки из всех."),
  add: hint("Starts a new problem about this line. You write what's wrong.", "Начнёт запись об этой реплике. Что не так, напишете вы."),
};
