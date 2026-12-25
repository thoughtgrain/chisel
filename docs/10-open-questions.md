# 10 · Open questions and next steps

## Open questions

- [x] **SDK surface.** Mostly answered, and not by an SDK: a custom app that replaces the stock one gets everything (pad LEDs, raw poly aftertouch, every button, the audio device, USB MIDI, the SD card). Akai's official SDK covers Knob FX plugins only. See [Building it](11-building.md).
- [x] **Screen.** 320 × 240, a colour SPI panel at about 20 full frames per second. Monochrome is just the palette MAGPIE draws. See [Building it](11-building.md#the-hardware-for-real).
- [x] **Physical order.** Answered from a product photo: K1–K3 read left to right below the top band, but the ENCODER sits to the right of the pads, not in their row. See [Hardware](02-hardware.md#physical-layout).
- [x] **Three or four columns?** Three, as on Akai's own screens: K1–K3 reach a page's top three settings and SHIFT + K1–K3 the bottom three. The ENCODER became the cursor instead of a fourth column.
- [x] **COPY on SHIFT + ERASE.** Done in v0.4; the freed pad became part of the lane.
- [ ] **Lane length.** Is 7 positions (source + 4 core + 2 inserts) the right ceiling, or would some projects want a third insert at the cost of a core effect?
- [ ] **APX buffers.** Is ~0.5 s per voice of glitch buffer affordable across 32 voices?
- [ ] **Pad brightness.** The pads take 7-bit RGB per pad, so three tiers are easy to send. Whether they stay distinct in daylight still needs a unit.
- [ ] **MIDI port names.** Which ALSA rawmidi name is the TRS jacks and which is USB, on a real unit? It no longer blocks anything: MIDI CONFIG's PORT lists every port by name. `launch.log` will show the names, and which ones the stock app opens, so the guess can be fixed for good.
- [x] **Companion app.** Yes: MAGPIE says its screen in words over MIDI SysEx, and [a page in the browser](https://thoughtgrain.github.io/magpie/listen/) reads them out. Still to do: try it on a unit, with people who use a screen reader every day.
- [x] **Firmware target.** Both 1.3.0.12 and 1.4.0.8, from one SD zip: 1.4 runs `autorun.sh` at the card's root under Developer Mode, 1.3 runs `autorun/autorun.sh` when `autorun.check` matches.
- [ ] **Developer Mode.** Is turning it on recorded permanently on the unit, as SampleBoot's README says?
- [ ] **Official path.** What do the "open to custom coding" units and the NAMM Creator Lab (Jan 28–30, 2027) offer?
- [x] **Licence.** MIT.
- [x] **First contact.** It starts and plays on a real unit.
- [ ] **The M0 probes**, still to write down from one: is encoder `0x01` clockwise, do CC 57–64 light PAD BANK A–H, and does pad-colour index 0 mean pad 1? See [`firmware/README.md`](../firmware/README.md).

## Next steps

1. **MEASURE DSP on a unit**, with a whole song: open WHOLE-TRACK, which comes on the card, and compare. The two logs in `autorun` say what the MIDI ports are called.
2. **Use the other cores**, if that says they're needed. All the sound is made on one now.
3. **Watch five people use it**, at least one of them by ear alone: map a modulator, put three scenes in order, glitch the hats but not the kick.

## How to contribute an answer

Open an issue with the question as the title, and say how you know: hands-on with a unit, SDK docs, or a measurement.
