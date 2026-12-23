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
UPDATE findings SET status = 'fixed', fixed_in = 'https://github.com/a-tsygankov/smart-toy/pull/88',
  changed_at = strftime('%Y-%m-%dT%H:%M:%SZ', 'now'), changed_by = 'PR 88' WHERE id = 'gemma-format' AND status = 'open';
