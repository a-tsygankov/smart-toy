// What a reviewer's comment carries besides their words: the part of the log
// around the line it is about, and how the page's own parts were doing.
// Pure functions, tested in web/test/diagnostics.test.mjs.
(function (root) {
  const BEFORE = 30, AFTER = 10, LAST = 60;

  // The lines around the toy's line `id` and the last ones, oldest first, at
  // most `maxChars` of JSON: the oldest far from the line go first.
  function sectionOf(trail, id, maxChars = 90000) {
    const at = id ? trail.findIndex((e) => e.id === id) : -1;
    const near = (i) => at >= 0 && i >= at - BEFORE && i <= at + AFTER;
    let picked = trail.map((e, i) => ({ e, i })).filter(({ i }) => near(i) || i >= trail.length - LAST);
    let size = picked.reduce((n, { e }) => n + JSON.stringify(e).length + 1, 2);
    while (size > maxChars && picked.length > 1) {
      let drop = picked.findIndex(({ i }) => !near(i));
      if (drop < 0) drop = picked[0].i === at ? picked.length - 1 : 0;
      size -= JSON.stringify(picked[drop].e).length + 1;
      picked.splice(drop, 1);
    }
    return picked.map(({ e }) => e);
  }

  const seconds = (ms) => (ms >= 60000 ? Math.ceil(ms / 60000) + " min" : Math.ceil(ms / 1000) + " s");

  // One provider in words: "groq: ready, last answer 640 ms".
  function describeProvider(p) {
    const parts = [];
    if (p.state === "ready") parts.push(p.lastMs ? "ready, last answer " + p.lastMs + " ms" : "ready");
    else if (p.state === "unchecked") parts.push("not checked yet");
    else if (p.state === "resting") parts.push((p.why || "resting") + ", next try in " + seconds(p.restMs));
    else parts.push("off: " + (p.why || "unknown"));
    if (p.calls) parts.push(p.calls + (p.calls === 1 ? " call" : " calls") + (p.failures ? ", " + p.failures + " failed" : ""));
    if (p.keyFrom) parts.push("key from " + (p.keyFrom === "environment" ? "an environment variable" : p.keyFrom));
    return p.name + (p.model ? " (" + p.model + ")" : "") + ": " + parts.join("; ");
  }

  // The status light: { level: ok | warn | bad | idle, text }.
  function llmLight(health) {
    const list = health.providers || [];
    const first = list.find((p) => p.state === "ready");
    if (health.state === "none") return { level: "bad", text: "LLM: none, script only" };
    if (health.state === "unchecked") return { level: "idle", text: "LLM: checking…" };
    if (!first) return { level: "bad", text: "LLM: not answering, script only" };
    const ms = first.lastMs ? " · " + (first.lastMs / 1000).toFixed(1) + " s" : "";
    return { level: health.state === "online" ? "ok" : "warn", text: "LLM: " + first.name + ms };
  }

  // Characters as the toy counts them (an emoji is one).
  const count = (s) => [...s].length;
  function counter(s, max) {
    const n = count(s);
    return { n, text: n + " / " + max, level: n > max ? "over" : n >= max * 0.9 ? "near" : "" };
  }

  root.ToyDiagnostics = { sectionOf, describeProvider, llmLight, counter };
})(globalThis);
