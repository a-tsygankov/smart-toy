import { MEASURES } from "./hint-words.js";
/** Which conversation a run played. An edited text, or the same with other expectations, is another conversation. */
export const conversation = (r) => r.scenario.version || r.scenario.id;
/** The conversations of these runs. `edited`: when this text was first played, where there are several texts of one. */
export function conversations(heads) {
    const by = new Map();
    for (const r of [...heads].sort((a, b) => (a.at < b.at ? -1 : 1)))
        if (!by.has(conversation(r)))
            by.set(conversation(r), { key: conversation(r), id: r.scenario.id, title: r.scenario.title, at: r.at });
    const all = [...by.values()];
    return all.map((c) => ({ key: c.key, title: c.title, edited: all.some((x) => x !== c && x.id === c.id) ? c.at : "" })).sort((a, b) => a.title.localeCompare(b.title));
}
const sum = (runs, f) => runs.reduce((n, r) => n + f(r), 0);
export function batches(heads) {
    const by = new Map();
    for (const r of heads) {
        const had = by.get(r.batch);
        if (had)
            had.push(r);
        else
            by.set(r.batch, [r]);
    }
    return [...by].map(([id, runs]) => ({
        id, at: id, origin: runs[0].origin, runs, scenarios: new Set(runs.map((r) => r.scenario.id)).size,
        models: [...new Set(runs.map((r) => r.llm.id))], passed: sum(runs, (r) => r.passed), checks: sum(runs, (r) => r.checks),
    })).sort((a, b) => (a.id < b.id ? 1 : -1));
}
export function columns(heads) {
    const by = new Map();
    for (const r of [...heads].sort((a, b) => (a.id.length - b.id.length) || (a.id < b.id ? -1 : 1))) {
        const key = [r.batch, r.llm.id, r.everyTurn, r.patient, r.offStory ?? "mark"].join("|");
        const had = by.get(key);
        if (had)
            had.runs.push(r);
        else
            by.set(key, { key, llm: r.llm, everyTurn: r.everyTurn, patient: r.patient, offStory: r.offStory ?? "mark", batch: r.batch, origin: r.origin, runs: [r] });
    }
    return [...by.values()];
}
/** Only what every column has played can be compared. `left`: the titles that were taken out. */
export function comparable(cols) {
    const has = cols.map((c) => new Set(c.runs.map(conversation))), left = new Map();
    const shared = cols.map((c) => ({ ...c, runs: c.runs.filter((r) => {
            if (has.every((s) => s.has(conversation(r))))
                return true;
            left.set(conversation(r), r.scenario.title);
            return false;
        }) }));
    return { cols: shared, left: [...new Set(left.values())] };
}
const share = (part, whole) => (whole ? part / whole : null);
export const seconds = (ms) => (ms < 0 ? "–" : (ms / 1000).toFixed(ms < 9950 ? 1 : 0) + " s");
const middle = (list) => (list.length ? [...list].sort((a, b) => a - b)[(list.length - 1) >> 1] : null);
// The columns with the best value, unless they are all the same.
function best(values, high) {
    const known = values.filter((v) => v !== null);
    if (known.length < 2)
        return [];
    const top = high ? Math.max(...known) : Math.min(...known);
    const which = values.flatMap((v, i) => (v === top ? [i] : []));
    return which.length === known.length ? [] : which;
}
export function overview(cols) {
    const row = (label, hint, high, value, text) => {
        const values = cols.map(value);
        return { label, hint, values, text: cols.map((c, i) => (values[i] === null ? "–" : text(c, values[i]))), best: high === null ? [] : best(values, high) };
    };
    const of = (a, b) => `${Math.round((100 * a) / b)}% (${a} of ${b})`;
    return [
        row("Expectations met", MEASURES.met, true, (c) => share(sum(c.runs, (r) => r.passed), sum(c.runs, (r) => r.checks)), (c) => of(sum(c.runs, (r) => r.passed), sum(c.runs, (r) => r.checks))),
        row("Model answered", MEASURES.answered, true, (c) => share(sum(c.runs, (r) => r.answered), sum(c.runs, (r) => r.asked)), (c) => of(sum(c.runs, (r) => r.answered), sum(c.runs, (r) => r.asked))),
        row("Usual answer time", MEASURES.usual, false, (c) => middle(c.runs.filter((r) => r.medianMs >= 0).map((r) => r.medianMs)), (_, v) => seconds(v)),
        row("Slowest answer", MEASURES.slowest, false, (c) => { const v = Math.max(-1, ...c.runs.map((r) => r.slowestMs)); return v < 0 ? null : v; }, (_, v) => seconds(v)),
        row("Replies thrown away", MEASURES.dropped, false, (c) => (sum(c.runs, (r) => r.answered) ? sum(c.runs, (r) => r.dropped) : null), (_, v) => String(v)),
        row("Tokens a question", MEASURES.tokens, null, (c) => share(sum(c.runs, (r) => r.promptTokens + r.completionTokens), sum(c.runs, (r) => r.asked)) || null, (_, v) => Math.round(v).toLocaleString("en")),
        ...(cols.some((c) => c.runs.some((r) => r.off !== undefined)) ? [row("Off the story", MEASURES.off, false, (c) => (c.runs.some((r) => r.off !== undefined) ? sum(c.runs, (r) => r.off ?? 0) : null), (_, v) => String(v))] : []),
        row("Runs cut short", MEASURES.cut, null, (c) => c.runs.filter((r) => r.stopped).length, (_, v) => String(v)),
    ];
}
/** The conversations of these columns, with each column's runs of it in order. */
export function byConversation(cols) {
    const order = [...new Set(cols.flatMap((c) => c.runs.map(conversation)))], known = new Map(conversations(cols.flatMap((c) => c.runs)).map((c) => [c.key, c]));
    return order.map((key) => ({ ...known.get(key), cells: cols.map((c) => c.runs.filter((r) => conversation(r) === key).sort((a, b) => a.attempt - b.attempt)) }));
}
const plain = (s) => s.toLowerCase().replace(/[^\p{L}\p{N}]+/gu, " ").trim();
/** The same line of the child beside each other. `differs`: the replies or the checks are not all alike. */
export function sideBySide(records) {
    const count = Math.max(0, ...records.map((r) => r?.turns.length ?? 0)), rows = [];
    for (let i = 0; i < count; i++) {
        const turns = records.map((r) => r?.turns[i] ?? null), first = turns.find((t) => !!t);
        const written = records.find((r) => r?.scenario.turns[i])?.scenario.turns[i];
        const kinds = new Set(turns.map((t) => t && JSON.stringify([plain(t.toy), t.checks.map((c) => c.ok)])));
        rows.push({ child: written?.child ?? first.child, silence: first.silence, note: first.note, at: turns.some((t) => t?.wakes) ? first.at ?? "" : "", turns, differs: kinds.size > 1 });
    }
    return rows;
}
/** The days a story takes; 0 for a single talk. */
export function storyDays(s) {
    const at = s.turns.map((t) => t.at).filter((t) => !!t);
    return at.length ? Math.round((Date.parse(at.at(-1).slice(0, 10)) - Date.parse(at[0].slice(0, 10))) / 86400000) + 1 : 0;
}
/** "13 h later", "12 days later". */
export const later = (minutes) => (minutes >= 2880 ? `${Math.round(minutes / 1440)} days` : minutes >= 120 ? `${Math.round(minutes / 60)} h` : `${minutes} min`) + " later";
/** What became of the device's memory meanwhile, a line each. */
export function passed(w) {
    return [
        w.on ? "Nobody switched it off" : "",
        w.game ? `The game (${w.game}) ${w.gameKept ? "goes on" : "is forgotten"}` : "",
        w.talk ? (w.talkKept ? "The last talk is still in mind" : "The last talk is over") : "",
        ...w.over.map((t) => `Over now: ${t}`),
        w.linesDropped ? `${w.linesDropped} spare ${w.linesDropped === 1 ? "line" : "lines"} too old to say` : "",
        w.sumsDropped ? `${w.sumsDropped} old ${w.sumsDropped === 1 ? "sum" : "sums"} dropped` : "",
        w.age ? `The child is ${w.age} now` : "",
        `${w.facts} ${w.facts === 1 ? "fact" : "facts"} kept`,
    ].filter(Boolean);
}
/** A scenario from the child's lines, one a line; "(silence)" is one. Null when nothing is said. */
export function ownScenario(id, title, lang, text, profile) {
    const turns = text.split("\n").map((l) => l.trim()).filter(Boolean).map((l) => (/^\((silence|тишина)\)$/i.test(l) ? { silence: true } : { child: l }));
    if (!turns.some((t) => t.child))
        return null;
    return { id, title: title.trim() || turns.find((t) => t.child).child.slice(0, 40), lang, group: "own", turns, ...(profile ? { profile } : {}) };
}
/** What a line may expect (scenario_run.cpp, kExpectations; docs/protocols/story-v1.md). */
export const EXPECTATIONS = ["child", "toy", "age", "colour", "animal", "step", "says", "saysNot", "game", "concern", "remembers", "imagines", "knows", "outdates", "asks", "lang", "intent", "activity", "wish", "correct", "remembersNot", "over", "talk"];
const isTime = (at) => typeof at === "string" && /^\d{4}-\d\d-\d\dT\d\d:\d\d$/.test(at) && new Date(at + "Z").toJSON()?.slice(0, 16) === at;
/** Why a conversation from a file cannot be played, or "". The simulator checks again before a run. */
export function storyProblem(v) {
    const s = v, object = (o) => !!o && typeof o === "object" && !Array.isArray(o);
    if (!object(v))
        return "it is not a conversation";
    if (typeof s.id !== "string" || !/^[\w-]{1,80}$/.test(s.id))
        return "its id must be 1 to 80 letters a to z, digits, - or _";
    if (typeof s.title !== "string" || !s.title.trim())
        return "it has no title";
    if (s.about !== undefined && typeof s.about !== "string")
        return "its “about” is not a text";
    if (s.lang !== "ru" && s.lang !== "en")
        return "its language is not ru or en";
    if (!Array.isArray(s.turns) || !s.turns.length)
        return "it has no lines";
    const dated = s.turns.some((t) => t?.at), most = dated ? 600 : 60;
    if (s.turns.length > most)
        return `it has more than ${most} lines`;
    let clock = "";
    for (const [i, turn] of s.turns.entries()) {
        const t = turn, line = `line ${i + 1}`;
        if (!object(t) || (typeof t.child !== "string" && t.silence !== true))
            return `${line} says nothing`;
        if (t.note !== undefined && typeof t.note !== "string")
            return `${line} has a note that is not a text`;
        if (dated && !i && !t.at)
            return "line 1 has no time, and later ones do";
        if (t.at !== undefined) {
            if (!isTime(t.at))
                return `${line} has a time that cannot be read: ${String(t.at)}. Write it like 2026-12-16T17:30`;
            if (t.at < clock)
                return `${line} is earlier than the line before it`;
            clock = t.at;
        }
        else if (clock)
            clock = new Date(Date.parse(clock + "Z") + 60000).toJSON().slice(0, 16);
        for (const list of ["expect", "must", "hello"]) {
            if (t[list] !== undefined && !object(t[list]))
                return `${line} has “${list}” that is not a list of expectations`;
            const unknown = Object.keys(t[list] ?? {}).find((k) => !EXPECTATIONS.includes(k));
            if (unknown)
                return `${line} expects something unknown: ${unknown}`;
        }
        if (t.right !== undefined && (!object(t.right) || !t.right.reaction))
            return `${line} has a right answer that says nothing`;
    }
    return "";
}
/** The conversations in a file, {"scenarios": […]}. Throws with a reason a person can act on. */
export function readStories(text) {
    let v;
    try {
        v = JSON.parse(text.replace(/^\uFEFF/, ""));
    }
    catch (e) {
        throw new Error(`This is not a story file: ${e instanceof Error ? e.message : String(e)}.`);
    }
    if (v?.format === "smart-toy-story" && v.version !== 1)
        throw new Error("This story file is of a newer version. Update the simulator.");
    const list = Array.isArray(v?.scenarios) ? v.scenarios : [];
    if (!list.length)
        throw new Error("There is no story in this file.");
    for (const [i, s] of list.entries()) {
        const problem = storyProblem(s);
        if (problem)
            throw new Error(`“${s?.title || s?.id || `Story ${i + 1}`}”: ${problem}.`);
    }
    return list;
}
/** A conversation as a file, to change or to share. Its place in this simulator's list stays out. */
export function storyFile(s) {
    const { group: _, ...story } = s;
    return JSON.stringify({ format: "smart-toy-story", version: 1, scenarios: [story] }, null, 2) + "\n";
}
export const isRecord = (v) => {
    const r = v;
    return !!r && r.format === 1 && Array.isArray(r.turns) && typeof r.head?.id === "string" && /^[\w-]{1,80}$/.test(r.head.id) && typeof r.head.batch === "string" && !!r.head.llm && !!r.head.scenario && Array.isArray(r.scenario?.turns);
};
