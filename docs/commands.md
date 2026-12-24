# smart-toy: one command for models, simulators, tests and deployment

`smart-toy` installs, updates, starts, stops and checks everything this project runs on a computer, and shows and starts the deployment of the online simulator. It works on Windows, macOS and Linux.

| System | Type, in the repository's folder |
|---|---|
| Windows (PowerShell or cmd) | `.\smart-toy status` |
| macOS, Linux | `./smart-toy.sh status` |

Below it is written as `smart-toy`. It needs [Node.js](https://nodejs.org) 22.19 or newer and nothing else to begin with; `smart-toy doctor` lists what other programs are missing and how to install them. `smart-toy help`, and `smart-toy help models` (or `sim`, `web`, `test`, `deploy`), show the same commands in the terminal.

## The commands you need most

| To | Command |
|---|---|
| Open the toy | `smart-toy start` |
| See what runs, and which model the toy asks | `smart-toy status` |
| Choose the model from a list | `smart-toy models use` |
| Get the newest version | `smart-toy update` |
| Try a model on written conversations | `smart-toy test talk quick --model gemini,gemma-3-4b` |
| See what is online | `smart-toy deploy status` |
| Close everything | `smart-toy stop` |

## Scenarios

### 1. A new computer

```
git clone https://github.com/a-tsygankov/smart-toy
cd smart-toy
smart-toy doctor       # install what it calls MISSING, then again
smart-toy install      # builds the simulator, downloads about 4 GB
smart-toy start
```

`install` skips what is there already, so after a break run it again. `--no-model` leaves the local language model out (2.5 GB), `--no-speech` recognition, voices and singing, `--no-build` the simulator.

For online models, put their keys in `cloud-secrets.local.env` ([where keys go](simulators-and-models.md#where-the-keys-come-from)). `smart-toy` never opens that file; the simulator does.

### 2. An ordinary day

```
smart-toy start                       # the simulator with the local model it needs
smart-toy start --lang en --pitch 5   # any option of toy-sim can be added
smart-toy sim logs --follow           # what it says while it runs (Ctrl+C ends the watching only)
smart-toy stop                        # saves memory and marks, then closes everything
```

`start` returns at once, and the simulator goes on in the background. `smart-toy sim start --foreground` stays with it instead. Closing the simulator's window still ends it; the local model then runs on until `smart-toy stop`.

### 3. Choose the model the toy asks

```
smart-toy models list             # installed ones, others to install, your servers, online providers
smart-toy models list --online    # also asks each provider which models your keys give you (free)
smart-toy models use              # the same list with numbers: type one
smart-toy models use gemini       # Gemini's best free model first, then the others
smart-toy models use gemini/gemini-2.5-flash    # exactly this one first (a name from list --online)
smart-toy models use qwen3-8b     # a local model, and only that
smart-toy models use default      # the usual order again
```

- **The same choice as in the simulator's page** (LLM light → "Change model"). Changing it in either place changes it in both. An open simulator takes it from its next turn on.
- **An online model is asked first**, and the others stay behind it. The local model stays the last backup.
- **A local model or a server of yours is asked alone.** Nothing the child says then goes to an online model. If it fails, the toy goes on with its built-in rules.
- This is about the desktop simulator. The online one has its own choice, in its settings.

### 4. Install another local model

```
smart-toy models install qwen3-8b
smart-toy models use qwen3-8b
```

| Model | Download | For |
|---|---|---|
| `gemma-3-4b` | 2.5 GB | Any computer with 8 GB of memory. The usual backup |
| `qwen3-4b` | 2.5 GB | The same. Not tried with the toy yet |
| `qwen3-8b` | 5.0 GB | A graphics card with 8 GB. Not tried yet |
| `gemma-3-12b` | 7.3 GB | A graphics card with 12 GB, or a Mac with 16 GB. Not tried yet |
| `neutrino-2` | 4.8 GB, and PyTorch | An NVIDIA card with 8 GB, or an Apple silicon Mac. Runs in its own program, `fermion` |

- **Any other model in one `.gguf` file:** `smart-toy models install https://huggingface.co/…/model.gguf`. Its name is then the file's name.
- **Ollama:** `smart-toy models use ollama/qwen3:4b`, for a model Ollama has. `models install ollama/qwen3:4b` downloads it.
- **Neutrino-2 already installed elsewhere:** `smart-toy models install neutrino-2 --dir C:\Workspaces\neutrino-2` only notes the place. A `neutrino-2` folder beside the repository is found by itself.
- **Neutrino-2 on a Windows card with 8 GB** starts through `cli/neutrino-8gb.py`, because its own program refuses: Windows reports less free memory than there is. This fits one version of `fermion`, noted in `cli/models.json`, so `models update` installs that one and not the newest. Nothing else fits on the card beside it: close other programs that use it.
- `--gpu vulkan`, `cuda` or `cpu` picks the build of llama.cpp on Windows. Without it, a computer with an NVIDIA card gets `vulkan`.
- `smart-toy models remove qwen3-8b` deletes the file. To offer a new model to everyone, add it to `cli/models.json`.

### 5. A model on another computer

```
smart-toy models add mac http://192.168.1.20:8080 --model qwen3.5-35b-a3b
smart-toy models use mac
```

Any server with the OpenAI-style API works (llama.cpp, LM Studio, Ollama, vLLM), if it listens on the network. Leave `--model` out to take what it has loaded. If the server wants a key, choose it in the simulator's page, which can keep one.

### 6. Start and stop models by themselves

```
smart-toy models start            # the chosen local one, or the backup
smart-toy models start qwen3-4b   # this one, without choosing it for the toy
smart-toy models status           # what answers, also when something else started it
smart-toy models logs
smart-toy models stop
```

Only one local model runs at a time, because two do not fit on a laptop's graphics card: starting one stops the other. `stop` ends only what `smart-toy` started. `status` names the rest.

### 7. Compare models on test conversations

```
smart-toy test list                                        # sets and single conversations
smart-toy test talk                                        # the set "quick" with the chosen model
smart-toy test talk safety memory --model gemini,qwen3-8b --repeat 3
smart-toy test talk all --model neutrino-2 --patient       # wait up to a minute for each answer
smart-toy test talk stories --model gemini --off written   # days in minutes; the story's answer replaces a miss
smart-toy test results --days 30                           # everything recorded here, by model
```

| Set | Conversations |
|---|---|
| `quick` | 3, for a first look |
| `everyday`, `corner`, `safety` | The groups of the Conversations page |
| `memory`, `english` | 3 each |
| `stories` | A week (43 lines) and a winter (9 lines) with one child, fast-forwarded |
| `all` | Every one |

- It ends with a table: how many expectations were met, how many answers were usable, and the typical time of an answer. Line by line: the simulator's **Conversations** page.
- `--off` says what happens when an answer leaves a story, such as a cat's name that was not caught. `mark` notes it and goes on, `written` puts in the story's answer, `ask` stops and lets you choose. The miss counts in every case.
- `script` is the toy without a model, and `toy` the usual order of providers. Both work as a `--model`.
- Local models take turns: each is started for its part, and afterwards the one that ran before is started again.
- With `cloud-secrets.local.env` in place the runs also go to the online simulator's database, conversation included, as from the page. `--keep-here` prevents that.
- **Online models have a daily limit,** and each line of a conversation can cost a request. `test list` shows how many lines there are.
- New sets go in `cli/test-sets.json`, new conversations in `web/public/scenarios.json`.

### 8. After changing the code

```
smart-toy sim build        # compiles what changed; closes the simulator and opens it again
smart-toy test             # all tests of the code
smart-toy test toy         # only the C++ ones; also web, ui, cli
smart-toy web start        # the online simulator, on this computer, with a database of its own
smart-toy web stop
```

`web start` shows the page as it is in your folder. The toy inside it is compiled only if Emscripten is installed. Otherwise it is GitHub's last build of `main`, so changes in `toy/` do not show there. `smart-toy web build` renews it.

### 9. Get the newest version

```
smart-toy update            # newest code; rebuilds the simulator if it changed, reopens it if it was open
smart-toy update --models   # also the newest llama.cpp, and missing voices
```

It stops before doing anything if you have changes of your own in the repository. The models themselves never change by themselves. If a newer llama.cpp cannot be installed, the old one is put back.

### 10. Update the online simulator

Merging a pull request into `main` deploys it by itself when it changes `toy/`, `web/` or `sim-ui/`; it takes about five minutes.

```
smart-toy deploy status   # what is online, what is newer on main, the last run
smart-toy deploy watch    # follow the last run to its end
smart-toy deploy start    # deploy main again; asks first (--yes: does not ask)
smart-toy deploy setup    # accounts, keys and passcode, once (Windows; see web/README.md)
```

`deploy start` helps after a failed run, or after changing a key with `deploy setup`. It always deploys `main`, never your folder. These commands use GitHub's program `gh`; sign in once with `gh auth login`.

### 11. How fast was it?

`smart-toy perf --days 7` prints processor load, memory, answer times and model requests from the simulator's log.

## When something is wrong

| You see | Do |
|---|---|
| Anything unclear | `smart-toy status`, then `smart-toy doctor` |
| "Another model server … not started by this command" | Something else uses the port: an older `run-sim`, LM Studio, a window of yours. Close it |
| "… stopped while starting" | The last lines of its log follow. Often the model does not fit in the graphics card's memory: choose a smaller one |
| The toy does not use the model you chose | `smart-toy models status` shows whether it answers; the LLM light in the page shows why not |
| "A simulator is still open" when building on Windows | Close its window. Windows cannot replace a running program |
| "It did not close by itself" | An older build does not know how to; it is ended instead. After `sim build` this is gone |
| "There is no key for …" | [Where keys go](simulators-and-models.md#where-the-keys-come-from) |

## What it does, and where

| What | Where |
|---|---|
| Code, in TypeScript that Node.js runs directly; no installation | `cli/src/`; `smart-toy.cmd` and `smart-toy.sh` start it |
| Local models it can install, with checksums | `cli/models.json` |
| Which model is chosen | `.toy-sim/llm.json`, the simulator's own file |
| Servers you added, what was started | `.toy-sim/cli/` |
| Logs of the model, the simulator and the browser simulator | `.toy-sim/logs/` |

- **Ports, on this computer only:** simulator 8770, browser simulator 8787, llama.cpp 8080, Neutrino-2 8000, Ollama 11434.
- **Keys:** it never reads or prints the `*.local.*` files. Which online models there are is asked by `toy-sim --list-models`.
- **The scripts in `toy/tools/` still work** (`run-sim`, `get-models`, `get-llm`, `start-llm`). `smart-toy` uses the download scripts among them. Do not mix `run-sim` with it: `smart-toy stop` closes that simulator, but not the model `run-sim` started.
- **Tested** by GitHub on Windows and Linux in every pull request that changes it, and on macOS too once it is on `main` (`.github/workflows/cli.yml`), with the real simulator, llama.cpp and a tiny model.
