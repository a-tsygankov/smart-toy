// The rules by which the page listens with TinyASR. The desktop simulator has
// the same ones: toy/backends/sim/src/sim_tinyasr.cpp. Change both.

// Its speech detector misses a word that starts at once, and now and then one
// after a certain silence. Other amounts find most of them. Milliseconds.
const PADS = [[300, 300], [500, 500], [150, 150], [700, 300]];
const QUIET = 600 / 32768; // below this there is no voice in it

const words = (text) => text.split(" ").filter(Boolean);
const latin = (word) => /[a-z]/i.test(word);
const cyrillic = (word) => /[а-яё]/i.test(word);
// The brain's own words for it: languageRequest in toy/brain/src/nlu.cpp.
const asksEnglish = (text) => /speak english|in english/i.test(text);

/** decode(before, after, lang): the words with so much silence around the sound, or "". */
export function hearWith(decode, lang) {
  const other = lang === "ru" ? "en" : "ru";
  for (const [before, after] of PADS) {
    const text = decode(before, after, lang);
    if (!text) continue;
    // "Speak English" to a Russian toy comes out as "Спик English". But "Смотрю
    // YouTube" is Russian, and English would make "Smart through YouTube" of it.
    const all = words(text);
    if (lang === "ru" && all.filter(latin).length * 2 >= all.length) {
      const english = decode(before, after, other);
      if (words(english).length >= 2 && (!all.some(cyrillic) || asksEnglish(english))) return english;
    }
    return text;
  }
  // Perhaps the child changed the language. One word is too little to tell.
  const text = decode(...PADS[1], other);
  return words(text).length >= 2 ? text : "";
}

/** The words in samples at 16 kHz. engine: an Engine. */
export function hear(engine, samples, lang) {
  if (!samples.some((v) => Math.abs(v) >= QUIET)) return "";
  return hearWith((before, after, l) => {
    const x = new Float32Array(samples.length + (before + after) * 16);
    x.set(samples, before * 16);
    return engine.transcribe(x, l);
  }, lang);
}
