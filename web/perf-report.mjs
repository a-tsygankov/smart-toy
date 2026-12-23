#!/usr/bin/env node
// The performance report as Markdown, from the desktop simulator's log or from
// rows of the hosted one's database (docs/protocols/perf-log-v1.md):
//   node web/perf-report.mjs [--days N] .toy-sim/perf/*.jsonl
//   node web/perf-report.mjs rows.json   ([{"rows":"[…]"}] or [{"t":…},…])
import { readFileSync } from "node:fs";
import { isPerfRow, parsePerf, perfReports, perfText } from "./public/sim-ui/perf.js";

const files = process.argv.slice(2), at = files.indexOf("--days");
const days = at >= 0 ? Number(files.splice(at, 2)[1]) : 0;
if (!files.length || !(days >= 0)) {
  console.error("usage: node web/perf-report.mjs [--days N] FILE...");
  process.exit(2);
}
// Finds the rows wherever a query's answer has put them.
function rowsIn(v) {
  if (isPerfRow(v)) return [v];
  if (typeof v === "string" && v.startsWith("[")) { try { return rowsIn(JSON.parse(v)); } catch { return []; } }
  return v && typeof v === "object" ? Object.values(v).flatMap(rowsIn) : [];
}
const rows = files.flatMap((f) => {
  const text = readFileSync(f, "utf8");
  try { return rowsIn(JSON.parse(text)); } catch { return parsePerf(text); }
});
console.log(perfText(perfReports(rows, days ? new Date(Date.now() - days * 86400_000).toISOString() : "")));
