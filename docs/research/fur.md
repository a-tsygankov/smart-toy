# Fur for furry characters

December 22, 2026. Andrey: "Research new ways to show fur and furry characters." Working prototypes are in [`bench/fur-lab`](../../bench/fur-lab/README.md); the interactive page is [Fur lab](https://claude.ai/artifact/3jSBejg6eRz1tD3P2GRZHK) (private to Andrey). Since then both simulators draw Trumbo with the layered fur of section 1; the other two are still prototypes.

![Trumbo in the hosted simulator: speaking in short fur, excited and surprised in long fur, sad plush, singing velvet, long fur being stroked](fur/simulator.jpg)

## Recommendation

One look, three ways to draw it, chosen by what the screen has:

| Where | Use | State |
| --- | --- | --- |
| Browser, PC, phone, Pi 4/5: a graphics chip | **Layered fur** (shell texturing) with locks, trailing and combing | In the hosted and the desktop simulator; frame rate on real devices not measured |
| The simulator's 3D view as it is, on the CPU | **Thicker tapered hairs in locks** in place of today's thin ones | [Patch](../../bench/fur-lab/simulator/thicker-hair.patch) ready, about the same cost |
| Round screen on an ESP32-S3: no graphics chip | **Painted coat** bent each frame, re-painted where a finger combs it | Prototype in portable C++; not run on the board |

And use the coat for more than looks: it can **show feelings** and **answer a stroke**. That is the new part for a toy.

![Today, better hairs in the same renderer, and layered fur](fur/three-ways.jpg)

## What others do

| Technique | Idea | Cost and fit |
| --- | --- | --- |
| [Shells and fins](https://www.hhoppe.com/fur.pdf) (Lengyel et al. 2001) | 16 or more see-through layers grown out of the skin; upright strips at the outline | Runs on any graphics chip. [Reported](https://history.siggraph.org/wp-content/uploads/2022/10/2015-Poster-34-Jiao_Dynamic-Fur-on-Mobile-using-Textured-Offset-Surfaces.pdf) with 16 layers at 67–98 fps on an iPhone 5 in 2015. **Chosen** |
| [Curls and clumps in the layers](https://web.media.mit.edu/~bandy/fur) | Shift each layer to pull hairs into locks or curls | Nearly free on top of shells. **Chosen** |
| [Learned shells](https://zhuoyang-pan.github.io/mobilefur/) (2023) | Optimise the layers until they look like real hairs | Aimed at phones; no code or timings published |
| Hair cards | Flat strips with a hair picture | Light, but needs an artist per character. Dogs in [Indiana Jones and the Great Circle](https://advances.realtimerendering.com/s2025/content/Strand%20Hair%20in%20IJGC%20-%20Final%20Slides%20(Post-Conference).pdf) still use them |
| Real strands | Every hair is geometry. [Thick strands stand for bundles](https://kuiwuchn.github.io/hairlod/hairlod.pdf) far away (EGSR 2025); [drawn by compute shaders](https://arxiv.org/html/2607.04230v1) 4.4 times faster than mesh shaders (2026) | Milliseconds on an RTX 3090 or 5080. Out of reach for a toy; two ideas borrowed: hairs in random order so that any part of the list is an even coat, and thicker hairs when there are fewer |
| Fur from photos: [NeuralFur](https://neuralfur.is.tue.mpg.de/) (3DV 2026), [FurE](https://arxiv.org/html/2609.35770v1) (2026) | Rebuild an animal's hairs from many calibrated photos | About 2 hours a subject for FurE with 36 views, static animals only. Interesting later for "your own plush on the screen"; the result would still be drawn as shells |

Fur that shows feelings has some evidence behind it. [Hu and Hoffman](https://hrc2.io/assets/pdfs/papers/HuHoffmanHRI19.pdf) (HRI 2019) built a robot skin that raises goosebumps or spikes: goosebumps read as more positive, spikes as more negative, and faster changes as more aroused. People read it best by touch and least well from video, on a flat module without a face, so on our screen the fur should support the face, not replace it.

## 1. Layered fur on a graphics chip

![Coats](fur/coats.jpg)

- The skin is drawn once, then the coat as 10 (velvet) to 44 (long) layers in one instanced call. Each layer keeps only the pixels inside a hair; a hair is a cone, so it thins towards the tip.
- Hairs come from a small repeating 3D texture looked up at the skin's rest position. No texture coordinates are needed, so any mesh can wear a coat, Trumbo's baked one included.
- A coat is a dozen numbers: length, fineness, thickness, locks, curl, how flat it lies, root and tip colour. Five presets: plush, long, curls, cartoon tufts, velvet.
- Hair is dark at the root and bright at the tip, with a rim of light at the outline. This does most of the work of making it look soft.
- The coat trails behind the body: the layers use the bones of a moment ago, more so towards the tips. No physics.
- Length comes from the mesh: short on the trunk and paws, none next to eyes, collar and toes.
- A stroke lays the hair along the finger and presses it down; it stays combed for some seconds.
- When the device is slow the page drops layers first, then pixels.

**Weak points.** The outline shows separate layers when long fur is seen edge-on (fins or more layers fix it). Lamb curls look more like flakes than wool close up. No shadows between body parts beyond the baked light.

## 2. The simulator's 3D view on the CPU

Today's hairs are about a pixel wide and evenly spread, which reads as stubble. The patch draws a quarter fewer, about one and a half times as long and tapered, leaning together in locks, dark at the root. In two runs at 480 px on the cloud machine:

| | Today | Patch |
| --- | --- | --- |
| Long fur, build and draw | 28–30 ms | 31–41 ms |
| Short fur, build and draw | 24–25 ms | 24–28 ms |

`companion3d_tests` passes with the patch. Layered fur was not tried on the CPU: 24 to 44 layers would multiply the pixels to fill.

## 3. The round screen without a graphics chip

![Round screen: untouched above, combed below](fur/round-screen.jpg)

- The coat is painted hair by hair once (0.1–0.2 s here for 466 px), parting at the nose, outer hairs first.
- Every frame bends that picture a few pixels with a coarse grid of pushes: breathing, a tipped head, a shiver, a ring of raised hair. Integer arithmetic, two reads a pixel.
- A finger paints 40 new hairs a move along the stroke, straight into the picture, and the coat's own hairs return over the next seconds. This works for a drag; the board's touch events today report only taps and long presses.

| Screen | Coat, a frame | Face, a frame | Memory |
| --- | --- | --- | --- |
| 466×466 | 1.0–1.2 ms | 5.7–6.4 ms | about 680 KB |
| 240×240 | 0.2–0.3 ms | 1.3–1.7 ms | about 200 KB |

Times are from the cloud machine, so only the ratio means something: the coat adds about a fifth to the face. On the ESP32-S3 the picture lives in PSRAM, which may make it slower than the ratio suggests. **Measure it on the board before deciding.**

**Weak points.** Eyes, brows and mouth are still flat shapes laid on the fur; a few hairs over the eye rims and brows made of hair would join them.

## Feelings in the coat

![Calm, happy, scared, sad, sleepy](fur/moods.jpg)

| Mood | The coat |
| --- | --- |
| Happy | a wave of raised hair runs through it |
| Scared, surprised | stands up, a third longer, and shivers |
| Sad | hangs down, heavy |
| Sleepy | lies flat, a slow faint wave |
| Being stroked | lies along the hand; the eyes half close |

## Next steps, in order

1. Read the frame rate on Andrey's phone and PC: the simulator shows it under the controls.
2. Not chosen for now: the simulator patch.
3. Done, Andrey's choice: both simulators draw Trumbo on the graphics chip (WebGL2 in the browser, OpenGL 3.3 on the PC, the same shaders), with the CPU view as the fallback. It overlaps with his own WebGL pilot (PR 59), which is unchanged.
4. Put the painted coat into `PlushFaceRenderer`, time it on the round board, and pass drags from the touch screen to the core.
5. Moods drive the coat in the simulator already. Let the core know about being stroked, a new input beside tap and long press ([ADR 0007](../adr/0007-character-behaviour.md)).
