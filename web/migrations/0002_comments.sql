-- Reviewers' comments with the context to analyse them (state, the toy's
-- face, a log snippet, the last LLM requests and responses). Marks on the
-- toy's lines are copied here too, so one table holds everything to analyse.
-- Read by the daily feedback analysis (docs/feedback-reports/PROCEDURE.md).
CREATE TABLE IF NOT EXISTS comments (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  created_at TEXT NOT NULL,
  user TEXT NOT NULL,
  kind TEXT NOT NULL,            -- 'mark' (on a toy line), 'comment' (on a toy line) or 'general' (not about one line)
  category TEXT NOT NULL DEFAULT '', -- mark reason (too_hard, scary...) or comment topic (bug, behaviour, ui, idea)
  text TEXT NOT NULL DEFAULT '', -- the reviewer's note
  better TEXT NOT NULL DEFAULT '', -- a better line, for marks
  line TEXT NOT NULL DEFAULT '', -- the toy's line it is about
  source TEXT NOT NULL DEFAULT '', -- where the line came from (joke.ru.3, llm:groq/..., script)
  build TEXT NOT NULL DEFAULT '', -- the git commit the Worker was deployed from
  state TEXT NOT NULL DEFAULT '{}', -- JSON: toy status, band, language, voice, browser
  log TEXT NOT NULL DEFAULT '[]',   -- JSON: the last conversation and diagnostic lines
  llm TEXT NOT NULL DEFAULT '[]',   -- JSON: the last LLM exchanges (request, response, status, ms)
  screenshot TEXT NOT NULL DEFAULT '', -- data:image/jpeg;base64 of the toy's face when it said the line
  screenshot_now TEXT NOT NULL DEFAULT '' -- the face when the comment was written
);
CREATE INDEX IF NOT EXISTS comments_created ON comments (created_at);
