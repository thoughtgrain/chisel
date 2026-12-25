# 10 · Open questions and next steps

## Open questions

- [x] **SDK surface.** Mostly answered, and not by an SDK: a custom app that replaces the stock one gets everything (pad LEDs, raw poly aftertouch, every button, the audio device, USB MIDI, the SD card). Akai's official SDK covers Knob FX plugins only. See [Building it](11-building.md).
- [x] **Screen.** 320 × 240, a colour SPI panel at about 20 full frames per second. Monochrome is just the palette MAGPIE draws. See [Building it](11-building.md#the-hardware-for-real).
- [x] **Physical order.** Answered from a product photo: K1–K3 read left to right below the top band, but the ENCODER sits to the right of the pads, not in their row. See [Hardware](02-hardware.md#physical-layout).
- [x] **Three or four columns?** Three, as on Akai's own screens: K1–K3 reach a page's top three settings and SHIFT + K1–K3 the bottom three. The ENCODER became the cursor instead of a fourth column.
- [x] **COPY on SHIFT + ERASE.** Done in v0.4; the freed pad became part of the lane.
- [ ] **CPU headroom.** Can it run four tracks with GRAINS on each, plus STRIKE's eight voices or LATTICE's KEYS model? Now there's a real target: four Cortex-A55 cores and a 2.9 ms period. A 32-voice sampler measured 3.3% of one core, but GRAINS is the risk, so it's capped at 32 grains until MEASURE DSP says otherwise.
- [ ] **DSP budget.** What do the devices really cost? Every number in [Devices](07-devices.md) is an estimate. MENU → MEASURE DSP measures them on the unit and writes `MAGPIE/dsp-costs.txt`; it needs one from a real unit.
- [ ] **Lane length.** Is 7 positions (source + 4 core + 2 inserts) the right ceiling, or would some projects want a third insert at the cost of a core effect?
- [ ] **APX buffers.** Is ~0.5 s per voice of glitch buffer affordable across 32 voices?
- [ ] **Pad brightness.** The pads take 7-bit RGB per pad, so three tiers are easy to send. Whether they stay distinct in daylight still needs a unit.
- [ ] **MIDI port names.** Which ALSA rawmidi name is the TRS jacks and which is USB, on a real unit? It no longer blocks anything: MIDI CONFIG's PORT lists every port by name. `launch.log` will show the names, and which ones the stock app opens, so the guess can be fixed for good.
- [ ] **USB audio.** Can the unit show up as a sound card over USB-C as well as a MIDI port? It depends on what its kernel was built with, which `launch.log` now records.
- [ ] **SYNC OUT.** Is the 5 V clock pulse reachable from Linux (a GPIO, or the panel's microcontroller)? `launch.log` now lists the candidates.
- [x] **Companion app.** Yes: MAGPIE says its screen in words over MIDI SysEx, and [a page in the browser](https://thoughtgrain.github.io/magpie/listen/) reads them out. Still to do: try it on a unit, with people who use a screen reader every day.
- [x] **Firmware target.** Both 1.3.0.12 and 1.4.0.8, from one SD zip: 1.4 runs `autorun.sh` at the card's root under Developer Mode, 1.3 runs `autorun/autorun.sh` when `autorun.check` matches.
- [ ] **Developer Mode.** Is turning it on recorded permanently on the unit, as SampleBoot's README says?
- [ ] **Official path.** What do the "open to custom coding" units and the NAMM Creator Lab (Jan 28–30, 2027) offer?
- [x] **Licence.** MIT.
- [ ] **First contact.** Does the firmware start and make sound on a real unit? And the M0 probes, on a real unit: is encoder `0x01` clockwise, do CC 57–64 light PAD BANK A–H, and does pad-colour index 0 mean pad 1? See [`firmware/README.md`](../firmware/README.md).

## Next steps

1. **Run it on a unit**, and send back `autorun/launch.log` and `autorun/last-run.log`. Between them they say how the start went, what the MIDI ports are called, what might drive SYNC OUT and whether USB audio is possible.
2. **MEASURE DSP** on it, so the budget can use real numbers and GRAINS and RESONATOR can be as big as the unit allows.
3. **Use the other cores.** Spread the four tracks across cores 1–3 once the single-core numbers are known.
4. **Watch five people use it**, at least one of them by ear alone: map a modulator, put three scenes in order, glitch the hats but not the kick.

## How to contribute an answer

Open an issue with the question as the title, and say how you know: hands-on with a unit, SDK docs, or a measurement.
