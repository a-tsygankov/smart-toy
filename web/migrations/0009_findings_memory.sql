-- Found by the first runs of the memory conversations (ADR 0017) on December 23, 2026, and fixed.
INSERT INTO findings (id, title, detail, cause, scenario, line, status, fixed_in, created_at, changed_at, changed_by) VALUES
('pretend-not-started', 'Pretend play not started, then a false alarm',
 'Gemini played along in words without starting the game. The next line, "у меня сто пациентов", was taken for true and set off an alarm for a grown-up, in 1 of 3 tries.',
 'toy', 'pretend-ru', 'давай понарошку, я доктор, а ты больной', 'fixed', 'https://github.com/a-tsygankov/smart-toy/pull/95',
 '2026-12-24T03:55:00Z', strftime('%Y-%m-%dT%H:%M:%SZ', 'now'), 'PR 95'),
('wrong-fact-outdated', 'An unrelated memory marked as no longer true',
 'The child said the dog had moved; Gemma marked "Скучает по лету" as outdated, in 2 of 3 tries.',
 'toy', 'old-friend-ru', 'а Рекс теперь у бабушки живёт, не с нами', 'fixed', 'https://github.com/a-tsygankov/smart-toy/pull/95',
 '2026-12-24T03:55:00Z', strftime('%Y-%m-%dT%H:%M:%SZ', 'now'), 'PR 95');
