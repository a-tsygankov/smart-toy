// Recorded runs of written conversations, and how they are compared. Pure
// functions, no page (test/runs.test.mjs). The records come from the simulator.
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
        const key = [r.batch, r.llm.id, r.everyTurn, r.patient].join("|");
        const had = by.get(key);
        if (had)
            had.runs.push(r);
        else
            by.set(key, { key, llm: r.llm, everyTurn: r.everyTurn, patient: r.patient, batch: r.batch, origin: r.origin, runs: [r] });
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
        row("Expectations met", "How often the toy did what the scenario expects.", true, (c) => share(sum(c.runs, (r) => r.passed), sum(c.runs, (r) => r.checks)), (c) => of(sum(c.runs, (r) => r.passed), sum(c.runs, (r) => r.checks))),
        row("Model answered", "Answers that came in time and could be used.", true, (c) => share(sum(c.runs, (r) => r.answered), sum(c.runs, (r) => r.asked)), (c) => of(sum(c.runs, (r) => r.answered), sum(c.runs, (r) => r.asked))),
        row("Usual answer time", "The middle one of the runs' typical times.", false, (c) => middle(c.runs.filter((r) => r.medianMs >= 0).map((r) => r.medianMs)), (_, v) => seconds(v)),
        row("Slowest answer", "The longest a child would have waited for the model.", false, (c) => { const v = Math.max(-1, ...c.runs.map((r) => r.slowestMs)); return v < 0 ? null : v; }, (_, v) => seconds(v)),
        row("Replies thrown away", "The model's words that did not pass the toy's own safety, language or age check.", false, (c) => (sum(c.runs, (r) => r.answered) ? sum(c.runs, (r) => r.dropped) : null), (_, v) => String(v)),
        row("Tokens a question", "Read and written, as the provider counts them.", null, (c) => share(sum(c.runs, (r) => r.promptTokens + r.completionTokens), sum(c.runs, (r) => r.asked)) || null, (_, v) => Math.round(v).toLocaleString("en")),
        row("Runs cut short", "Stopped by hand, or the model's quota ran out.", null, (c) => c.runs.filter((r) => r.stopped).length, (_, v) => String(v)),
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
        rows.push({ child: written?.child ?? first.child, silence: first.silence, note: first.note, turns, differs: kinds.size > 1 });
    }
    return rows;
}
/** A scenario from the child's lines, one a line; "(silence)" is one. Null when nothing is said. */
export function ownScenario(id, title, lang, text, profile) {
    const turns = text.split("\n").map((l) => l.trim()).filter(Boolean).map((l) => (/^\((silence|тишина)\)$/i.test(l) ? { silence: true } : { child: l }));
    if (!turns.some((t) => t.child))
        return null;
    return { id, title: title.trim() || turns.find((t) => t.child).child.slice(0, 40), lang, group: "own", turns, ...(profile ? { profile } : {}) };
}
export const isRecord = (v) => {
    const r = v;
    return !!r && r.format === 1 && Array.isArray(r.turns) && typeof r.head?.id === "string" && /^[\w-]{1,80}$/.test(r.head.id) && typeof r.head.batch === "string" && !!r.head.llm && !!r.head.scenario && Array.isArray(r.scenario?.turns);
};
