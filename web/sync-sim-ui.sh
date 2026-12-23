#!/usr/bin/env bash
# Copies the built shared interface from a checkout of a-tsygankov/tools into
# public/sim-ui/. Edit it there (sim-ui/src), never here.
#   web/sync-sim-ui.sh ../tools
set -euo pipefail
from="${1:?usage: web/sync-sim-ui.sh <checkout of a-tsygankov/tools>}/sim-ui"
to="$(cd "$(dirname "$0")" && pwd)/public/sim-ui"
(cd "$from" && npm ci --silent && npm run build --silent)
rm -rf "$to"
mkdir -p "$to"
cp "$from"/dist/*.js "$from"/dist/sim-ui.css "$from"/dist/VERSION "$to"/
echo "sim-ui $(cat "$to/VERSION")"
