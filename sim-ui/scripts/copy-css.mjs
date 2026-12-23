import { copyFileSync, readFileSync, writeFileSync } from "node:fs";
const at = (p) => new URL("../" + p, import.meta.url);
copyFileSync(at("src/sim-ui.css"), at("dist/sim-ui.css"));
writeFileSync(at("dist/VERSION"), JSON.parse(readFileSync(at("package.json"), "utf8")).version + "\n");
