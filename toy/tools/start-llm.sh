#!/usr/bin/env bash
# Starts the local model server (llama.cpp's llama-server, from get-llm.sh) in
# the background unless something already listens on its port, and prints its
# process id so the caller can stop it later. Nothing happens without a model.
# Usage: toy/tools/start-llm.sh [port]
set -euo pipefail
PORT="${1:-8080}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
DIR="$ROOT/.toy-sim/llm"
# The toy's usual model where there are several (smart-toy models use picks another).
MODEL="$DIR/models/gemma-3-4b-it-Q4_K_M.gguf"
[ -e "$MODEL" ] || MODEL="$(ls "$DIR"/models/*.gguf 2>/dev/null | head -1 || true)"
SERVER=""
if [ -x "$DIR/bin/llama-server" ]; then SERVER="$DIR/bin/llama-server"
elif command -v llama-server >/dev/null; then SERVER="$(command -v llama-server)"; fi
if [ -z "$MODEL" ] || [ -z "$SERVER" ]; then
  echo "No local model (toy/tools/get-llm.sh gets one); toy-sim uses the online providers." >&2
  exit 0
fi
if curl -fs --max-time 1 "http://127.0.0.1:$PORT/health" >/dev/null 2>&1; then
  echo "Something already answers on port $PORT; using it." >&2
  exit 0
fi
CORES="$( (nproc || sysctl -n hw.physicalcpu) 2>/dev/null || echo 4)"
THREADS=$(( CORES > 4 ? CORES / 2 : CORES ))
# --alias: the name toy-sim prefers; -c: room for the instructions and the talk.
LD_LIBRARY_PATH="$DIR/bin${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
  nohup "$SERVER" -m "$MODEL" --alias smart-toy -c 8192 --host 127.0.0.1 --port "$PORT" \
  -t "$THREADS" --jinja -ngl 99 > "$DIR/llama-server.log" 2>&1 &
echo "Started llama-server (pid $!) with $(basename "$MODEL") on 127.0.0.1:$PORT; log in $DIR/llama-server.log" >&2
echo $!
