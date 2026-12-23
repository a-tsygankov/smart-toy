#!/usr/bin/env bash
# Starts the toy simulator with everything on (macOS and Linux; run-sim.ps1 is
# the Windows one): the saved child profile and memories (.toy-sim), microphone
# recognition, the local model if get-llm.sh downloaded one, the LLM (keys from the environment, cloud-secrets.local.env or setup-secrets.local.ps1,
# read as text, never printed), the saved voice, and the voice played on this
# computer too (--laptop-speaker). Run from anywhere:
#   toy/tools/run-sim.sh [--voice macos-milena] [--pitch 5] [--lang en] [--forget] [more toy-sim options]
# Uses the newest toy-sim under build/ (build/toy, build/toy-voices, ...).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"   # toy-sim finds .toy-sim/ (memory, voices, recognition) and the secrets file here

EXE=""
NEWEST=0
while IFS= read -r -d '' f; do
  [ -x "$f" ] || continue
  # GNU stat first: BSD stat has no -c and prints nothing; GNU stat -f would
  # print file-system details for $f before failing.
  t=$(stat -c %Y "$f" 2>/dev/null || stat -f %m "$f")
  if [ "$t" -gt "$NEWEST" ]; then NEWEST=$t; EXE=$f; fi
done < <(find "$ROOT/build" -type f -name toy-sim -print0 2>/dev/null)
if [ -z "$EXE" ]; then
  echo "toy-sim not found under build/. Build it first (see toy/README.md)." >&2
  exit 1
fi

# The voice always plays on this computer too (--laptop-speaker), board or not.
ARGS=(--llm auto --laptop-speaker "$@")
# The local model (toy/tools/get-llm.sh), if downloaded: started now and
# stopped when the simulator closes (TOY_NO_LOCAL_LLM=1 skips it). With
# Ollama nothing is started here: Ollama runs on its own.
LLM_PID=""
[ -n "${TOY_NO_LOCAL_LLM:-}" ] || LLM_PID="$("$ROOT/toy/tools/start-llm.sh" | tail -1)"
echo "Starting $EXE ${ARGS[*]}"
if [ -n "$LLM_PID" ]; then
  trap 'kill "$LLM_PID" 2>/dev/null || true' EXIT
  # Loading takes a few seconds. toy-sim looks once at the start and then
  # leaves a server that does not answer alone for ten minutes.
  for _ in $(seq 60); do
    curl -fs --max-time 1 http://127.0.0.1:8080/health >/dev/null 2>&1 && break
    kill -0 "$LLM_PID" 2>/dev/null || break
    sleep 0.5
  done
  "$EXE" "${ARGS[@]}"
else
  exec "$EXE" "${ARGS[@]}"
fi
