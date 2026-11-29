# P01 · Contracts and toy simulator

**Own** contracts/device-v1.schema.json, contracts/parent-v1.openapi.yaml, contracts/fixtures/, tools/toy_sim/, tests/contract/, tests/sim/. Publish versioned fixtures with the schemas. Use Python asyncio, pytest and a deterministic clock. The toy connects through the same endpoint and credentials as a physical device.

### 1. Freeze a compatible exchange

- [ ] Write test_golden_naming_turn and test_unsupported_major. Validate begin → ordered audio → end → saved against the schema. Unsupported major yields upgrade_required before any audio is accepted.
- [ ] Define frame byte layout, ID encoding, maximum message length, segmentation limits, digest input and retry behavior with executable vectors. Define the state/profile/command/memory objects and HTTP errors. Reserve 409 for stale edits and conflicting turn digests.
- [ ] Implement a loopback house fixture that can withhold receipts and inject failures. Run python -m pytest tests/contract. Commit the green schema/fixture pair.

### 2. Ship a controllable fake device

- [ ] Implement python -m tools.toy_sim --scenario naming --url URL and a seeded fault-script argument. Provide synthetic WAV, still image, squeeze, stop, guest, shutter and mute events. Persist queued turns across simulator process restarts.
- [ ] Test drop before commit, drop after commit, out-of-order segment, repeated segment, mismatched digest and stale playback after interruption. A missing segment yields no receipt. A replay produces one logical turn. An interrupted playback remains silent even if late packets arrive.
- [ ] Run python -m pytest tests/sim tests/contract. Save a redacted trace with a synthetic device ID and exact seed. Offer an HTTP/SSE mock implementing example fixtures to P05 so UI work can begin before P02.
