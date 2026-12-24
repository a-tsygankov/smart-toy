# Bubo — purple cyclops simulator character

## Implementation
Bubo is a procedural six-bone mesh in `web/public/bubo-fur.js`. It uses the shared WebGL2 shell renderer, Trumbo's adaptive quality controller, a character-specific purple root/tip palette, 48 long wavy fur layers at full quality, face-region grooming masks, an ivory horn pair, articulated arms and feet, and a single animated eye. Since UI 0.18.0 the iris, pupil, glints, lids, brow, lips, tongue and mouth are rebuilt every frame by `features(mesh, view)`: they are the end of the mesh, from `mesh.start` on, and only that part is uploaded again. `LOOK` holds the numbers of a face and `FACES` one set for each mood; `pose` blends them with the activity, a behaviour bit or a movement. No new model or network dependencies. Both browser interfaces expose Bubo and Pip under Looks / Character. The local browser renders Bubo itself from the existing toy state, while native toy-sim continues running the brain and sends its existing frame stream. This does not add Bubo to the native SDL rasterizer or firmware.

## Motion contract
All 12 preview modes and 9 movement modes remain numerically compatible. Bubo-specific names replace the elephant movements in the settings. Live mode/mood, bit/bitPhase, mouthOpen, mouthWide, hearLevel, awaiting and songBeat drive the pose, read by `ToyCharacters.moment`. A mood shows while he speaks. Behavioral bits: giggle, yawn, look_around, wiggle, sigh, startle, dizzy, double_blink. Motion blending is browser-local. Reduced motion is respected in the procedural pose; GPU failure and processor selection show a 2D animated illustration, not a CPU-rendered 3D mesh.

## Verification
- CI command: `cd web && npm test` (not executed in the chat environment).
- The four Bubo tests were executed against the committed JavaScript in an isolated JS runtime with equivalent assertions: all passed (including 1,080 preview/movement/time/reduced-motion combinations).
- Hosted and local JS syntax checked with imports stripped and async function parsing: passed.
- Native C++/WASM compilation, actual WebGL screenshots, GPU profiling and Safari/phone tests: unverified.
- Network access from local container to GitHub was unavailable.

- UI 0.18.0 (December 24, 2026): `node --test` passes, and all moods and movements were looked at as real WebGL2 pictures in Chromium with software graphics. Speed on a graphics chip, phones and Safari: still unverified.

## Visual acceptance
At 0°, 18°, 90° and 180° rotation, inspect the actual WebGL image, not an illustration. Compare with the owner-provided purple cyclops reference: rounded full body, thick natural wavy fur, no bald seams at arms, one clearly visible glossy eye, smooth curved smile, ivory horns, short feet. Check long fur does not obscure the eye or smile. Record idle, speaking, sleepy, jumping, wave, and peekaboo video; verify foot contact, actual eye closure, no limb/body clipping, and fur lag. Test 720 and 1080 settings, context loss, reduced motion, switching between Trumbo and Bubo, persistence, and touch. Check desktop and hosted browser separately. Target 30 FPS with adaptive fallback; report measured FPS rather than claiming performance.

## Release
UI 0.18.0: living face, brow, paws (PR of December 24, 2026).

UI 0.12.0 -> 0.13.0. No database migrations. Not deployed or merged. Existing update flow retained. The local simulator browser selection is independent of the native renderer's character index.
