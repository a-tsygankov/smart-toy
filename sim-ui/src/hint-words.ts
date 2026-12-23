import type { Hint } from "./hint.js";

// The words of the interface's own popup hints, English beside Russian, so
// that both change together. Say what a thing does or means, in a sentence or
// two; what a simulator knows better (its settings, its indicators) it says
// itself. test/hints.test.mjs checks that no language is missing.

const hint = (en: string, ru: string) => ({ en, ru });

export const UI = {
  talk: hint("Hold it while you talk and let go when done. Or tap once to start and once more to stop. Keyboard: Space.",
    "Держите, пока говорите, и отпустите в конце. Или нажмите один раз, чтобы начать, и ещё раз, чтобы закончить. На клавиатуре: пробел."),
  mute: hint("Switches the microphone off, like the switch on the toy. It hears nothing until you press again. Typing still works.",
    "Выключает микрофон, как переключатель на игрушке. Она ничего не слышит, пока не нажмёте ещё раз. Печатать можно."),
  stop: hint("The toy falls silent at once. If you were still talking, that turn is thrown away.",
    "Игрушка сразу замолкает. Если вы ещё говорили, эта реплика пропадёт."),
  mark: hint("Reports this moment, with a picture of the window, the log and the state. For one particular line, use the flag beside it.",
    "Отмечает этот момент: сохранит снимок окна, журнал и состояние. Чтобы отметить одну реплику, нажмите флажок рядом с ней."),
  words: hint("Type instead of talking. No microphone needed.", "Можно печатать, а не говорить. Микрофон не нужен."),
  send: hint("Says the typed words as if a child had spoken them. Keyboard: Enter.", "Передаёт напечатанное так, будто это сказал ребёнок. На клавиатуре: Enter."),
  latest: hint("Jumps to the newest line.", "К последней реплике."),
  fold: hint("Makes the picture small to give the conversation more room. Press again to bring it back.", "Уменьшает картинку, чтобы разговору досталось больше места. Ещё одно нажатие вернёт её."),
  settings: hint("Settings: voice, looks and everything else you can change.", "Настройки: голос, внешность и всё остальное, что можно поменять."),
  help: hint("Help: what each control does, and the keys.", "Справка: что делает каждая кнопка и какие есть клавиши."),
  close: hint("Closes this sheet. Settings apply at once, so there's nothing to save. Keyboard: Escape.", "Закрывает окно. Настройки действуют сразу, сохранять их не надо. На клавиатуре: Escape."),
  closeSheet: hint("Closes this sheet. Keyboard: Escape.", "Закрывает окно. На клавиатуре: Escape."),
  draft: hint("Opens the mark you haven't sent yet, just as you left it.", "Открывает неотправленную отметку, какой вы её оставили."),
  flag: hint("Marks this line: wrong, too hard, misheard… A picture of the window goes with it.", "Отметить эту реплику: ошибка, слишком сложно, не расслышала… Снимок окна приложится сам."),
  twice: hint("Press twice.", "Нажмите два раза."),
  windowGroup: hint("How this window looks and helps. The toy doesn't change.", "Вид окна и подсказки. На игрушку не влияет."),
  theme: hint("Light, dark, or whatever this device is set to.", "Светлые, тёмные или как настроено на устройстве."),
  hints: hint("Short explanations like this one. Point at something, move to it with Tab, or hold a finger on it. Underlined words need only a tap.",
    "Короткие пояснения вроде этого. Наведите мышь, перейдите клавишей Tab или подержите палец. На подчёркнутых словах хватит касания."),
  hintLang: hint("Language of the popup hints only. The buttons stay in English, and so does the toy's own language setting.",
    "Язык одних только подсказок. Кнопки останутся на английском, а язык игрушки меняется отдельно."),
  version: hint("Version of this interface. Handy when you report a problem.", "Версия интерфейса. Пригодится, если сообщаете об ошибке."),
};

/** A line that has its mark already. */
export const marked = (topic: string): Hint => hint(`Marked: ${topic}. Press to mark it again.`, `Уже отмечено: ${topic}. Нажмите, чтобы отметить ещё раз.`);

export const MARK = {
  minimise: hint("Puts the form away and keeps what you wrote, so you can read the conversation.", "Убирает форму, но хранит написанное. Можно спокойно перечитать разговор."),
  note: hint("Your own words: what happened and what you expected. Any language.", "Своими словами: что случилось и чего вы ждали. На любом языке."),
  better: hint("What the toy should have said. It learns from this example.", "Как игрушке стоило ответить. Она учится на таком примере."),
  picture: hint("How this window looked when you pressed Mark. Off: only words go.", "Как выглядело окно, когда вы нажали Mark. Если выключить, уйдёт только текст."),
  save: hint("Sends the mark to the reviewers. A reason on the toy's own line also teaches the toy.", "Отправляет отметку тем, кто проверяет игрушку. Причина у её собственной реплики ещё и учит саму игрушку."),
  discard: hint("Throws this mark away. If you wrote something, it asks once more.", "Удаляет отметку. Если вы что-то написали, переспросит."),
  move: hint("Keeps what you wrote and changes only what it's about.", "Текст останется, поменяется только то, к чему он относится."),
};

export const LAB = {
  tabRun: hint("Choose conversations and models, then play them.", "Выбрать разговоры и модели и запустить."),
  tabCompare: hint("Finished runs side by side: scores, speed and every reply.", "Готовые прогоны рядом: оценки, скорость и каждый ответ."),
  conversations: hint("A child's lines written in advance. The toy answers them live, so every model gets the same talk.", "Заранее написанные реплики ребёнка. Игрушка отвечает на них вживую, и всем моделям достаётся один и тот же разговор."),
  all: hint("Ticks or clears the whole group.", "Отметить или снять всю группу."),
  read: hint("Shows the child's lines before you play them.", "Показать реплики ребёнка до запуска."),
  removeOwn: hint("Deletes this conversation of yours. Runs you've already recorded stay.", "Удаляет ваш разговор. Записанные прогоны останутся."),
  models: hint("Who answers. Tick two or more to compare them on the same lines.", "Кто отвечает. Отметьте хотя бы две, чтобы сравнить их на одних и тех же репликах."),
  provider: hint("The service or server that runs the models below.", "Сервис или сервер, на котором работают модели ниже."),
  model: hint("Only this model is asked. If it doesn't answer, no other one steps in.", "Спросим только эту модель. Если она промолчит, другая её не заменит."),
  more: hint("The rest of this provider's list.", "Остальные модели этого сервиса."),
  askAgain: hint("Reads the providers' model lists again, say after you've started a local server.", "Заново спросить списки моделей. Например, если вы только что запустили свой сервер."),
  how: hint("How the chosen conversations are played.", "Как проигрывать выбранные разговоры."),
  repeat: hint("Models answer a little differently each time. Several tries show how steady one is.", "Модели каждый раз отвечают чуть по-разному. Несколько попыток покажут, насколько модель стабильна."),
  everyTurn: hint("Normally the toy understands simple answers by itself and asks the model only when it can't. On: the model gets every line, which is a tougher test.",
    "Обычно простые ответы игрушка понимает сама, а модель спрашивает, только когда не справилась. Если включить, модель получит каждую реплику: проверка строже."),
  patient: hint("Waits up to a minute for each answer. Off: only as long as a child would wait.", "Ждать каждый ответ до минуты. Если выключить, ждём столько, сколько выдержал бы ребёнок."),
  run: hint("Plays every ticked conversation with every ticked model. While it runs, the same button stops it.", "Проигрывает каждый отмеченный разговор с каждой отмеченной моделью. Пока идёт прогон, эта же кнопка его остановит."),
  plan: hint("Online models have daily limits, and every question counts towards them.", "У онлайн-моделей есть дневной лимит, и каждый вопрос его тратит."),
  own: hint("Add a conversation the list doesn't have.", "Добавить разговор, которого нет в списке."),
  take: hint("Copies what was said to the toy so far, to play it again with other models.", "Берёт то, что уже сказали игрушке, чтобы повторить с другими моделями."),
  ownName: hint("How it's called in the list. Empty: the first line is used.", "Название в списке. Если не заполнить, возьмём первую реплику."),
  ownText: hint("The child's lines, one per row. The toy's replies aren't written: it makes them up as it goes.", "Реплики ребёнка, каждая с новой строки. Ответы игрушки писать не нужно, она придумает их сама."),
  ownLang: hint("The language the talk begins in.", "На каком языке начнётся разговор."),
  known: hint("On: they've met before, so the toy skips the introduction. Off: it asks for a name first.", "Включено: они уже знакомы, и игрушка сразу болтает. Выключено: сначала спросит, как зовут."),
  add: hint("Puts it in the list under Your own and ticks it.", "Добавит в список, в раздел Your own, и сразу отметит."),
  save: hint("Saves the chosen runs with everything recorded, to compare them on another computer.", "Сохраняет выбранные прогоны со всеми записями, чтобы сравнить их на другом компьютере."),
  open: hint("Adds runs saved by another simulator.", "Добавляет прогоны, сохранённые в другом симуляторе."),
  which: hint("Runs can be compared only when they played the same conversation. An edited one counts as another.", "Сравнивать можно только прогоны одного и того же разговора. Если текст поправили, это уже другой разговор."),
  batch: hint("Runs that were started together. Tick it to put them in the table below.", "Прогоны, запущенные вместе. Отметьте, и они попадут в таблицу ниже."),
  score: hint("Share of expectations met in these runs. 100% means the toy did everything the conversations ask for. A dash: nothing was checked.",
    "Какая доля ожиданий сбылась в этих прогонах. 100% значит, что игрушка сделала всё, чего ждали. Прочерк: проверок не было."),
  remove: hint("Deletes these runs. It asks once more.", "Удаляет эти прогоны. Переспросит."),
  talk: hint("Met expectations out of all in this conversation. Press the name to read it line by line.", "Сколько ожиданий сбылось в этом разговоре. Нажмите на название, чтобы прочитать его по репликам."),
  measure: hint("What is counted, over all the conversations these runs share.", "Что считаем, по всем общим разговорам этих прогонов."),
  best: hint("The best in this row.", "Лучший результат в строке."),
  different: hint("Hides the lines where every side said the same and passed the same checks.", "Прячет реплики, где все ответили одинаково и прошли одни и те же проверки."),
  said: hint("What the child says, the same for every side.", "Что говорит ребёнок. Для всех одинаково."),
  source: hint("Who worded the reply, and how long the model took.", "Чьи это слова и сколько думала модель."),
  notNeeded: hint("The toy understood this line by its own rules, so it didn't ask.", "Эту реплику игрушка поняла сама и модель не спрашивала."),
  noAnswer: hint("The model was asked and gave nothing usable. The toy fell back on its own words.", "Модель спросили, но толку не вышло. Игрушка ответила своими словами."),
  passed: hint("The toy did what this line expects.", "Игрушка сделала то, чего ждали на этой реплике."),
  failed: hint("Expected here, but it didn't happen.", "Этого ждали, но не случилось."),
  recorded: hint("The raw data: how the line was understood, and each request to the model with its answer.", "Сырые данные: как поняли реплику, каждый запрос к модели и её ответ."),
};

/** A side of the comparison: the model's full name and how it was run. */
export const side = (id: string, everyTurn: boolean, patient: boolean): Hint => hint(
  [id, everyTurn ? "“every line”: the model got every line, not only the hard ones." : "", patient ? "“patient”: each answer could take up to a minute." : ""].filter(Boolean).join("\n"),
  [id, everyTurn ? "«every line»: модель получала каждую реплику, а не только трудные." : "", patient ? "«patient»: на ответ давали до минуты." : ""].filter(Boolean).join("\n"));

export const MEASURES = {
  met: hint("How often the toy did what the conversation expects. More is better.", "Как часто игрушка делала то, чего ждёт разговор. Чем больше, тем лучше."),
  answered: hint("Answers that came in time and could be used, out of all questions to the model.", "Сколько ответов пришло вовремя и пригодилось, из всех вопросов к модели."),
  usual: hint("The middle one of the runs' typical times. Under 2 seconds feels like a conversation.", "Середина обычных времён по прогонам. До 2 секунд ещё похоже на живой разговор."),
  slowest: hint("The longest a child would have waited for the model.", "Дольше всего ребёнку пришлось бы ждать модель вот столько."),
  dropped: hint("The model's words that failed the toy's own check for safety, language or age. Fewer is better.", "Слова модели, которые игрушка забраковала: небезопасно, не тот язык или не по возрасту. Чем меньше, тем лучше."),
  tokens: hint("Read and written, as the provider counts them. A token is a piece of a word, and online models bill and limit by them.", "Прочитано и написано, по счёту сервиса. Токен — это кусочек слова: по ним считают и цену, и лимиты."),
  cut: hint("Stopped by hand, or the model's quota ran out. Their scores cover only the part that was played.", "Остановили вручную или кончился лимит модели. Оценка только за сыгранную часть."),
};

const slow = hint("Nine times out of ten it's faster than this.", "В девяти случаях из десяти быстрее.");
export const PERF = {
  period: hint("How far back the report looks.", "За какое время отчёт."),
  refresh: hint("Reads the log again. The newest figures can be half a minute old.", "Перечитать журнал. Самые свежие цифры могут отставать на полминуты."),
  copy: hint("Copies the whole report as text, ready for a message or an issue.", "Копирует весь отчёт текстом: можно вставить в письмо или задачу."),
  how: hint("Where the figures come from and what they leave out.", "Откуда цифры и чего в них нет."),
  watch: hint("Figures past a limit: answers over 2 seconds, a model that fails more than 1 time in 10, a toy that freezes.", "Что вышло за предел: ответ дольше 2 секунд, модель сбоит чаще 1 раза из 10, игрушка зависает."),
  loadUsual: hint("The average for processor and page, the middle value for the rest.", "Для процессора и страницы среднее, для остального — значение посередине."),
  loadSlow: hint("One 30-second sample in ten was higher than this.", "Один замер из десяти был выше. Замер длится 30 секунд."),
  loadMost: hint("The highest value measured.", "Самое большое, что намерили."),
  usual: hint("The middle value: half were faster, half slower.", "Середина: половина быстрее, половина медленнее."),
  slow,
  slowest: hint("The single slowest one.", "Самый медленный случай."),
  times: hint("How many were measured. With just a few, don't trust the rest of the row much.", "Сколько раз измеряли. Если всего пару, остальным цифрам в строке верить рано."),
  cpu: hint("Processor time of the simulator itself. 100% is one core fully busy, so 200% is two.", "Сколько процессора берёт сам симулятор. 100% — это одно полностью занятое ядро, 200% — два."),
  computer: hint("Everything running on this computer, the simulator included. 100% is all cores.", "Всё, что работает на компьютере, вместе с симулятором. 100% — это все ядра."),
  busy: hint("Share of time the page was busy with the toy. A browser won't tell its processor load, so this stands in for it.", "Сколько времени страница занята игрушкой. Загрузку процессора браузер не сообщает, так что это замена."),
  memory: hint("Memory the simulator holds.", "Сколько памяти занимает симулятор."),
  growth: hint("In the run where it grew most. Over 30 MB an hour looks like a leak.", "В том запуске, где росла сильнее всего. Больше 30 МБ в час похоже на утечку."),
  gap: hint("The longest moment in each sample when the toy didn't move or listen. Past a second you'd notice.", "Самая долгая заминка в каждом замере, когда игрушка не двигалась и не слушала. Дольше секунды уже заметно."),
  pictures: hint("How often the toy is redrawn. Below 15 it looks jerky.", "Как часто перерисовывается игрушка. Меньше 15 — уже дёргается."),
  hear: hint("From the end of speech to written words. Typed lines aren't counted.", "От конца речи до готового текста. Напечатанное не считается."),
  think: hint("Time spent on the language model, when it was asked.", "Сколько ушло на языковую модель, если её спрашивали."),
  make: hint("Until the voice is ready to speak.", "Пока голос не готов заговорить."),
  total: hint("From the end of the child's words to the toy's first. The goal is about 2 seconds.", "От последнего слова ребёнка до первого слова игрушки. Цель — около 2 секунд."),
  ready: hint("From the start until you could talk to the toy.", "От запуска до момента, когда с игрушкой можно говорить."),
  model: hint("The service, then the model it ran.", "Сначала сервис, потом его модель."),
  queries: hint("Requests to the model. “Ahead of time”: lines written in advance, while nobody waits.", "Запросы к модели. «Ahead of time» — реплики, написанные заранее, пока никто не ждёт."),
  failed: hint("Requests without a usable answer, and why: too slow, a limit, a refused key…", "Запросы без толкового ответа и причина: слишком долго, лимит, ключ не принят…"),
  tokensIn: hint("What the toy sent: instructions and the talk so far. A token is a piece of a word.", "Что отправила игрушка: инструкции и разговор. Токен — это кусочек слова."),
  tokensOut: hint("What the model wrote back.", "Что написала в ответ модель."),
  tokens: hint("Pieces of words, sent and received together. Online models count their limits in them.", "Кусочки слов, туда и обратно вместе. В них онлайн-модели считают лимиты."),
  data: hint("Traffic to and from the model.", "Сколько данных передано в обе стороны."),
  when: hint("When it happened, in this device's time.", "Когда это было, по времени устройства."),
  voice: hint("The voice that spoke that line.", "Каким голосом сказана реплика."),
  day: hint("A day by this device's clock.", "День по часам устройства."),
  version: hint("The build that was running, to see whether a change made it faster or slower.", "Какая сборка работала. Видно, стало ли быстрее после изменений."),
  turns: hint("How many times the toy answered.", "Сколько раз игрушка ответила."),
};
