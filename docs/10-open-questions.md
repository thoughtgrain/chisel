# 10 · Open questions and next steps

## Open questions

- [ ] **SDK surface.** What does Akai's firmware SDK expose: pad LED control, raw poly aftertouch, button remapping, DSP access, USB MIDI out, file access for .scl tuning files?
- [ ] **Screen.** What's the native resolution, and can it render monochrome without dithering or a color cast? Every size here assumes 320 × 240.
- [x] **Physical order.** Answered from a product photo: K1–K3 read left to right below the top band, but the ENCODER sits to the right of the pads, not in their row. See [Hardware](02-hardware.md#physical-layout).
- [ ] **Three or four columns?** Given that, should each parameter row show 3 values (one per knob, as Akai's own screens do) with the ENCODER on a fourth, or keep the S-4's 4 per row?
- [x] **COPY on SHIFT + ERASE.** Done in v0.4; the freed pad became part of the lane.
- [ ] **CPU headroom.** Can it run four tracks with GRAINS at 64 grains, plus STRIKE's eight voices or LATTICE's KEYS model, on battery?
- [ ] **DSP budget.** What do the devices really cost? Every number in [Devices](07-devices.md) is an estimate; the ratios are the design, and they need profiling on hardware.
- [ ] **Lane length.** Is 7 positions (source + 4 core + 2 inserts) the right ceiling, or would some projects want a third insert at the cost of a core effect?
- [ ] **APX buffers.** Is ~0.5 s per voice of glitch buffer affordable across 32 voices?
- [ ] **MIX grid.** MIX uses columns for tracks while every other view uses rows. Is that mismatch comfortable in the hand?
- [ ] **Pad brightness.** Do the RGB pads hold three clearly distinct brightness tiers in daylight?
- [ ] **Companion app.** Is streaming UI state over USB MIDI feasible for a screen-reader companion?

## Next steps

1. **Clickable prototype.** The walkthrough site already reads [`data/chisel-map.json`](data/chisel-map.json). The next step is making the knobs move values, so the two-press rule and the −/+ row switching can be tested with real players.
2. **STRIKE and LATTICE sketches.** Prototype both engines and APX in a browser (Web Audio) to tune the four APX stages by ear before anything goes near hardware.
3. **SDK read-through.** When Akai publishes the SDK, mark each item above yes, no or workaround.
4. **Usability pass.** Five players, three tasks each: map a modulator, chain three scenes, glitch the hats but not the kick.

## How to contribute an answer

Open an issue with the question as the title, and say how you know: hands-on with a unit, SDK docs, or a measurement.
