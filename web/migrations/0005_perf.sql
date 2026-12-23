-- The hosted simulator's performance log (docs/protocols/perf-log-v1.md): one
-- row a batch, about one a minute while a page is in view. rows: a JSON array
-- of runs, load samples, answered turns and model requests, with no words
-- anybody said. Kept 90 days.
CREATE TABLE IF NOT EXISTS perf (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  at TEXT NOT NULL,
  user TEXT NOT NULL,
  rows TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS perf_at ON perf (at);
