# Progress journal

## November 29, 2026 · sourcing and software research

- Reviewed the initial repository, manufacturer and seller listings, upstream board code and license/model cards. Published the [hardware](research/components.md), [body](research/bodies.md) and [software](research/software.md) comparisons.
- Confirmed the upstream Xiaozhi source tree contains the exact Waveshare board. Inspected its codec and display config. Confirmed ElatoAI has Deno, FastAPI and Cloudflare backends and an MIT license at the recorded commit.
- Provisional decisions: reuse the Waveshare and existing Ubuntu host, start with squeeze-to-talk, benchmark free speech separately from game commands, and mock up a 16-inch unstuffed alien before selecting a custom carrier. Try a one-shot color game before open-ended vision.
- Pending evidence: accessible GPIO on the owned revision, camera/servo interference, fit and acoustics under stuffing, actual stock at checkout, Russian nickname recognition in the target age range, voice preference and redistribution terms. No components purchased or flashed and no child recordings collected.
- Next experiments: [hardware and fit](handoffs/hardware.md), [speech and vision](handoffs/perception.md), and [durable memory and parent controls](handoffs/companion.md). Record future results here with date, source revision, hardware, measured result and resulting decision.

## November 29, 2026 · implementation planning

Published the [master plan](superpowers/plans/2026-11-29-smart-toy.md) and eight work packages. P01 contracts/simulation and P06 mechanical mock-up can start immediately. The planned deployment targets, commands and tests are specifications for future implementation.

## November 29, 2026 · architecture and thermals

Published the [architecture and thermals handoff](handoffs/architecture.md). Provisional decision: the toy board becomes a XIAO ESP32S3 Sense with a separate GC9A01 round LCD and a MAX98357A amplifier, running half-duplex audio. The Ubuntu house stays the brain and a Pi 4 is an optional alternate house. Charging moves to an external charger with a thermistor input. Squeeze-to-talk comes first; wakeword is phase 2. The owned Waveshare AMOLED-1.75 is no longer the toy board and stays untouched. Pending evidence: pin map against the Sense schematic, camera sensor revision, combined audio/display/camera streaming, the 60-minute stuffed thermal test, RSSI inside the body and the stage-by-stage latency budget. The master plan, P04 and P06 still name the Waveshare board and need updating.
- Revision 3 of the architecture handoff checks part numbers and adds US store links (§9). Findings: the Sense camera is now OV5640 (or OV3660), not OV2640; the V1.51 schematic shows an SGM40567 charger at about 110 mA with no thermistor; Seeed's Round Display uses all 11 XIAO pads, so the Waveshare 1.28-inch module (SKU 19192) stays the eye display. Out of stock on November 29: DigiKey XIAO, Adafruit 1781 cell, SG92R servo and Adafruit 166 FSR. The $13.90 XIAO price in the component research is outdated; Seeed lists $18.90. An 8 GB Pi 4 now costs $165–190, close to a Pi 5.
- Aligned the master plan, P04 (device), P06 (mechanics) and the hardware handoff with the XIAO decision: 16 kHz half-duplex audio, same-socket JPEG stills, external thermistor-monitored charging, the rigid capsule and the full 11-pad allocation.
- Added a lowest-reasonable cost estimate to the architecture handoff §9. Electronics come to about $81 and the battery-powered toy with shell and small parts to about $120–140, before tax and shipping. A USB-powered bench build is about $52 in electronics.
