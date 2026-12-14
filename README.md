# smart-toy
Smart AI powered toy for kids

## Prototype research

Start with the existing Waveshare round display and the Ubuntu home base. The first milestone is a toy that learns its name, sings a duet and remembers a corrected family joke the next day. The initial hardware is for adult-operated bench work.

| Document | Decision it supports |
|---|---|
| [Electronics and mechanical parts](docs/research/components.md) | Board selection, US sourcing, incremental budget and integration risks |
| [Bodies and kits](docs/research/bodies.md) | Buy a shell, sew one, or borrow a robot mechanism |
| [Software and voice options](docs/research/software.md) | Firmware, local and cloud companions, RU/EN speech, vision and memory |
| [Russian and English speech engines](docs/research/speech-engines-ru-en.md) | Offline STT, TTS and wake word for the simulator, ESP32-S3 and Arm/Pi, with a pick per target |
| [Electronics and body handoff](docs/handoffs/hardware.md) | Turn the shortlist into a tested, dimensioned assembly |
| [Speech and vision handoff](docs/handoffs/perception.md) | Benchmark recognition, character voices and the camera game |
| [Companion and parent app handoff](docs/handoffs/companion.md) | Prove durable memory, supervision and offline play |
| [Architecture and thermals handoff](docs/handoffs/architecture.md) | XIAO ESP32S3 Sense toy, Ubuntu house brain, optional Pi house, capsule thermals, charging, checked parts and cost estimate |
| [Architecture decisions](docs/adr/README.md) | Hardware abstraction layer so the same toy logic runs on ESP32 or Arm Linux (ADR 0001), and the desktop hardware simulator (ADR 0002) |
| [Toy core and simulator](toy/README.md) | Build and run `toy-sim` on Windows, Linux or WSL2: configurable round/rectangular display, mechanics, PC mic and speaker, and the RU/EN introduction scenario (name, toy nickname, age, favourite colour, favourite animal) |
| [Progress journal](docs/journal.md) | Evidence, provisional decisions and outstanding work |

## Implementation

[AI work plan, package dependencies, acceptance criteria and starter prompt](docs/superpowers/plans/2026-11-29-smart-toy.md)
