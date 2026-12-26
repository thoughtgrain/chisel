/* MAGPIE's homepage: the tables and the device library come from docs/data/magpie-map.json,
   the same file the firmware and the docs are generated from. */
(function () {
  'use strict';
  var MAP;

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

  /* The pads behind the title: four tracks, in the pads' own colours and three brightnesses. */
  function renderHero() {
    var g = document.getElementById('hero-grid');
    if (!g) return;
    var c = ['#56B4E9', '#F0E442', '#009E73', '#CC79A7'], look = 'full ring dim ring ring full ring dim dim ring full ring ring dim ring full'.split(' ');
    look.forEach(function (k, i) {
      var s = el('span'), col = c[i % 4];
      s.setAttribute('style', k === 'full' ? 'background:' + col : k === 'ring' ? 'background:var(--pad-dark);box-shadow:inset 0 0 0 3px ' + col : 'background:var(--pad-dark);outline:2px dashed #6A6862;outline-offset:-4px');
      g.appendChild(s);
    });
  }

  function renderLabels() {
    var body = document.getElementById('label-rows');
    body.textContent = '';
    MAP.labels.forEach(function (l) {
      body.appendChild(el('tr', null, [
        el('th', { scope: 'row' }, [el('span', { class: 'lbl', text: l.label })]),
        el('td', null, [l.shift ? el('span', { class: 'lbl sh', text: l.shift }) : '—']),
        el('td', null, [l.magpie + (l.shiftMagpie ? '. SHIFT: ' + l.shiftMagpie : '')]),
        el('td', { text: l.s4 })
      ]));
    });
    var ps = document.getElementById('padshift-rows');
    ps.textContent = '';
    MAP.padShift.forEach(function (p) {
      ps.appendChild(el('tr', null, [el('th', { scope: 'row', text: String(p.pad) }), el('td', null, [el('span', { class: 'lbl', text: p.label })]), el('td', { text: p.magpie })]));
    });
  }

  /* On a phone each row is a card, with the column's name beside each value. Styling a table that
     way makes some browsers forget it's a table, so its roles are written out for screen readers. */
  function nameCells() {
    document.querySelectorAll('.table-box table').forEach(function (t) {
      var heads = [].map.call(t.querySelectorAll('thead th'), function (h) { h.setAttribute('role', 'columnheader'); return h.textContent; });
      t.setAttribute('role', 'table');
      t.querySelectorAll('thead, tbody').forEach(function (g) { g.setAttribute('role', 'rowgroup'); });
      t.querySelectorAll('tr').forEach(function (r) { r.setAttribute('role', 'row'); });
      t.querySelectorAll('tbody tr').forEach(function (r) {
        [].forEach.call(r.children, function (c, i) { c.setAttribute('role', c.tagName === 'TH' ? 'rowheader' : 'cell'); c.setAttribute('data-h', heads[i] || ''); });
      });
    });
  }

  /* ------------------------------------------------- device library */
  // Sources first, then the core effects, then the insert library by group.
  function renderLibrary() {
    var host = document.getElementById('library');
    if (!host) return;
    host.textContent = '';
    function group(title, list) {
      var ul = el('ul');
      list.forEach(function (d) {
        ul.appendChild(el('li', null, [el('b', { text: d.name }), el('span', { class: 'w', text: d.what.split('. ')[0].replace(/\.$/, '') + '.' })]));
      });
      host.appendChild(el('section', { class: 'lib-group', 'aria-label': title }, [el('h4', { text: title + ' · ' + list.length }), ul]));
    }
    group('Sources', MAP.devices.filter(function (d) { return d.slot === 'source' && d.id !== 'empty'; }));
    group('The first four effects', MAP.devices.filter(function (d) { return d.slot !== 'source'; }));
    var groups = [];
    MAP.effects.forEach(function (e) { if (groups.indexOf(e.group) === -1) groups.push(e.group); });
    groups.forEach(function (g) { group(g, MAP.effects.filter(function (e) { return e.group === g; })); });
    var n = document.getElementById('fx-count');
    if (n) n.textContent = String(MAP.effects.length);
  }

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

  /* ------------------------------------------------------- APX demo */

  function buildApx() {
    var range = document.getElementById('apx-range'), out = document.getElementById('apx-out');
    var list = document.getElementById('apx-stages'), now = document.getElementById('apx-now');
    var target = 'lattice';
    function draw() {
      var v = +range.value;
      out.textContent = v;
      list.textContent = '';
      var parts = [];
      MAP.apx.stages.forEach(function (s) {
        var amt = clamp((v - s.from) / (s.to - s.from), 0, 1), pct = Math.round(amt * 100);
        var li = el('li', amt ? null : { class: 'off' }, [el('b', { text: s.name }), el('i', { style: '--v:' + pct + '%', 'aria-hidden': 'true' }), el('span', { text: s[target] })]);
        list.appendChild(li);
        if (amt) parts.push(s.name.toLowerCase() + (pct < 100 ? ' at ' + pct + '%' : ''));
      });
      now.textContent = 'APX ' + v + ' on ' + (target === 'lattice' ? 'LATTICE, WAVETABLE and SWARM' : 'STRIKE') + ': ' + (parts.length ? parts.join(', ') : 'clean') + '.';
      range.setAttribute('aria-valuetext', v + ', ' + (parts.length ? parts.join(', ') : 'clean'));
    }
    range.addEventListener('input', draw);
    Array.prototype.forEach.call(document.querySelectorAll('[data-apx]'), function (b) {
      b.addEventListener('click', function () {
        target = b.getAttribute('data-apx');
        Array.prototype.forEach.call(document.querySelectorAll('[data-apx]'), function (x) { x.setAttribute('aria-pressed', x === b ? 'true' : 'false'); });
        draw();
      });
    });
    draw();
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

  // A link to something that's folded away opens it.
  function openFold() {
    var t = location.hash.length > 1 && document.getElementById(decodeURIComponent(location.hash.slice(1)));
    for (var n = t; n; n = n.parentElement) if (n.tagName === 'DETAILS') n.open = true;
  }

  /* ----------------------------------------------------------- init */
  function attempt(f) { try { f(); } catch (e) { console.error('MAGPIE:', e); } }
  function init() {
    attempt(buildTheme);
    attempt(renderHero);
    attempt(buildSounds);
    attempt(openFold);
    window.addEventListener('hashchange', openFold);
    fetch('docs/data/magpie-map.json', { cache: 'no-cache' })
      .then(function (r) { if (!r.ok) throw new Error('HTTP ' + r.status); return r.json(); })
      .then(function (json) { MAP = json; [renderLabels, nameCells, buildApx, renderLibrary].forEach(attempt); })
      .catch(function (e) { console.error('MAGPIE: could not load the map. If you opened this file straight from disk, serve the folder instead (python3 -m http.server).', e); });
  }
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', init);
  else init();
})();
