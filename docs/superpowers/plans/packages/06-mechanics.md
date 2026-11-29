# P06 · Plush mechanics and electrical integration

**Own** hardware/{bom.csv,interface.md,cad/,assembly.md,bench/}. Onshape parametric CAD plus commit-specific STEP/STL/PDF exports. BOM fields include vendor SKU, quantity, revision/variant, envelope, price date and alternate. Start from the checked parts and store links in §9 of the [architecture handoff](../../../handoffs/architecture.md). Provide connector, power and free-pin decisions to P04; the XIAO's 11 pads are fully allocated.

### 1. Establish the envelope

- [ ] Compare one-eye alien and two apertures over one display against an octopus. Start with the 16-inch Pluto shell or a scrap-fabric mock. Make dimensioned foam dummies for display, carrier, camera, speaker and service opening. The carrier is a rigid 3D-printed capsule. Give the cell its own rigid bay away from the squeeze pad, PCB and charger. Vent the capsule through the faceplate, speaker grille and ear fabric, and place the antenna high, away from the cell and speaker magnet. Specify which dimensions are measured, vendor nominal or assumed.
- [ ] Draw the removable cassette, retained window, mic openings, speaker chamber and shutter travel. Give one positional servo an enclosed compliant linkage with limited travel, then measure the force needed for the ear to yield when held. Route cables away from the link and strain-relieve detachable connections.
- [ ] Export a section view, exploded assembly and dimensioned BOM. Check CAD interferences through the full sweep and test removal for washing. CAD-only contributors can produce the envelope and fixture design while awaiting shell measurements.

### 2. Characterize the adult-operated assembly

- [ ] Wire a regulated bench supply, separate servo rail/common ground and accessible physical power isolation. Record connector keying, current limits, cable routes and microphone mute. Size battery, regulator and charging arrangement only after measuring idle, playback, Wi-Fi and blocked-motion peaks. Charge through an external bq24074 board with a 10 kΩ NTC on the cell, not the XIAO's onboard charger, which runs at about 110 mA with no thermistor. Run the 60-minute stuffed thermal test before any untethered use.
- [ ] Repeat the same phrase at fixed distance/gain on bare board, carrier and stuffed shell. With motor idle and moving, record audio gaps, name recognition, rail minimum, resets, mechanism temperature and current. Check stop with a jammed ear and vision with shutter closed. Record actual forces and acoustic levels with method and instrument.
- [ ] Return raw nonidentifying measurements, photos, CAD revision, measured versus planned values, unresolved child-handling hazards and next assembly revision. Separate the bench assessment from age-appropriate finished-toy evaluation. See [physical research](../../../research/bodies.md).
