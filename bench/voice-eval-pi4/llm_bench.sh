#!/usr/bin/env bash
# On the Pi: real brain turns through llama-server for each GGUF given (alt/llm/), one server at a time.
#   ./llm_bench.sh MODEL.gguf [MODEL.gguf ...]   -> alt/llm/replies-<model>.jsonl, alt/llm/turns-<model>.log
# Score the replies on the Mac: alt/llm/bin-mac/brain_turns check < replies-<model>.jsonl
set -euo pipefail
cd "$(dirname "$0")/alt/llm"
for m in "$@"; do
  n=$(basename "$m" .gguf)
  ./bin/llama-server -m "$m" -t 4 -c 8192 --jinja --port 8080 --host 127.0.0.1 > "server-$n.log" 2>&1 &
  pid=$!
  until curl -sf http://127.0.0.1:8080/health >/dev/null; do sleep 1; done
  echo "## $n (llama-server, 4 threads); RSS after load: $(ps -o rss= -p $pid) KB"
  python3 ../../llm_turns.py turns.jsonl "replies-$n.jsonl" | tee "turns-$n.log"
  echo "RSS at end: $(ps -o rss= -p $pid) KB"
  kill $pid; wait $pid 2>/dev/null || true
done
