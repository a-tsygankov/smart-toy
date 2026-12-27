// Python's regular expressions in JavaScript: \w and \b that know Cyrillic,
// (?P<name>…) groups, and re.sub with a function that sees the whole match.
const W = String.raw`\p{L}\p{N}_`;
const EDGE = `(?:(?<=[${W}])(?![${W}])|(?<![${W}])(?=[${W}]))`;

export function rx(source, flags = "gu") {
  let out = "", inClass = false;
  for (let i = 0; i < source.length; i++) {
    const c = source[i];
    if (c === "\\") {
      const next = source[++i];
      out += next === "w" ? (inClass ? W : `[${W}]`) : next === "b" ? EDGE : c + next;
      continue;
    }
    if (c === "[" && !inClass) inClass = true;
    else if (c === "]" && inClass) inClass = false;
    if (!inClass && source.startsWith("(?P<", i)) { out += "(?<"; i += 3; continue; }
    out += c;
  }
  return new RegExp(out, flags);
}

/** m: the match, with m.end and its named groups as m.g. */
export function sub(re, text, say) {
  let out = "", at = 0;
  for (const m of text.matchAll(re)) {
    m.end = m.index + m[0].length;
    m.g = m.groups ?? {};
    out += text.slice(at, m.index) + say(m);
    at = m.end;
  }
  return out + text.slice(at);
}

export const escape = (s) => s.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
