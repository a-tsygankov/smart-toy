#!/usr/bin/env bash
# One command for the models, the simulators, the tests and the deployment.
# Usage: ./smart-toy.sh help        Guide: docs/commands.md
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if ! command -v node >/dev/null; then
  echo "smart-toy needs Node.js 22.19 or newer: https://nodejs.org (macOS: brew install node)" >&2
  exit 1
fi
exec node "$here/cli/bin.mjs" "$@"
