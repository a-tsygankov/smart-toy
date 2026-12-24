import { me } from "./base.ts";

const TOPICS: Record<string, string> = {
  models: `Language models the toy asks to understand the child.

  models list [--online]     what there is; --online asks each provider for its list (free)
  models use [ID]            choose; without an ID a numbered list to pick from
                             default, gemma-3-4b, gemini, gemini/<model>, ollama/<model>, …
  models install [ID]        download one (default gemma-3-4b), or a .gguf by its address
      --gpu cpu|vulkan|cuda  which llama.cpp build (Windows; default: vulkan with an NVIDIA card)
      --dir FOLDER           Neutrino-2: where its Python environment is or should go
  models add NAME ADDRESS    a model server on another computer; --model NAME of one of its models
  models start [ID]          run a local model (default: the chosen one); stops another one first
  models stop | restart | status
  models logs [--lines N] [--follow]
  models update [--gpu …]    newer server programs; the models stay
  models remove ID           delete a downloaded model, or take a server off the list`,
  sim: `The desktop simulator.

  sim build                  compile it, or compile what changed; closes and reopens a running one
  sim start [options]        open it, with the local model it needs
      --foreground           stay with it and show its log
      --no-local             do not start a local model
      any toy-sim option     --voice piper-denis --pitch 5 --lang en --forget …
  sim stop | restart         memory and marks are saved first
  sim status
  sim logs [--lines N] [--follow]
  sim options                every toy-sim option`,
  web: `The hosted simulator, run on this computer: for trying a change before it is merged.

  web build                  the toy for the browser: with Emscripten, else GitHub's build of main
  web start | stop | restart | status
  web logs [--lines N] [--follow]`,
  test: `Tests.

  test                       all tests of the code; test toy, web, ui or cli runs some
  test list                  the sets and the conversations
  test talk [SET|ID …]       play written conversations to models (default: the set quick)
      --model A,B            which models (default: the chosen one); script is no model,
                             toy the usual order
      --repeat N             each one N times, 1 to 10
      --patient              wait up to a minute for an answer
      --off mark|written|ask  a story's answer that it cannot go on from: mark it (usual),
                             take the story's own answer, or ask you
      --every-turn           ask the model even when the rules are sure
      --keep-here            do not send the runs to the online simulator's database
  test results [SET|ID …] [--days N]   what was recorded here, by model (default 7 days)`,
  deploy: `The online simulator. Every merge to main that changes it deploys it.

  deploy status              what is online, what is newer on main, the last run
  deploy start [--yes]       deploy main again now
  deploy watch               follow the last run
  deploy setup               accounts, keys and passcode, once (Windows)`,
};

export function help(topic: string): string {
  const name = topic === "model" ? "models" : topic;
  if (Object.hasOwn(TOPICS, name)) return TOPICS[name] ?? "";
  return `smart-toy: the models, the simulators, the tests and the deployment.

  install                    everything for the desktop simulator, about 4 GB
      --no-model --no-speech --no-build --gpu cpu|vulkan|cuda
  update [--models]          newest code, rebuilt; --models: also model programs and voices
  start | stop | restart     the desktop simulator with its local model
  status                     what runs, which model is chosen, which version
  doctor                     which programs are missing

  models …                   list, choose, install, run language models
  sim …                      the desktop simulator
  web …                      the browser simulator on this computer
  test …                     tests of the code, conversations with models
  deploy …                   the online simulator
  speech [status]            download (or check) recognition, voices and singing
  perf [--days N]            speed, memory and answer times

  ${me("help models")}, sim, web, test or deploy says more. Guide: docs/commands.md`;
}
