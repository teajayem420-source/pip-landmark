# Soil probe case

A printed case for option 3 (three garden light solar cells) and option 4 (three AAs, no solar). Both use the same box and stake, and differ only in the lid.

**Status: not printed yet.** Print and fit one before you make more.

![The solar version, closed and with its lid off](case.png)

| File | Print |
|---|---|
| `box.stl` | One for each probe, as it lies. 3 walls, 25% infill |
| `stake.stl` | One for each probe, points up as it lies. 6 walls, 40% infill |
| `solar-lid.stl` | Option 3. 3 walls, 25% infill |
| `plain-lid.stl` | Option 4. 3 walls, 25% infill |

PETG or ASA, 0.2 mm layers, no supports. Not PLA, which softens in the sun. Use a light color for the box and lid, so the batteries stay cooler. A solar probe takes about 164 g.

## Measure first

These sizes are guesses. If yours differ, change them before printing. `source` holds the design in Partdown, the format of the 3D Builds app in Claude. `solar-soil-probe.step` opens in other CAD programs.

| Part | The case is made for | Limit |
|---|---|---|
| Solar cell, bare | 40 x 40 x 3 mm. Smaller ones need a smaller window | 46 x 43 x 5 mm, after a size change |
| AA holders | Three single ones, up to 58 x 17 mm each. A flat holder for three doesn't fit | 62 x 18 mm, after a size change |
| ESP32 board | 34.5 x 25.6 mm. The smaller ESP32-S3-Zero, 23.5 x 18 mm, goes in the same place on tape | |
| Soil probe | 23 mm wide, 1.6 mm thick, 35 mm from its line to its top end | |

## Put it together

You need two M3 x 16 mm screws for the stake, two M3 x 10 mm screws for the lid, clear outdoor silicone and double-sided foam tape.

1. Solar lid: run a thin bead of silicone round each window, press a cell in from behind, face out, and let it cure. Solder its wires first.
2. Screw the box to the stake from inside. Snug, not tight.
3. Coat the probe's circuit end and cut edges with clear nail polish, but not its plug. Plug in its wire, feed the wire up through the stake, then push the probe up until it stops.
4. Tape in the three AA holders. Tape the board on its two rails, USB end toward the middle and antenna away from the batteries. For option 4, tape the timer board in the square on the back wall, button facing out.
5. Wire it as the [main README](../../README.md) shows. Leave the lid's wires long enough to lay it beside the box.
6. Open a slit in the soil with a trowel, and press the stake in by its flange or by the box's edges, never by the lid. Stop at the probe's line. Point the low side toward the midday sun.

The two lid screws are the way in. There is no USB opening outside, so the lid has to come off first, and it says **BATTERIES OUT BEFORE USB** inside.

- **AAs must say NiMH, 1.2 V.** Lithium AAs on solar cells are a fire risk.
- It sheds rain, but isn't sealed. Keep it out of standing water and direct sprinkler jets from below.
- In a strength estimate at 40 °C, the PETG stake held a 40 N (9 lbf) sideways knock at the lid with a factor of 2.2. A poorly printed one could break at about 70% of that knock. The box, lid and screws weren't tested.
