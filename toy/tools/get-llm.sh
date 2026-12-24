#!/usr/bin/env bash
# Downloads a small local language model for toy-sim on Linux or macOS, so the
# toy understands the child and plays games without the internet and keys.
# toy-sim asks it first and falls back to the online providers when it is not
# running or too slow. (get-llm.ps1 is the Windows one; same choices.)
#   ollama    (default when `ollama` is on PATH): pulls gemma3:4b and names the
#             toy's copy "smart-toy" with an 8k context; toy-sim finds it on :11434.
#   llamacpp  llama.cpp's llama-server on :8080 (run-sim.sh starts it): uses
#             llama-server from PATH (brew install llama.cpp) or downloads the
#             release build into .toy-sim/llm/bin, and the model file into
#             .toy-sim/llm/models.
# Model: Google Gemma 3 4B instruct, 4-bit (~2.5 GB). Terms: https://ai.google.dev/gemma/terms
# Usage: toy/tools/get-llm.sh [--engine auto|llamacpp|ollama] [--tag b7000] [--no-model] [--check]
#   --no-model  the llama.cpp server only (smart-toy models install downloads the model)
set -euo pipefail
ENGINE=auto; TAG=""; CHECK=0; MODEL=1
while [ $# -gt 0 ]; do
  case "$1" in
    --engine) ENGINE="$2"; shift ;;
    --tag) TAG="$2"; shift ;;
    --no-model) MODEL=0 ;;
    --check) CHECK=1 ;;
    *) echo "unknown option: $1" >&2; exit 2 ;;
  esac
  shift
done
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
DIR="$ROOT/.toy-sim/llm"
MODEL_FILE=gemma-3-4b-it-Q4_K_M.gguf
MODEL_URL="https://huggingface.co/ggml-org/gemma-3-4b-it-GGUF/resolve/main/$MODEL_FILE"
OLLAMA_BASE=gemma3:4b
ALIAS=smart-toy   # must match kLocalModelAlias in toy/brain/include/toy/brain/llm.hpp

if [ "$ENGINE" = auto ]; then
  if command -v ollama >/dev/null; then ENGINE=ollama; else ENGINE=llamacpp; fi
fi

if [ "$ENGINE" = ollama ]; then
  command -v ollama >/dev/null || { echo "Ollama is not installed (https://ollama.com/download), or use --engine llamacpp" >&2; exit 1; }
  if ollama list | grep -Eq "^$ALIAS(:latest)?[[:space:]]"; then
    echo "  ok       Ollama model $ALIAS"; exit 0
  fi
  [ "$CHECK" = 1 ] && { echo "  MISSING  Ollama model $ALIAS (get-llm.sh)"; exit 1; }
  echo "Pulling $OLLAMA_BASE into Ollama (about 3.3 GB)..."
  ollama pull "$OLLAMA_BASE"
  MF="$(mktemp)"
  printf 'FROM %s\nPARAMETER num_ctx 8192\nPARAMETER temperature 0.4\n' "$OLLAMA_BASE" > "$MF"
  ollama create "$ALIAS" -f "$MF"
  rm -f "$MF"
  echo "Ollama has $ALIAS; toy-sim finds it on :11434 while Ollama runs."
  exit 0
fi

SERVER=""
if command -v llama-server >/dev/null; then SERVER="$(command -v llama-server)"
elif [ -x "$DIR/bin/llama-server" ]; then SERVER="$DIR/bin/llama-server"; fi
if [ "$CHECK" = 1 ]; then
  rc=0
  if [ -n "$SERVER" ]; then echo "  ok       llama.cpp server ($SERVER)"; else echo "  MISSING  llama.cpp server (get-llm.sh)"; rc=1; fi
  if [ -e "$DIR/models/$MODEL_FILE" ]; then echo "  ok       Gemma 3 4B (local LLM)"; else echo "  MISSING  Gemma 3 4B (get-llm.sh)"; rc=1; fi
  exit $rc
fi
mkdir -p "$DIR/bin" "$DIR/models"

if [ -z "$SERVER" ]; then
  case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) PAT='bin-macos-arm64' ;;
    Darwin-x86_64) PAT='bin-macos-x64' ;;
    Linux-x86_64) PAT='bin-ubuntu-x64' ;;
    *) echo "No llama.cpp build for $(uname -sm); install llama.cpp yourself or use Ollama." >&2; exit 1 ;;
  esac
  # Not releases/latest: llama.cpp marks its b#### builds as pre-releases, so
  # "latest" has no builds (v1.2.0 in December 2026). The list is
  # newest first, so the first matching download is the newest build.
  API="https://api.github.com/repos/ggml-org/llama.cpp/releases?per_page=20"
  [ -n "$TAG" ] && API="https://api.github.com/repos/ggml-org/llama.cpp/releases/tags/$TAG"
  # GitHub answers 403 after 60 anonymous questions an hour from one address,
  # which shared machines (CI) reach; a token, if there is one, lifts that.
  TOKEN="${GH_TOKEN:-${GITHUB_TOKEN:-}}"
  URL="$({ [ -z "$TOKEN" ] || printf 'header = "Authorization: Bearer %s"\n' "$TOKEN"; } | curl -fsSL -K - "$API" | grep -o '"browser_download_url": *"[^"]*'"$PAT"'\.\(zip\|tar\.gz\)"' | head -1 | sed 's/.*"\(https[^"]*\)"/\1/')"
  [ -n "$URL" ] || { echo "No $PAT build in that llama.cpp release; install llama.cpp yourself (brew install llama.cpp)." >&2; exit 1; }
  echo "Downloading $(basename "$URL")..."
  TMP="$(mktemp -d)"
  curl -fL --retry 3 -o "$TMP/pkg" "$URL"
  case "$URL" in
    *.zip) unzip -q "$TMP/pkg" -d "$TMP/x" ;;
    *) mkdir -p "$TMP/x" && tar -xzf "$TMP/pkg" -C "$TMP/x" ;;
  esac
  FOUND="$(find "$TMP/x" -type f -name llama-server | head -1)"
  [ -n "$FOUND" ] || { echo "llama-server is not in $(basename "$URL")" >&2; exit 1; }
  cp -R "$(dirname "$FOUND")"/. "$DIR/bin/"
  chmod +x "$DIR/bin/llama-server"
  rm -rf "$TMP"
fi

[ "$MODEL" = 1 ] || { echo "llama.cpp is ready in $DIR."; exit 0; }
if [ ! -e "$DIR/models/$MODEL_FILE" ]; then
  echo "Downloading Gemma 3 4B ($MODEL_FILE, about 2.5 GB)..."
  curl -fL --retry 3 -C - -o "$DIR/models/$MODEL_FILE.part" "$MODEL_URL"
  mv "$DIR/models/$MODEL_FILE.part" "$DIR/models/$MODEL_FILE"
fi
echo "The local model is ready in $DIR; run-sim.sh starts it (or toy/tools/start-llm.sh)."
