# CHISEL design spec · v0.2

Version 0.2 mirrors the S-4's own navigation, maps it onto the MPC Sample's printed labels, adds two Material types (**STRIKE**, a drum synth, and **LATTICE**, a microtonal synth, both with **APX**), and moves the screen to monochrome soft white.

1. [Concept](01-concept.md): what changed in v0.2 and the five rules
2. [Hardware and labels](02-hardware.md): every printed MPC label and the S-4 function it carries
3. [Architecture](03-architecture.md): tracks, slots, track types, modulation, scenes, CPU
4. [Navigation](04-navigation.md): views, the 8-parameter page on four controls, global functions
5. [Pads](05-pads.md): every 4×4 grid and the lighting rules
6. [Screen](06-screen.md): the monochrome palette, zones and device pictures
7. [Devices](07-devices.md): every device's pages (generated from the JSON)
8. [STRIKE and LATTICE](08-strike-and-lattice.md): the new track types and APX
9. [Accessibility](09-accessibility.md)
10. [Open questions](10-open-questions.md)
11. [Sources](sources.md)

## Data

[`data/chisel-map.json`](data/chisel-map.json) is the single source of truth: labels, views, pad grids, devices with their default values, modulators, APX, and the default project. The walkthrough site reads it at runtime, and the device tables in chapter 7 are generated from it.

To change it, edit [`tools/build_map.py`](../tools/build_map.py) and run:

```sh
python3 tools/build_map.py
```

The script checks that every page row has 4 slots and every screen label fits in 8 characters.

## Conventions

- **Pad numbering** follows the MPC: pad 1 bottom-left, pad 16 top-right. Grids list the top row first.
- **Tracks** are identified by the S-4's action shapes: △ 1, □ 2, ⬡ 3, ○ 4. Pads light in matching colors; the screen shows only the shape.
- **Labels** in capitals (SAMPLE, PAD FX, B1) are printed on the MPC Sample, taken from Akai's MPC Sample guide.
- **Screen sizes** assume 320 × 240 until confirmed.
