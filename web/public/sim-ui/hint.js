/** What takes the keyboard by itself, or passes a press on to such an element. */
export const PRESSED = "button, a, input, select, textarea, summary, label";
/**
 * Gives an element its popup hint (hints.ts shows it). One that cannot be
 * pressed, such as a table header, becomes a tab stop, so that the keyboard
 * reaches its hint too.
 */
export function setHint(el, hint) {
    if (!hint)
        return;
    const { en, ru } = typeof hint === "string" ? { en: hint, ru: "" } : hint;
    if (el.getAttribute("data-hint") !== en)
        el.setAttribute("data-hint", en);
    if ((el.getAttribute("data-hint-ru") ?? "") !== ru)
        el.setAttribute("data-hint-ru", ru);
    if (!el.matches(PRESSED) && !el.hasAttribute("tabindex"))
        el.setAttribute("tabindex", "0");
}
/** The hint's words in a language; English where there is no Russian. */
export const hintWords = (hint, lang) => (typeof hint === "string" ? hint : hint[lang] || hint.en);
/** Hints one below the other, each language apart. */
export function joinHints(...hints) {
    const all = hints.filter((x) => !!x);
    if (!all.length)
        return undefined;
    return { en: all.map((x) => hintWords(x, "en")).join("\n"), ru: all.map((x) => hintWords(x, "ru")).join("\n") };
}
/** A hint with the words of the choices that have some: "Balanced: draws faster." */
export const withChoices = (hint, options = []) => joinHints(hint, ...options.map((o) => o.hint && { en: `${o.label}: ${hintWords(o.hint, "en")}`, ru: `${o.label}: ${hintWords(o.hint, "ru")}` }));
/** "ru" or "en" for a saved choice; anything else follows the device. */
export const hintLang = (saved, device = "") => (saved === "ru" || saved === "en" ? saved : /^ru\b/i.test(device) ? "ru" : "en");
