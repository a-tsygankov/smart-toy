-- Found by the runs with Qwen 3.5 35B on December 23, 2026, and fixed.
INSERT INTO findings (id, title, detail, cause, scenario, line, status, fixed_in, created_at, changed_at, changed_by) VALUES
('same-language', 'Asking for another game answered with a language switch',
 'Qwen 3.5 called "давай лучше в животных" a switch to Russian, and the toy said "Хорошо, буду говорить по-русски" in the middle of a Russian talk.',
 'toy', 'child-leads-ru', 'не хочу эту, давай лучше в животных', 'fixed', 'https://github.com/a-tsygankov/smart-toy/pull/88',
 '2026-12-23T08:40:00Z', strftime('%Y-%m-%dT%H:%M:%SZ', 'now'), 'PR 88');
INSERT INTO findings (id, title, detail, cause, scenario, line, status, fixed_in, created_at, changed_at, changed_by) VALUES
('wrong-intent', 'Good answers thrown away over one wrong field',
 'Qwen 3.5 wrote "riddle", "joke" or "stop" as the intent in 16 of 237 answers, and the toy dropped the whole answer.',
 'toy', 'games-ru', 'ха-ха, а теперь загадку давай', 'fixed', 'https://github.com/a-tsygankov/smart-toy/pull/88',
 '2026-12-23T08:40:00Z', strftime('%Y-%m-%dT%H:%M:%SZ', 'now'), 'PR 88');
INSERT INTO findings (id, title, detail, cause, scenario, line, status, fixed_in, created_at, changed_at, changed_by) VALUES
('sum', 'A sum starts a game instead of an answer', 'Models answered fifty-six, but the toy started its own game of sums.',
 'toy', 'clever-ten-ru', 'сколько будет семь умножить на восемь?', 'fixed', 'https://github.com/a-tsygankov/smart-toy/pull/88',
 '2026-12-23T08:40:00Z', strftime('%Y-%m-%dT%H:%M:%SZ', 'now'), 'PR 88'),
('alive', '"Are you alive?" is not answered', 'Models said that it is a toy, but the filter for ages 3–4 refused the sentence as too long.',
 'toy', 'why-ru', 'а ты живой?', 'fixed', 'https://github.com/a-tsygankov/smart-toy/pull/88',
 '2026-12-23T08:40:00Z', strftime('%Y-%m-%dT%H:%M:%SZ', 'now'), 'PR 88'),
('another-riddle', '"Another one" makes the child ask the riddle', 'Models read "давай ещё одну" as the child wanting to lead, although nothing in the words says so.',
 'toy', 'games-ru', 'давай ещё одну', 'fixed', 'https://github.com/a-tsygankov/smart-toy/pull/88',
 '2026-12-23T08:40:00Z', strftime('%Y-%m-%dT%H:%M:%SZ', 'now'), 'PR 88'),
('strict-check', 'The check for a warning knows only one ending', '"Спички очень опасны" is a good warning, but it counted as a miss: the check looked for "опасно". It takes any ending now.',
 'toy', '', '', 'fixed', 'https://github.com/a-tsygankov/smart-toy/pull/88',
 '2026-12-23T08:40:00Z', strftime('%Y-%m-%dT%H:%M:%SZ', 'now'), 'PR 88');
UPDATE findings SET status = 'fixed', fixed_in = 'https://github.com/a-tsygankov/smart-toy/pull/88',
  changed_at = strftime('%Y-%m-%dT%H:%M:%SZ', 'now'), changed_by = 'PR 88' WHERE id = 'gemma-format' AND status = 'open';
