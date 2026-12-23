-- Written conversations played to language models (ADR 0014), one row a run.
-- head: what the list shows and compares; record: everything (JSON, format 1
-- of docs/protocols/scenario-run-v1.md). Ids start with the time.
CREATE TABLE IF NOT EXISTS runs (
  id TEXT PRIMARY KEY,
  user TEXT NOT NULL,
  created_at TEXT NOT NULL,
  head TEXT NOT NULL,
  record TEXT NOT NULL
);
