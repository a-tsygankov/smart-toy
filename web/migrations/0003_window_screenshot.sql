-- The simulator's whole window as it was when the reviewer pressed Mark
-- (data:image/jpeg;base64), beside the toy's face alone. Empty: switched off
-- in the form, an older page, or a browser that cannot draw it.
ALTER TABLE comments ADD COLUMN screenshot_window TEXT NOT NULL DEFAULT '';
