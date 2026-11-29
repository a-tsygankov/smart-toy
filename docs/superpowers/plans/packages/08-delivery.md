# P08 · Workflows, emulation, versioning and deployment

**Own** Makefile, compose.yaml, deploy/, release/, .github/workflows/, tests/system/. The house, browser, toy simulator and optional local Worker share synthetic fixtures. Run the house alongside existing services on homeassistant.local in an isolated project, port and volume. Home Assistant can optionally receive health/version/latency only.

### 1. Establish repeatable entry points

| Planned entry point | Expected behavior |
|---|---|
| make bootstrap | Install locked Python/JS tooling, validate prerequisites, generate disposable local identities. Include Linux x86-64 support first. |
| make sim | Start house, simulated toy, PWA and deterministic STT/TTS locally. Print the URL and synthetic pairing instructions. |
| make test | Contract, host-client CTest, house/worker/UI unit suites, database migration fixtures and deterministic browser scenarios without production credentials. |
| make e2e | Restart both toy and house during naming, correct the joke, advance fake clock, revisit next day. Check exactly one acknowledged record, correct pronunciation settings, stop and deletion. |
| make sim-cloud | Start local Worker/D1/DO plus two fake households. Exercise isolation, expired pause and reconnection. |
| make bench | Run explicit attached-board smoke tests. Report unavailable if hardware is absent. Never flash an unrelated device by discovery order. |

- [ ] Create PR workflows for changed components plus a shared contract/compatibility job. Build firmware for the exact board, build PWA, run Python/Vitest and Playwright tests. Upload sanitized traces and build sizes. Test local LAN after disabling WAN. Add synthetic corrupt queue, disk-full and slow model cases.
- [ ] Add nightly or manually triggered broader model benchmarks and clean restore on synthetic fixtures. Keep provider calls optional and capped. For a Pi deployment, build linux/arm64 and measure memory and response times on the intended model before claiming support.
- [ ] Tag every result as deterministic simulation, real process, physical board or assembled plush. Host emulation covers firmware logic; it cannot validate ESP32 I²S timing, motor load, mic acoustics, enclosure temperatures or iOS backgrounding.

### 2. Own versions and compatibility

- [ ] Record independent SemVer for firmware, house, PWA, Worker and content pack in release/manifest.json. Track protocol major/minor, separate monotonic house/D1/DO migration IDs, hardware revision, model/voice IDs, hashes and licenses, git SHA, toolchain and artifact digests. Expose installed versions on the parent diagnostics page.
- [ ] Additive fields retain protocol major. Reject unsupported major before capture. Test the previous released toy/PWA against the new house, and the previous compatible house against new clients. Include database snapshots from the previous release with Cyrillic aliases, active routines and pending extraction jobs. Freeze the matrix per release.
- [ ] Deploy backward-compatible house first, then PWA/Worker, then opt-in firmware. Cache-bust static assets and test an old open tab across an update. Stage content/voice assets by hash and switch pack only after validation; retain the previous usable pack.

### 3. Deliver and rehearse recovery

- [ ] Build immutable house containers, serve PWA over trusted HTTPS for phones, supply persistent database/media/key mounts and health/readiness checks. Document DNS/TLS, ports, disk headroom, backup recovery keys and local pairing. Keep credentials out of images and git.
- [ ] Stage on a separate Compose project with synthetic data. Snapshot production data before a house migration, verify restore into a disposable volume, and apply the deletion ledger before serving. For rollback, use old binaries only against a compatible schema. If incompatible, stop writes, restore a matched snapshot and reconcile post-snapshot writes/deletions before resuming. Document any recovery gap.
- [ ] Configure release-tag builds and explicit environment promotion. Deliver signed firmware, per-board partition map, A/B slots and power-loss recovery. Mark new image valid only after boot diagnostics, storage compatibility and local controls succeed. Test a corrupt update, bad boot and recovery of pending turns on a sacrificial board before OTA rollout.
- [ ] Publish a release manifest, deployment/rollback commands and run evidence. Acceptance: fresh synthetic install, previous-version upgrade, interrupted OTA bench report, deletion-safe restore, isolated cloud staging smoke and working LAN-only fallback. Publish unverified hardware/hosting steps as pending in the journal. Production rollout is a separate operation.
