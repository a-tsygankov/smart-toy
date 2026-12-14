-- Each reviewer's own toy memory: the brain's storage blobs (brain.profile,
-- brain.voice, brain.feedback), keyed by the reviewer's identity.
CREATE TABLE IF NOT EXISTS blobs (
  user TEXT NOT NULL,
  key TEXT NOT NULL,
  value BLOB NOT NULL,
  updated_at TEXT NOT NULL,
  PRIMARY KEY (user, key)
);
-- LLM calls per reviewer per day, for the daily cap.
CREATE TABLE IF NOT EXISTS usage (
  user TEXT NOT NULL,
  day TEXT NOT NULL,
  llm_calls INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (user, day)
);
