# Handoff · board, audio and plush fit

**Goal.** Establish whether the existing Waveshare is sufficient for voice, animated eyes and one moving appendage. Deliver a repeatable adult-operated bench assembly. Start with the [component shortlist](../research/components.md) and [body comparison](../research/bodies.md).

1. Identify the Waveshare revision and recoverable firmware image. Record pinned source, board profile, schematic, used/exposed pins, connectors, speaker, power rails and available storage. If the Siri-Tiri board is in use, run the simulated face and audio fixtures first.
2. Bring up the screen and codec using the matching Xiaozhi configuration. Use the actual capture rate, verify playback reference, and resample once on a documented boundary. Run squeeze-to-talk with a local endpoint. Check LAN traffic and keep recordings on the bench host.
3. Add a position servo on a separate rated rail with common ground. Compare stationary, moving and muted-during-capture trials. Record reset count, peak rail current, audio dropouts and touch-to-eye delay. If no suitable exposed pin exists, document the constraint before selecting an expander.
4. Measure the unstuffed shell opening, face cross-section, available depth, microphone spacing, speaker direction and service seam. Build a foam carrier first. Place a physical shutter and retained window on the mock-up. Test access and cleaning with the electronics removed.
5. Compare one still on demand from the separate Sense or a bench webcam. If pursuing Korvo, reconfirm camera/LCD bundle contents, stock and revision. Capture BOM by SKU, price, shipping and missing consumables.

**Return:** dimensioned sketch or Onshape link, wiring/power map, BOM, recordings summary and a decision on one vs two MCUs. Document successful and failed tests in the journal. Without hardware, complete pin and envelope research, tag measurements as pending and leave the existing device untouched.
