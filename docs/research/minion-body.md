# The minion plush body for the front-end board

What we know about the plush that the round AMOLED board ([ADR 0005](../adr/0005-device-front-end.md)) will sit in. Gathered from the owner's photos and answers on December 20, 2026. The toy has not been switched on or opened yet.

## Identity

| | Known | Source |
|---|---|---|
| Maker | Thinkway Toys (a division of Thinkway Trading Corporation, Markham, Ontario), licensed Minions / Illumination / Universal | sewn labels |
| Label numbers | Reg. No. PA-18832 (CN), Reg. No. 09T-01334713 (Canadian stuffing permit) | sewn labels; these identify the maker and filling, not the model |
| Model | **Not confirmed.** One-eyed Stuart with a hard goggle and hard boots. Closest match: Thinkway **Talking Tumbling Stuart**, item 20194, sold with 6 AA batteries, talks back, tumbles and rights itself ([listing](https://www.desertcart.ph/products/49322497-minions-movie-talking-tumbling-stuart.md)). Thinkway also made a Dancing Stuart. | photos, store listings |
| Batteries | Battery boxes in the legs (boots). The owner may replace them with a better pack later. | owner |

## Measurements (from photos with a tape, ±2 mm)

| Part | Size |
|---|---|
| Goggle ring, outside diameter | about 79 mm (3.1 in) |
| Goggle opening, inside diameter | about 51 mm (2.0 in) |
| Ring wall | about 13–14 mm wide |
| Behind the opening | a domed plastic eyeball (white, brown iris, black pupil) with a yellow lower lid inside the ring |

## Fit of the AMOLED-1.75 board

- The panel is 1.75 in across the visible circle, about 44.5 mm, so it fits inside the 51 mm opening with roughly 3 mm of ring overlap each side. The ring would hide the panel's black border.
- The board's outline is not on Waveshare's page as text. Measure the board (PCB and any case) before opening the toy. If it is wider than 51 mm it has to sit behind the ring, inside the head, with the glass pressed against the ring's inner lip.
- The plastic eyeball has to come out. Keep it, so the toy can be restored.
- Depth behind the ring, the head's stuffing, cable routes to the legs, and how the ring is fixed (clips or screws) are unknown until the goggle is opened.

## Still to find out

1. What it does when switched on: talking, tumbling, dancing, nothing. If it has a motor, the board may drive it as a front-link `motor:<id>` through a small driver (the header has three free GPIOs).
2. The battery voltage in the legs (6 AA would be about 9 V in total, or two 4.5 V packs), which decides whether it can also power the board and a speaker.
3. Whether the toy already has a speaker that could be reused for the board's MX1.25 output.
4. The board's outline in millimetres.
