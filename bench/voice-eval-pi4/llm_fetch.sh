#!/usr/bin/env bash
# Download the local-LLM candidates and engine sources on the Mac (then rsync to the Pi). Into alt/llm/ (git-ignored).
#   GGUF for llama.cpp; MNN's own exports (taobao-mnn) of the same Qwen models for MNN.
set -euo pipefail
cd "$(dirname "$0")"; mkdir -p alt/llm; cd alt/llm
hf() {  # hf REPO LOCALPATH: fetch REPO's file named basename(LOCALPATH); a missing optional file is skipped
  [ -s "$2" ] && return 0
  if curl -fsSL --retry 3 -o "$2.part" "https://huggingface.co/$1/resolve/main/$(basename "$2")"; then mv -f "$2.part" "$2"
  else rm -f "$2.part"; fi
}
for f in Qwen3.5-0.8B-Q4_K_M.gguf Qwen3.5-0.8B-Q4_0.gguf Qwen3.5-0.8B-Q8_0.gguf; do hf unsloth/Qwen3.5-0.8B-GGUF "$f"; done
for f in Qwen3.5-2B-Q4_K_M.gguf Qwen3.5-2B-Q4_0.gguf; do hf unsloth/Qwen3.5-2B-GGUF "$f"; done
for f in qwen2.5-1.5b-instruct-q4_k_m.gguf qwen2.5-1.5b-instruct-q4_0.gguf; do hf Qwen/Qwen2.5-1.5B-Instruct-GGUF "$f"; done
for f in Vikhr-Qwen-2.5-1.5b-Instruct-Q4_K_M.gguf Vikhr-Qwen-2.5-1.5b-Instruct-Q4_0.gguf; do hf Vikhrmodels/Vikhr-Qwen-2.5-1.5B-Instruct-GGUF "$f"; done
hf ggml-org/gemma-3-1b-it-GGUF gemma-3-1b-it-Q4_K_M.gguf
for r in Qwen3.5-0.8B-MNN Qwen3.5-2B-MNN Qwen2.5-1.5B-Instruct-MNN; do
  mkdir -p "mnn/$r"
  for f in config.json llm_config.json llm.mnn llm.mnn.weight tokenizer.txt tokenizer.mtok export_args.json; do
    hf "taobao-mnn/$r" "mnn/$r/$f"
  done
done
ls -la . mnn/*
