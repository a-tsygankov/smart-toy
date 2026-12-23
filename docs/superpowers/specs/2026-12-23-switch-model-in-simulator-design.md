# Simulators: switch to your own model server from the window

Date: 2026-12-23. Status: approved in conversation. Follows [the hosted simulator's own-server design](2026-12-22-own-llm-server-design.md).

## Intent

Swap the desktop toy between its default models and any OpenAI-compatible
server without restarting `toy-sim` with other flags.

## What it does

- The LLM indicator's popup gets **Change model** beside **Check now**, in both
  simulators. Settings gets a **Language model** group on the desktop too.
- Both open the same panel: default models or my own server, with address,
  optional model, optional key, and **Test**.
- Under the default models the panel lists them in the order they are tried, with
  each one's state. On the desktop, when there is more than one, a model that is
  ready can be picked to be asked first; the others stay behind it. Opening the panel
  asks for their model lists. While an own server is in use, the hosted page knows
  only their names.
- On the desktop the change applies to the next turn, without a restart. The
  hosted page still reloads.
- With their own server chosen, only that server is asked; if it fails the toy
  follows its script.
- The desktop choice is saved in `<storage>/llm.json`, readable by its owner only.
  The page is told that a key exists, never the key. A saved key is used only
  with the address it was saved for.
- `--llm-local` and `--llm-order` win over the saved choice for that run.
  `--llm off` leaves the switch out. Headless runs ignore the saved choice.

## Approaches

1. **Reuse the panel; `toy-sim` swaps model chains while running (picked).**
2. Restart `toy-sim` on each change: simpler, but the conversation is lost.
3. The page calls the server: the desktop brain runs in `toy-sim`, not the page.

## How

- `sim_models.*`: the choice, its file, and `ModelSwitch`, which owns the chains.
  A replaced chain lives until exit, because a turn may still be waiting on it.
- The chain knows only the stand-in `http://my-server`; a client wrapper puts in
  the address and key. So neither can reach a mark sent to the reviewers.
- Page messages `llm-test`, `llm-use`, `llm-tested` and `llm-used`; `info.llmChoice`.
- `sim-ui`: an indicator may have more buttons (`actions`).

## Limits

A local `llama-server` started by `run-sim` stays loaded while another server is used.
