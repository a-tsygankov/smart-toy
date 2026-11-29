# Progress journal

## November 29, 2026 · sourcing and software research

- Reviewed the initial repository, manufacturer and seller listings, upstream board code and license/model cards. Published the [hardware](research/components.md), [body](research/bodies.md) and [software](research/software.md) comparisons.
- Confirmed the upstream Xiaozhi source tree contains the exact Waveshare board. Inspected its codec and display config. Confirmed ElatoAI has Deno, FastAPI and Cloudflare backends and an MIT license at the recorded commit.
- Provisional decisions: reuse the Waveshare and existing Ubuntu host, start with squeeze-to-talk, benchmark free speech separately from game commands, and mock up a 16-inch unstuffed alien before selecting a custom carrier. Try a one-shot color game before open-ended vision.
- Pending evidence: accessible GPIO on the owned revision, camera/servo interference, fit and acoustics under stuffing, actual stock at checkout, Russian nickname recognition in the target age range, voice preference and redistribution terms. No components purchased or flashed and no child recordings collected.
- Next experiments: [hardware and fit](handoffs/hardware.md), [speech and vision](handoffs/perception.md), and [durable memory and parent controls](handoffs/companion.md). Record future results here with date, source revision, hardware, measured result and resulting decision.

## November 29, 2026 · implementation planning

Published the [master plan](superpowers/plans/2026-11-29-smart-toy.md) and eight work packages. P01 contracts/simulation and P06 mechanical mock-up can start immediately. The planned deployment targets, commands and tests are specifications for future implementation.
