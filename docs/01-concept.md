# 01 · Concept

CHISEL (working title) is an alternate firmware concept for the Akai MPC Sample, inspired with love for the Torso S-4. It's four tracks, each a lane that starts as a fixed chain of five stages, **SOURCE → GRAINS → RESONATOR → DRIVE → ECHO**, which you can reorder and add up to two effects to. The stages and devices have plain names that say what they do; only the navigation follows the S-4.

Version 0.2 changes direction. The first draft invented its own navigation. This one **mirrors the S-4's own views and pages**, puts every S-4 function on the MPC control whose printed label already means something close, and adds two instruments to the source slot: **STRIKE**, a drum synth, and **LATTICE**, a flexible microtonal synth.

## Why mirror the S-4 instead of reinventing it

The S-4's interface already works. Its views (Track, Scene, Perform, Mod, Mix) and its two-page devices are a model a lot of people have in their hands. If CHISEL follows that model, an S-4 owner can pick up an MPC Sample running CHISEL and already know where things live. Anyone learning on CHISEL can move to an S-4 the same way.

The MPC Sample also has its own printed labels, and fighting them is a losing game. If a button says PAD FX, it should do something pad-and-effect shaped. The good news: most S-4 views have an MPC label that already fits. I go through it button by button in [Hardware](02-hardware.md).

## The six rules

1. **Same views as the S-4.** Track, Scene, Perform, Mod and Mix all exist and work the way they do on the S-4. CHISEL adds only Keys and Step, because the MPC has pads to play.
2. **Labels mean what they say.** Every function goes on the button whose printed word fits it. Where nothing fits, it goes on a pad, and the screen names it.
3. **Eight parameters, four controls.** S-4 pages have 8 parameters in 2 rows of 4. K1, K2, K3 and the ENCODER are four controls in a row, so they edit one row at a time, and −/+ switches rows.
4. **Pressure is a mod source.** The S-4's action buttons and Perform macros become pressure pads.
5. **The screen is monochrome.** Soft white on black, like an Elektron box. Shapes and inverted text carry meaning; color stays on the pads.
6. **A fixed chain you're allowed to break.** Every track starts with the same five stages in the same order, so a new track is never a blank page. Then you can move the core effects and add two more from a library, within a DSP budget the screen always shows.

## What this isn't

- It isn't a clone of the S-4's firmware. The navigation follows the S-4 so the model carries over, but the stages and devices have CHISEL's own plain names. The DSP, the instruments and the MPC mapping are my own design.
- It isn't an implementation plan yet. Anything that depends on Akai's SDK is listed in [open questions](10-open-questions.md).
- It isn't a replacement for an S-4. If you like the device, support Torso.
