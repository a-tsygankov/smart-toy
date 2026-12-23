#!/usr/bin/env bash
# Builds the simulators' interface (sim-ui/src) into public/sim-ui/, the copy
# the hosted page and toy-sim use. The copy is committed, so building toy-sim
# needs no Node.js. Edit sim-ui/src, never the copy; CI checks they match.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
from="$root/sim-ui" to="$root/web/public/sim-ui"
(cd "$from" && npm ci --silent && rm -rf dist && npm run build --silent)
rm -rf "$to"
mkdir -p "$to"
cp "$from"/dist/*.js "$from"/dist/sim-ui.css "$from"/dist/VERSION "$to"/
echo "sim-ui $(cat "$to/VERSION")"
