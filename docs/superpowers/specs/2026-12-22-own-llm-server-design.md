# Hosted simulator: use a model server on your own network

Date: 2026-12-22. Status: approved in conversation (Chrome/Edge, plain http server).

## Intent

A reviewer wants to try the toy with models they run themselves (Ollama,
LM Studio, llama.cpp, vLLM: anything with the OpenAI-style
`/v1/chat/completions` and `/v1/models`), without the shared cloud quotas.

## Goals

- A **Language model** sheet, opened from Settings: **Online models** (default) or **My own server**,
  with address, optional model name and optional API key.
- **Test** lists the server's models, raises Chrome's local-network prompt, and
  says what to check when it fails.
- With their own server chosen, only that server is asked. When it fails the toy
  follows its built-in script; it never falls back to the cloud silently.
- Address and key stay in this browser. The key goes only to that server, and
  neither goes into a reviewer's comment.

## Non-goals and limits

- No tunnel or relay; the Cloudflare Worker cannot reach a home network.
- Plain http from the https page works in Chrome 142+ and Edge. Other browsers
  are not a target.
- The server must allow the page's origin (CORS; `OLLAMA_ORIGINS` for Ollama).
- Speech recognition stays the browser's. Marks still save recent LLM exchanges.
- Saving reloads the page: memory is kept, the conversation on screen is not.

## Approaches

1. **The page calls the server (picked).** The brain's thread hands the request
   to the page, which uses `fetch` with `targetAddressSpace`. That is Chrome's
   documented path and can raise the prompt.
2. The brain's thread calls it with its own synchronous XHR. Less code, but
   Chrome documents neither the prompt nor the mixed-content rule for this case.
3. A tunnel to Cloudflare. Any browser, but exposes the server to the internet.

## How

- `web/public/own-llm.js`: address parsing, saved choice, request, test. No DOM.
- `web/public/own-llm-panel.js`: the sheet.
- `web_main.cpp`: provider list `own` makes one local provider, "my server", at
  the placeholder `http://my-server`. Requests to it are proxied to the page,
  which knows the real address and key, so neither can appear in LLM records.
- The first check warms the model up (`LlmChain::prepare`); an answer may take 15 s (the toy gives up at 20).
- UI 0.6.0. Worker, database, native simulator and firmware unchanged.
