# The toy's face: rendering options

December 14, 2026. Written with the plush face in `toy/core` (PR on branch `claude/project-thread-ah2n0k`).

## What the face has to do

- Show a friendly character on a small screen: today a 240×240 round GC9A01 (XIAO ESP32S3 plan), maybe a Pi-class board later ([ADR 0001](../adr/0001-hardware-abstraction-layer.md)).
- Follow speech: the mouth opens with loudness, goes wide or round with the sound, and shows the teeth on hissing sounds.
- Show a feeling picked by the brain: `neutral`, `happy`, `excited`, `sad`, `surprised`, `curious`, `sleepy` or `caring`. Also the core's own states: listening, thinking, mic muted, too hot, dimmed.
- Run in the core, so the same code works offline on the ESP32 and in the simulator. Squeeze-to-eyes latency must stay instant.

## Options looked at

| Option | What it is | Fits the ESP32? | Fits a Pi? | Art pipeline | Verdict |
|---|---|---|---|---|---|
| **Own analytic renderer** (chosen) | C++17 in `toy/core/src/plush_face.cpp`. Each pixel is shaded from a few ellipses, capsules, lid and lip curves, with anti-aliasing, ball lighting and dithering to RGB565 | Yes. One pass, no frame-sized scratch buffer, no heap per frame, float only | Yes (CPU) | Parameters in code (`moodShape`) | Fastest to iterate, portable, and mood/speech are continuous parameters rather than baked clips |
| **LVGL 9 + ThorVG** (SVG, Lottie) | The ESP-IDF GUI stack. ThorVG is built in and rasterises vectors in software | Yes, with PSRAM. Lottie needs an ARGB8888 buffer (230 KB at 240×240). Reported 7–9 fps rising to 30 fps after tuning on a XIAO ESP32-S3 for SVG animation; no published Lottie frame rates | Yes | After Effects/LottieFiles: designers can author clips | Best route if a designer draws the character. Blending visemes and moods means many clips or markers, though, and Lottie parsing is heavy on an MCU |
| **Rive** | State-machine vector animation, MIT C++ runtime | No official MCU renderer: built-in backends are Metal, Vulkan, D3D and OpenGL. A port would need a custom `Renderer` | Yes, over OpenGL ES | Rive editor; its state machines map well to mood × viseme | Strong for a Pi face later; not for the ESP32 now |
| **raylib / sokol / bgfx** (real 3D) | Small GPU libraries over OpenGL (ES) | No GPU | Yes (Pi 4/5 OpenGL ES 3) | Meshes (glTF) and shaders | A real 3D head is possible on a Pi. It is a second renderer to maintain and needs a modelled character; the screen is 240 px, where shaded 2D reads the same |
| Mesh software rasteriser | A tiny triangle renderer on the CPU | Low triangle counts only | Yes | Meshes | More work than the analytic face for a similar look at this size |

Sources: [Seeed round-display animation workshop](https://wiki.seeedstudio.com/round_display_animation_workshop/), [Espressif ThorVG Lottie example](https://components.espressif.com/components/espressif/thorvg/examples/thorvg_lottie), [esp_lv_lottie_player](https://components.espressif.com/components/espressif/esp_lv_lottie_player?language=en), [ESP32 forum on Lottie cost](https://esp32.com/viewtopic.php?p=153948), [Rive C++ runtime](https://rive.app/docs/runtimes/cpp/overview).

## What was built

- **`FaceRenderer`** (`toy/core/eyes_renderer.hpp`): the seam between the core's face logic and the art. `EyesRenderer` is the first flat face ("classic"). `PlushFaceRenderer` is the new default. A Pi backend could add a Rive or OpenGL face behind the same interface without touching the core.
- **Plush face.** The whole panel is a furry ball lit from the upper left, with a fine grain. It has big glossy eyes with lids, lashes, an iris glow and catchlights (stars when excited), brows, a muzzle, a button nose, cheeks that blush and a mouth with lips, tongue and teeth. The favourite colour tints the fur (a pastel). The colour scene shows the exact colour, unshaded.
- **Moods.** `FaceShape` holds about 18 parameters (lids, lid tilt, brows, smile, pupil, tilt, sparkle, hop and so on). Each mood is one shape (`moodShape`), and the core's expression adjusts it. The face eases towards the target in about 0.1 s, so expressions blend. Blinks and the mouth bypass the easing.
- **Speech.** The core measures the voice it plays: peak loudness opens the mouth; the zero-crossing rate makes it wide ("и") or round ("о"); a high rate with little loudness ("с", "ш") shows the teeth.
- **The brain's mood.** `BrainReply.mood` (part of the P01 reply). The LLM returns `"mood"` with its reaction. Without one, `brain::guessMood` picks it: a concern always gets `caring`, a right game answer `excited`, "ого"/"wow" `surprised`, a question `curious`, "!" `happy`. The mood shows while the line is said, stays 3.5 s, then fades.
- **Simulator.** `--face plush|classic` and G switch the art; F7 steps through the moods. `--face-gallery FILE` writes a sheet of every mood, state and mouth shape at the chosen panel size, and prints the time per frame.

## Pictures

Every mood, state and mouth shape on the GC9A01 (`toy-sim --face-gallery`), with the classic face last for comparison:

![Face gallery, 240×240 round](face/gallery-gc9a01.png)

The same on a 240×320 ST7789: [gallery-st7789.png](face/gallery-st7789.png).

A scripted Russian introduction on the owner's PC. The toy greets, hears the name and the age, turns blue for the colour, and celebrates with stars in its eyes:

![Introduction run](face/intro-run.png)

The simulator window while the toy says hello:

![Simulator window](face/simulator-window.png)

## Cost

On the owner's PC (Release build), one plush frame at 240×240 takes 1.1 ms, and 4.0 ms at 466×466.

The ESP32-S3 has not been measured. As a rough guess, an S3 at 240 MHz is 30–60 times slower on this float-heavy loop, so 30–65 ms a frame, or 15–30 fps. If it is too slow, these fixes come first:

1. The fur and its lighting do not change between frames: cache them once (115 KB in PSRAM), or redraw only the face's bounding box.
2. Replace `sqrt`/`exp`/`pow` in the iris and lid shadow with small tables.
3. Draw at 15 fps when nothing moves.

## Open questions

- Measure the plush face on the XIAO ESP32S3 + GC9A01 (P04).
- The owner's and children's taste: fur colour, how big the eyes are, whether the nose stays.
- Whether a designer-made Rive or Lottie character is wanted for a Pi face later.
