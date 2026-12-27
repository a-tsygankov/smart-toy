// Which of the browser's voices says the toy's lines. A person's choice is
// kept for each language in this browser; without one, the best there is.
// No DOM here; tested in web/test/browser-voices.test.mjs.

const code = (l) => (l === "en" ? "en" : "ru");
const key = (l) => "toy.voice." + code(l);

// Better-sounding ones first. Names are in the system's language.
const rank = (v) => [/premium|премиум/i, /enhanced|улучш/i, /google|natural|online/i].findIndex((r) => r.test(v.name)) >>> 0;

/** The voices for a language, best first; the browser's own order otherwise. */
export function voicesFor(voices, l) {
  const seen = new Set();
  return voices
    // Android writes ru_RU.
    .filter((v) => v.lang.toLowerCase().split(/[-_]/)[0] === code(l) && !seen.has(v.voiceURI) && seen.add(v.voiceURI))
    .sort((a, b) => rank(a) - rank(b));
}

export function savedVoice(storage, l) {
  try { return storage.getItem(key(l)) || ""; } catch { return ""; }
}

/** uri "": the best there is again. */
export function saveVoice(storage, l, uri) {
  try { if (uri) storage.setItem(key(l), uri); else storage.removeItem(key(l)); } catch { /* this visit only */ }
}

/** The chosen voice, or the best while the chosen one is not here. */
export function pickVoice(voices, l, uri) {
  const list = voicesFor(voices, l);
  return list.find((v) => v.voiceURI === uri) || list[0] || null;
}

/** [value, label] pairs for the menu. */
export function voiceChoices(voices, l, uri) {
  const list = voicesFor(voices, l);
  const label = (v) => list.some((o) => o !== v && o.name === v.name) ? `${v.name} (${v.lang})` : v.name;
  const pairs = [["", list.length ? "Best here: " + label(list[0]) : "No voice for this language"], ...list.map((v) => [v.voiceURI, label(v)])];
  if (uri && !list.some((v) => v.voiceURI === uri)) pairs.push([uri, "Your choice (not on this device now)"]);
  return pairs;
}
