// Does the browser version start, draw and play? `make web-check` runs it, and so does GitHub, because
// a build that compiles can still be one no browser will open. It loads the same two files the page does.
//
// Usage: node web/check.js build/web
const fs = require('fs'), path = require('path');
const dir = process.argv[2] || 'build/web';
const { magpieWasi } = require(path.resolve(dir, 'wasi.js'));
const bytes = fs.readFileSync(path.join(dir, 'magpie.wasm'));
let failed = 0;
const check = (ok, what) => { if (!ok) { failed++; console.error('FAIL ' + what); } };
const log = console.log; console.log = () => {};  // MAGPIE's own messages

const PAD_DOWN = 0, PAD_UP = 1, PRESSURE = 2, DOWN = 3, UP = 4, KNOB = 5, ENCODER = 6;  // as in web_main.cpp
const BUTTONS = 24;

(async () => {
  let mem, x, now = 0, quits = 0;
  const program = await WebAssembly.compile(bytes);
  const start = async () => {
    const instance = await WebAssembly.instantiate(program, { wasi_snapshot_preview1: magpieWasi(() => mem) });
    x = instance.exports; mem = x.memory;
    x._initialize(); x.magpie_init();
  };
  await start();
  const tick = (ms) => { for (const end = now + ms; now < end; now += 16) x.magpie_tick(now); };
  const frame = () => { const at = x.magpie_frame() >>> 2, f = new Uint32Array(mem.buffer, at << 2, 320 * 240); let h = 0; const seen = new Set(); for (const p of f) { h = (h * 31 + p) >>> 0; seen.add(p); } return { h, colours: seen.size }; };
  const audio = (frames) => { let top = 0, bad = 0; for (let n = 0; n < frames; n += 1024) { const a = new Float32Array(mem.buffer, x.magpie_audio(1024), 2048); for (const v of a) { if (!Number.isFinite(v)) bad++; top = Math.max(top, Math.abs(v)); } } return { top, bad }; };
  const send = (type, a, value) => x.magpie_event(type, a, value, now);

  tick(2500);
  const home = frame();
  check(home.colours >= 3, 'the first screen is blank');
  send(PAD_DOWN, 1, 100); tick(50);
  const hit = audio(22050); send(PAD_UP, 1, 0);
  check(hit.top > 0.01 && !hit.bad, `a pad makes no sound (${hit.top})`);
  const times = process.env.LONG ? 100000 : 12000;
  let seed = 7; const rnd = (n) => { seed = (Math.imul(seed, 1103515245) + 12345) >>> 0; return (seed >>> 8) % n; };
  const screens = new Set(), held = new Set(), down = new Set();
  let worst = 0, bad = 0;
  for (let k = 0; k < times; k++) {  // everything, in any order: nothing may stop it
    const r = rnd(10);
    if (r < 3) { const p = 1 + rnd(16); if (held.delete(p)) send(PAD_UP, p, 0); else { held.add(p); send(PAD_DOWN, p, 1 + rnd(127)); } }
    else if (r === 3) { for (const p of held) send(PRESSURE, p, rnd(128)); }
    else if (r < 7) { const b = rnd(BUTTONS); if (down.delete(b)) send(UP, b, 0); else { down.add(b); send(DOWN, b, 127); } }
    else if (r === 7) send(KNOB, rnd(3), rnd(128));
    else if (r === 8) send(ENCODER, 0, rnd(2) ? 1 : -1);
    else send(KNOB, 4, rnd(128));
    if (k % 4 === 0) { tick(16 + rnd(60)); const a = audio(1024); worst = Math.max(worst, a.top); bad += a.bad; }
    if (k % 20 === 0) screens.add(frame().h);
    if (x.magpie_quit()) { quits++; held.clear(); down.clear(); await start(); }  // SWITCH OFF, or BACK TO AKAI'S OS: the page is loaded again
  }
  check(!bad, `${bad} samples weren't numbers`); check(worst > 0.01 && worst <= 1.001, `the loudest sample was ${worst}`);
  check(screens.size > 50, `only ${screens.size} different screens`);
  log(`browser version: starts, ${home.colours} colours on the first screen, ${times} presses and turns, ${screens.size} different screens, left ${quits} times, loudest ${worst.toFixed(2)}: ${failed ? failed + ' FAILED' : 'ok'}`);
  process.exit(failed ? 1 : 0);
})().catch((e) => { console.error('FAIL ' + (e.stack || e)); process.exit(1); });
