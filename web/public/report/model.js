// What the report shows, worked out from /api/findings. No page here
// (web/test/report.test.mjs).

export const CAUSES = { toy: "The toy's own rules", instructions: "What the toy tells or allows the model", model: "The model" };

const lineKey = (scenario, line) => scenario + "\n" + line;

// Results of a line, each model by the newest build it was played on. "No model" is left out:
// the report is about the toy as a child meets it.
export function results(lines) {
  const by = new Map();
  for (const l of lines) {
    if (l.model === "script") continue;
    const key = lineKey(l.scenario, l.line), models = by.get(key)?.models ?? new Map(), had = models.get(l.model);
    if (!had || had.at < l.at) models.set(l.model, l);
    by.set(key, { scenario: l.scenario, title: l.title, line: l.line, models });
  }
  return new Map([...by].map(([key, r]) => {
    const models = [...r.models.values()].sort((a, b) => b.good / b.tries - a.good / a.tries || (a.model < b.model ? -1 : 1));
    return [key, { ...r, models, tries: sum(models, "tries"), good: sum(models, "good"), at: models.reduce((t, m) => (m.at > t ? m.at : t), "") }];
  }));
}
const sum = (list, key) => list.reduce((n, x) => n + x[key], 0);

export const shortModel = (id) => id.replace(/^([^/]+)\/(?:.*\/)?/, "").replace(/^smart-toy$/, "local Gemma").replace(/-instruct.*$|-latest$/, "");

// "3 of 17 tries went well", and whether a fix holds.
export function evidence(finding, found) {
  const r = found.get(lineKey(finding.scenario, finding.line));
  if (!finding.line || !r) return { state: "none", text: finding.line ? "This line has not been played yet." : "", models: [] };
  if (finding.status !== "fixed") return { state: r.good === r.tries ? "good" : "bad", text: `${r.good} of ${r.tries} tries went well`, models: r.models };
  const since = r.models.filter((m) => m.at > finding.changed_at), tries = sum(since, "tries"), good = sum(since, "good");
  if (!tries) return { state: "waiting", text: "Not played again since the fix.", models: [] };
  return { state: good === tries ? "good" : "bad", text: `Since the fix, ${good} of ${tries} tries went well`, models: since };
}

// Lines that fail at least half of the time and are not in the report.
export function missing(findings, found) {
  const known = new Set(findings.map((f) => lineKey(f.scenario, f.line)));
  return [...found].filter(([key, r]) => !known.has(key) && r.tries >= 3 && r.good * 2 <= r.tries).map(([, r]) => r)
    .sort((a, b) => a.good / a.tries - b.good / b.tries || b.tries - a.tries);
}

export function groups(findings) {
  const of = (s) => findings.filter((f) => f.status === s);
  return { open: of("open"), fixed: of("fixed"), dropped: of("dropped") };
}

// Only addresses of this project's pull requests and commits become links.
export const fixLink = (text) => (/^https:\/\/github\.com\/a-tsygankov\/smart-toy\/(pull\/\d+|commit\/[0-9a-f]{7,40})$/.test(text) ? text : "");
export const fixName = (text) => text.replace(/^.*\/pull\//, "PR ").replace(/^.*\/commit\/(.{7}).*$/, "commit $1");
export const fixFrom = (typed) => (/^(?:PR ?)?#?(\d+)$/i.test(typed.trim()) ? "https://github.com/a-tsygankov/smart-toy/pull/" + typed.trim().match(/\d+/)[0] : typed.trim());
