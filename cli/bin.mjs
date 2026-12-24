#!/usr/bin/env node
// Checks Node.js before loading the TypeScript, which older versions cannot run.
const [major, minor] = process.versions.node.split(".").map(Number);
if (major < 22 || (major === 22 && minor < 19)) {
  console.error(`smart-toy needs Node.js 22.19 or newer; this is ${process.version}. Windows: winget install OpenJS.NodeJS.LTS. macOS: brew install node.`);
  process.exit(1);
}
const { main } = await import("./src/main.ts");
process.exitCode = await main(process.argv.slice(2));
