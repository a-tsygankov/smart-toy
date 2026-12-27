-- Forget in the parent app also clears the copy of a fact that a mark or a
-- comment took along (docs/design/memory-engine-v2.md). Rows stored before this
-- change get 0 and stay as they are: clearing cannot be undone, and nobody was
-- told about it when they were written. New rows are stored with 1.
ALTER TABLE comments ADD COLUMN forgettable INTEGER NOT NULL DEFAULT 0;
