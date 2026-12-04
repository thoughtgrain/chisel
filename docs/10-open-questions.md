# 10 · Open questions and next steps

## Open questions

- [ ] **SDK surface.** What does Akai's firmware SDK expose: pad LED control, raw poly aftertouch, button remapping, DSP access, USB MIDI out, file access for .scl tuning files?
- [ ] **Screen.** What's the native resolution, and can it render monochrome without dithering or a color cast? Every size here assumes 320 × 240.
- [ ] **Physical order.** Do K1–K3 read left to right with the ENCODER to their right? The "row of four" model depends on it.
- [ ] **CPU headroom.** Can it run four tracks with MOSAIC at 64 grains, plus STRIKE's eight voices or LATTICE's KEYS model, on battery?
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
