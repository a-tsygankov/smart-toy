# Fur lab

Prototypes for [fur research](../../docs/research/fur.md). Not part of the toy or the simulator.

| Folder | What |
| --- | --- |
| `page/` | The interactive page: layered fur in WebGL2 (`web/public/fur.js`, shared with the simulator), Trumbo and Puff (`characters.js`), controls (`lab.js`). Open `page/index.html` in a browser; no server or build needed, but keep the repository's folders together |
| `tools/export-trumbo.sh` | Regenerates `page/trumbo.js` (mesh, coat lengths, motion clips) from `toy/backends/shared`. Needs a C++17 compiler |
| `device/` | The painted coat for a round screen (`fur_panel.hpp`) under the simulator's plush face. `./build.sh OUT && OUT/fur-face OUT` writes stills and prints timings; add `film` for the frames of a film |
| `simulator/thicker-hair.patch` | Thicker hairs for the simulator's 3D view: `git apply bench/fur-lab/simulator/thicker-hair.patch` |

The export and the device build patch temporary copies of `companion3d.hpp` and `plush_face.cpp`; they stop with a message if those files have changed too much.
