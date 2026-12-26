/* MAGPIE's homepage: the theme, the song at the top, and the buttons that play a sound. */
(function () {
  'use strict';

  function el(tag, attrs, kids) {
    var n = document.createElement(tag);
    if (attrs) Object.keys(attrs).forEach(function (k) {
      if (k === 'text') n.textContent = attrs[k];
      else n.setAttribute(k, attrs[k]);
    });
    (kids || []).forEach(function (c) { if (c) n.appendChild(typeof c === 'string' ? document.createTextNode(c) : c); });
    return n;
  }
  function clamp(x, a, b) { return Math.max(a, Math.min(b, x)); }

  /* ------------------------------------------------------- theme */
  function buildTheme() {
    var b = document.getElementById('theme-btn');
    if (!b) return;
    function sync() {
      var light = document.documentElement.getAttribute('data-theme') === 'light';
      b.setAttribute('aria-pressed', light ? 'true' : 'false');
    }
    b.addEventListener('click', function () {
      var light = document.documentElement.getAttribute('data-theme') !== 'light';
      if (light) document.documentElement.setAttribute('data-theme', 'light');
      else document.documentElement.removeAttribute('data-theme');
      try { localStorage.setItem('starlight-theme', light ? 'light' : 'dark'); } catch (e) {}
      sync();
    });
    sync();
  }

  /* ------------------------------------------------------- sounds */
  // One at a time: a clip, a song or the video stops whatever else was playing.
  function buildSounds() {
    var links = [].slice.call(document.querySelectorAll('a.hear'));
    links.forEach(function (a) {
      var b = el('button', { type: 'button', class: 'hear', 'aria-pressed': 'false', text: a.textContent }), sound = null;
      function off() { b.setAttribute('aria-pressed', 'false'); }
      b.addEventListener('click', function () {
        if (!sound) {
          sound = new Audio(a.href);
          sound.addEventListener('play', function () { b.setAttribute('aria-pressed', 'true'); quiet(sound); });
          sound.addEventListener('pause', off);
          sound.addEventListener('ended', off);
          clips.push(sound);
        }
        if (sound.paused) { sound.currentTime = 0; sound.play().catch(function () { location.href = a.href; }); }
        else sound.pause();
      });
      a.replaceWith(b);
    });
    [].forEach.call(document.querySelectorAll('audio, video'), function (m) { clips.push(m); m.addEventListener('play', function () { quiet(m); }); });
  }
  var clips = [];
  function quiet(but) { clips.forEach(function (c) { if (c !== but && !c.paused) c.pause(); }); }

  /* ------------------------------------------------------- the song at the top */
  // Four recordings, one for each track, started on the same sample so they stay together. They're
  // only fetched when someone presses play.
  function buildSong() {
    var box = document.getElementById('song');
    if (!box) return;
    var go = box.querySelector('.go'), say = box.querySelector('.song-say'), time = box.querySelector('.song-time');
    var range = box.querySelector('input'), head = box.querySelector('.head'), mutes = [].slice.call(box.querySelectorAll('.mute'));
    var PARTS = [[0, 'Intro'], [8, 'Groove'], [16, 'Drop'], [36, 'Breakdown'], [44, 'Build'], [48, 'Last drop'], [64, 'Out']], BAR = 240 / 138, LONG = 72 * BAR;
    var ctx, tracks, playing = [], from = 0, began = 0, on = false, wanted = false, busy = false, said = say.textContent;

    [].forEach.call(box.querySelectorAll('.wave'), function (w) {  // fewer, wider bars where there's less room
      var v = w.getAttribute('data-wave').split('').map(function (c) { return parseInt(c, 16) / 15; }), by = w.clientWidth < 420 ? 3 : 1, d = '', n = v.length / by;
      for (var i = 0; i < n; ++i) { var h = Math.max(0.03, Math.max.apply(null, v.slice(i * by, i * by + by))) * 48; d += 'M' + (i + 0.5) + ' ' + (50 - h).toFixed(1) + 'V' + (50 + h).toFixed(1); }
      w.innerHTML = '<svg viewBox="0 0 ' + n + ' 100" preserveAspectRatio="none" aria-hidden="true"><path d="' + d + '" stroke="currentColor" stroke-width="0.62"/></svg>';
    });

    function at() { return on ? Math.min(LONG, from + Math.max(0, ctx.currentTime - began)) : from; }
    function clock(t) { return Math.floor(t / 60) + ':' + ('0' + Math.floor(t % 60)).slice(-2); }
    function part(t) { var p = PARTS[0]; PARTS.forEach(function (x) { if (t >= x[0] * BAR - 0.05) p = x; }); return p[1]; }
    function show() {
      var t = at();
      head.style.left = (t / LONG * 100) + '%'; range.value = t; range.setAttribute('aria-valuetext', clock(t) + ', ' + part(t)); time.textContent = clock(t) + ' / ' + clock(LONG);
    }
    function look() { box.classList.toggle('on', on); go.setAttribute('aria-label', (on ? 'Pause' : 'Play') + ' BREAK TECHNO'); }
    function halt() { playing.forEach(function (s) { s.onended = null; try { s.stop(); } catch (e) {} }); playing = []; }
    function stop() { if (on) from = at(); on = wanted = false; halt(); look(); show(); }
    function start() {
      halt(); if (from >= LONG - 0.1) from = 0;
      began = ctx.currentTime + 0.05; on = true; look(); quiet(me);
      playing = tracks.map(function (t) { var s = ctx.createBufferSource(); s.buffer = t.buffer; s.connect(t.gain); s.start(began, from); return s; });
      requestAnimationFrame(tick);
    }
    function tick() { if (!on) return; if (at() >= LONG) { stop(); from = 0; show(); return; } show(); requestAnimationFrame(tick); }
    function load() {
      busy = true; box.classList.add('loading'); say.textContent = 'Loading the four tracks…';
      var gains = mutes.map(function (m) { var g = ctx.createGain(); g.gain.value = m.getAttribute('aria-pressed') === 'true' ? 0 : 1; g.connect(ctx.destination); return g; });
      return Promise.all(gains.map(function (g, i) {
        return fetch('assets/song/break-in-' + (i + 1) + '.mp3').then(function (r) { if (!r.ok) throw new Error('HTTP ' + r.status); return r.arrayBuffer(); })
          .then(function (b) { return new Promise(function (yes, no) { ctx.decodeAudioData(b, yes, no); }); }).then(function (b) { return { buffer: b, gain: g }; });
      })).then(function (t) { tracks = t; say.textContent = said; })
        .catch(function (e) { console.error('MAGPIE:', e); wanted = false; say.innerHTML = 'The tracks didn’t load. <a href="docs/audio/rave-whole-song.mp3" style="color:inherit">Listen to the whole song</a> instead.'; })
        .then(function () { busy = false; box.classList.remove('loading'); });
    }
    var me = { get paused() { return !on; }, pause: stop };
    clips.push(me);

    go.addEventListener('click', function () {
      if (on) { stop(); return; }
      if (busy) { wanted = !wanted; return; }
      if (!ctx) {
        try { if (navigator.audioSession) navigator.audioSession.type = 'playback'; } catch (e) {}  // or an iPhone's silent switch mutes it
        ctx = new (window.AudioContext || window.webkitAudioContext)();
      }
      ctx.resume(); wanted = true;
      if (tracks) start(); else load().then(function () { if (tracks && wanted) start(); });
    });
    mutes.forEach(function (m, i) {
      m.addEventListener('click', function () {
        var off = m.getAttribute('aria-pressed') !== 'true';
        m.setAttribute('aria-pressed', off ? 'true' : 'false');
        if (tracks) tracks[i].gain.gain.setTargetAtTime(off ? 0 : 1, ctx.currentTime, 0.012);
      });
    });
    range.max = LONG;
    range.addEventListener('input', function () { from = +range.value; if (on) start(); else show(); });
    range.addEventListener('keydown', function (e) {  // a bar at a time, and a part with Page Up and Down
      var k = { ArrowRight: BAR, ArrowUp: BAR, ArrowLeft: -BAR, ArrowDown: -BAR, PageUp: 8 * BAR, PageDown: -8 * BAR }[e.key];
      if (!k) return;
      e.preventDefault(); from = clamp(at() + k, 0, LONG); if (on) start(); else show();
    });
    show();
  }

  // A link to something that's folded away opens it.
  function openFold() {
    var t = location.hash.length > 1 && document.getElementById(decodeURIComponent(location.hash.slice(1)));
    for (var n = t; n; n = n.parentElement) if (n.tagName === 'DETAILS') n.open = true;
  }

  /* ----------------------------------------------------------- init */
  function attempt(f) { try { f(); } catch (e) { console.error('MAGPIE:', e); } }
  function init() {
    attempt(buildTheme);
    attempt(buildSong);
    attempt(buildSounds);
    attempt(openFold);
    window.addEventListener('hashchange', openFold);
  }
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', init);
  else init();
})();
