#!/usr/bin/env python3
"""Send the brain's real turns (turns.jsonl from brain_turns dump) to a local OpenAI-compatible server (llama-server)
the way the toy's LlmChain does (system + user, temperature 0.4, max_tokens 600, JSON mode), one after another so the
server can reuse the cached system prompt. Writes replies.jsonl for `brain_turns check` and prints the server's own
prompt / generation timings per turn.
  llm_turns.py TURNS.jsonl REPLIES.jsonl [URL]"""
import json
import sys
import time
import urllib.request

turns_path, out_path = sys.argv[1], sys.argv[2]
url = sys.argv[3] if len(sys.argv) > 3 else "http://127.0.0.1:8080/v1/chat/completions"
with open(turns_path, encoding="utf-8") as f, open(out_path, "w", encoding="utf-8") as out:
    for line in f:
        t = json.loads(line)
        body = {
            "messages": [{"role": "system", "content": t["system"]}, {"role": "user", "content": t["user"]}],
            "temperature": 0.4, "max_tokens": 600, "response_format": {"type": "json_object"},
            "chat_template_kwargs": {"enable_thinking": False},  # Qwen3.5: no thinking tokens
        }
        req = urllib.request.Request(url, json.dumps(body).encode(), {"Content-Type": "application/json"})
        t0 = time.monotonic()
        with urllib.request.urlopen(req, timeout=900) as r:
            res = json.load(r)
        ms = int((time.monotonic() - t0) * 1000)
        text = res["choices"][0]["message"].get("content") or ""
        tm = res.get("timings", {})
        print(f"LLM | {t['name']:<16} | {ms} ms | prompt {tm.get('prompt_n', '?')} tok in {tm.get('prompt_ms', 0):.0f} ms"
              f" ({tm.get('prompt_per_second', 0):.1f}/s), cached {tm.get('cache_n', '?')} | gen {tm.get('predicted_n', '?')}"
              f" tok in {tm.get('predicted_ms', 0):.0f} ms ({tm.get('predicted_per_second', 0):.1f}/s)", flush=True)
        out.write(json.dumps({"name": t["name"], "text": text, "ms": ms}, ensure_ascii=False) + "\n")
        out.flush()
