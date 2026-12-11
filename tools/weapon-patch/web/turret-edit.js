/* The turret table: the game's zbd/reader.zbd in, each turret of aiTurrets.zrd in a row (health, YAW, PITCH), the
 * same reader.zbd out with only aiTurrets.zrd changed. reader-zbd.js reads and writes the files; the checks are
 * mech-check.js's turret rules (T0 to T5) run on the edited file, plus the table's own (a number in each box, both
 * limits or neither). Nothing is sent anywhere or kept. test_turret_edit.py runs this file under Node and in Chrome. */
(function (root) {
  'use strict';

  var node = typeof module !== 'undefined' && module.exports;
  var R = node ? require('./reader-zbd.js') : root.ReaderZbd;
  var MC = node ? require('./mech-check.js') : root.MechCheck;
  var FILE = 'aiTurrets.zrd';
  var FIELDS = ['health', 'yawLo', 'yawHi', 'pitchLo', 'pitchHi'];
  var NUMBER = /^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$/;
  var LABEL = { health: 'Health', yawLo: 'YAW low', yawHi: 'YAW high', pitchLo: 'PITCH low', pitchHi: 'PITCH high' };

  function isNum(v) { return v && (v.t === R.INT || v.t === R.FLOAT); }
  function str(s) { return { t: R.STRING, s: s }; }
  function list(items) { return { t: R.LIST, items: items }; }
  function flt(x) { return { t: R.FLOAT, v: Math.fround(x) }; }

  function clone(v) { return v.t === R.LIST ? list(v.items.map(clone)) : Object.assign({}, v); }

  // The reader's find (0x5569e0), as mech-check.js's gameFind: depth first, in order. { at: the list holding the key,
  // i: the key's place } or null.
  function find(where, key) {
    for (var i = 0; i < where.items.length; i++) {
      var v = where.items[i];
      if (v.t === R.LIST) {
        var hit = find(v, key);
        if (hit) return hit;
      } else if (v.t === R.STRING && v.s === key) return { at: where, i: i };
    }
    return null;
  }
  function valueOf(hit) { return hit && hit.i + 1 < hit.at.items.length ? hit.at.items[hit.i + 1] : null; }

  // A number as short as it can be written and still read back as the same 32-bit number (0.2, not 0.200000003).
  function show(v) {
    if (v.t === R.INT) return String(v.v);
    for (var p = 1; p < 17; p++) {
      var n = Number(v.v.toPrecision(p));
      if (Math.fround(n) === v.v) return String(n);
    }
    return String(v.v);
  }

  // The zrd text form, for the read-only column: (lists in brackets) as the game's own .zrd source has them.
  function brief(v) {
    if (v.t === R.STRING) return /^[^\s()"]+$/.test(v.s) ? v.s : JSON.stringify(v.s);
    if (v.t !== R.LIST) return show(v);
    return '(' + v.items.map(brief).join(' ') + ')';
  }

  // Where each field lives in a turret's definition: { hit, value } when it is there in the shape the table shows
  // (HEALTH a list starting with a number, YAW and PITCH lists starting with two), { odd: true } when it is there in
  // another shape (the table leaves it alone), or null.
  function slot(def, key) {
    var holder = def;
    if (key !== 'HEALTH') {
      var lim = find(def, 'LIMITS');
      if (!lim) return null;
      holder = valueOf(lim);
      if (!holder || holder.t !== R.LIST) return { odd: true };
    }
    var hit = find(holder, key);
    if (!hit) return null;
    var v = valueOf(hit), n = key === 'HEALTH' ? 1 : 2;
    if (!v || v.t !== R.LIST || v.items.length < n || !v.items.slice(0, n).every(isNum)) return { odd: true };
    return { hit: hit, value: v };
  }

  // TURRET's pairs as the turret loader (0x4a76b0) walks them: a name, then its definition list.
  function turretList(tree) {
    var t = tree.t === R.LIST ? find(tree, 'TURRET') : null, v = valueOf(t);
    return v && v.t === R.LIST ? v : null;
  }

  function rows(tree) {
    var v = turretList(tree), out = [];
    if (!v) return out;
    for (var i = 0; i < v.items.length - 1; i += 2) {
      var name = v.items[i], def = v.items[i + 1];
      if (name.t !== R.STRING || def.t !== R.LIST) continue;
      var row = { name: name.s, at: i + 1, odd: [], cells: {}, weapon: '', rest: brief(def) };
      [['HEALTH', ['health']], ['YAW', ['yawLo', 'yawHi']], ['PITCH', ['pitchLo', 'pitchHi']]].forEach(function (f) {
        var s = slot(def, f[0]);
        f[1].forEach(function (c, k) { row.cells[c] = s && s.value ? show(s.value.items[k]) : ''; });
        if (s && s.odd) row.odd.push(f[0]);
      });
      var w = valueOf(find(def, 'WEAPON')), wn = w && w.t === R.LIST ? valueOf(find(w, 'NAME')) : null;
      if (wn && wn.t === R.LIST && wn.items.length && wn.items[0].t === R.STRING) row.weapon = wn.items[0].s;
      out.push(row);
    }
    return out;
  }

  // The table's own checks on one row's boxes: { cell: message }.
  function boxErrors(cells, odd) {
    var bad = {};
    FIELDS.forEach(function (c) {
      var s = (cells[c] || '').trim();
      if (s && !NUMBER.test(s)) bad[c] = LABEL[c] + ': "' + s + '" isn\'t a number. Write one like 20 or -12.5.';
    });
    if (!bad.health && (cells.health || '').trim() && !(Number(cells.health) > 0)) {
      bad.health = 'Health must be above 0: the game divides the damage a hit does by it.';
    }
    [['yawLo', 'yawHi', 'YAW'], ['pitchLo', 'pitchHi', 'PITCH']].forEach(function (p) {
      var lo = (cells[p[0]] || '').trim(), hi = (cells[p[1]] || '').trim();
      if (!lo !== !hi && !bad[p[0]] && !bad[p[1]]) {
        bad[lo ? p[1] : p[0]] = p[2] + ' takes both limits, low and high, or neither (both boxes empty).';
      }
    });
    if (!bad.yawLo && !bad.yawHi && (cells.yawLo || '').trim() && Number(cells.yawLo) >= Number(cells.yawHi)) {
      bad.yawLo = 'YAW: the low limit must be below the high one. As it is, the turret can face only one way and ' +
        'fires only at a target exactly in line with it.';
    }
    (odd || []).forEach(function (k) {
      var c = k === 'HEALTH' ? ['health'] : k === 'YAW' ? ['yawLo', 'yawHi'] : ['pitchLo', 'pitchHi'];
      c.forEach(function (x) { if ((cells[x] || '').trim()) bad[x] = k + ' isn\'t numbers in this file, so the table leaves it as it is.'; });
    });
    return bad;
  }

  function num(s) { s = (s || '').trim(); return s ? Number(s) : null; }

  function setNum(holder, k, x) {  // the item, unless it already reads as x (so an unchanged box changes no byte)
    var old = holder.items[k];
    if (old.t === R.INT ? old.v === x : old.v === Math.fround(x)) return;
    holder.items[k] = old.t === R.INT && Number.isInteger(x) && x >= -2147483648 && x <= 2147483647 ? { t: R.INT, v: x } : flt(x);
  }

  function removePair(hit) { hit.at.items.splice(hit.i, 2); }

  // One field of one turret to the box's values (numbers, or null for none).
  function put(def, key, xs) {
    var s = slot(def, key);
    if (s && s.odd) return;
    if (s) {
      if (xs === null) {
        removePair(s.hit);
        var lim = find(def, 'LIMITS'), lv = valueOf(lim);
        if (key !== 'HEALTH' && lv && !lv.items.length) removePair(lim);  // an empty LIMITS goes too
      } else xs.forEach(function (x, k) { setNum(s.value, k, x); });
      return;
    }
    if (xs === null) return;
    var pair = [str(key), list(xs.map(flt))];
    if (key === 'HEALTH') { def.items.push.apply(def.items, pair); return; }
    var l = find(def, 'LIMITS');
    if (l) valueOf(l).items.push.apply(valueOf(l).items, pair);
    else def.items.push(str('LIMITS'), list(pair));
  }

  // The tree with each row's boxes applied (rows with a box the table refuses are left as they were).
  function apply(tree, edited) {
    var out = clone(tree), v = turretList(out), byAt = {};
    edited.forEach(function (r) { byAt[r.at] = r; });
    if (!v) return out;
    Object.keys(byAt).forEach(function (at) {
      var r = byAt[at], def = v.items[at];
      if (Object.keys(boxErrors(r.cells, r.odd)).length) return;
      var c = r.cells, h = num(c.health), y = num(c.yawLo), p = num(c.pitchLo);
      put(def, 'HEALTH', h === null ? null : [h]);
      put(def, 'YAW', y === null ? null : [y, num(c.yawHi)]);
      put(def, 'PITCH', p === null ? null : [p, num(c.pitchHi)]);
    });
    return out;
  }

  // Everything to say about the edited table: { rows: { at: [{ code, severity, text, cells }] }, general: [...],
  // errors: count }. The turret rules come from mech-check.js on the edited file, by the turret's name.
  function review(tree, edited) {
    var said = { rows: {}, general: [], errors: 0 };
    function add(at, code, severity, text, cells) {
      if (severity === 'error') said.errors++;
      (at === null ? said.general : (said.rows[at] = said.rows[at] || [])).push({ code: code, severity: severity, text: text, cells: cells || [] });
    }
    edited.forEach(function (r) {
      var bad = boxErrors(r.cells, r.odd);
      Object.keys(bad).forEach(function (c) { add(r.at, 'box', 'error', bad[c], [c]); });
    });
    var text = R.zrdJson(apply(tree, edited)), problems = MC.check({ 'aiTurrets.zrd.json': text }, null, null).problems;
    var named = {};
    edited.forEach(function (r) { (named[r.name] = named[r.name] || []).push(r.at); });
    problems.forEach(function (p) {
      var cells = /^T[123]$/.test(p.code) ? ['pitchLo', 'pitchHi'] : [];
      if (p.code === 'T5') return;  // that PITCH needs the stand-in: said once, above the table
      if (p.where !== null && named[p.where]) named[p.where].forEach(function (at) { add(at, p.code, p.severity, p.text, cells); });
      else add(null, p.code, p.severity, p.text, cells);
    });
    return said;
  }

  function aiTurrets(archive) {
    for (var i = 0; i < archive.entries.length; i++) {
      if (archive.entries[i].name.toLowerCase() === FILE.toLowerCase()) return i;
    }
    return -1;
  }

  // reader.zbd's bytes to { archive, index, tree, rows }, or an Error with a plain message.
  function open(bytes) {
    var archive = R.readArchive(bytes), index = aiTurrets(archive);
    if (index < 0) {
      throw new Error('This reader.zbd has no aiTurrets.zrd. The turrets are in the reader.zbd in the game\'s zbd ' +
        'folder itself, not in a world\'s folder (c1, c2, ...).');
    }
    var tree;
    try { tree = R.readZrd(archive.entries[index].data); } catch (e) {
      throw new Error('aiTurrets.zrd in this reader.zbd can\'t be read: ' + e.message + '.');
    }
    var r = rows(tree);
    if (!r.length) throw new Error('aiTurrets.zrd in this reader.zbd holds no turrets (no TURRET list of names and definitions).');
    return { archive: archive, index: index, tree: tree, rows: r };
  }

  // The whole reader.zbd with the edited rows, every other file as it came.
  function save(opened, edited) {
    var entries = opened.archive.entries.slice(), was = entries[opened.index];
    entries[opened.index] = { name: was.name, table: was.table, data: R.writeZrd(apply(opened.tree, edited)) };
    return R.writeArchive({ entries: entries, gap: opened.archive.gap });
  }

  function changed(a, b) { return FIELDS.some(function (c) { return (a.cells[c] || '').trim() !== (b.cells[c] || '').trim(); }); }

  var api = { open: open, save: save, rows: rows, apply: apply, review: review, boxErrors: boxErrors, show: show,
              find: find, FIELDS: FIELDS };
  if (node) { module.exports = api; return; }
  root.TurretEdit = api;
  if (typeof document === 'undefined') return;

  // ---- the page ----

  function el(tag, cls, text) {
    var e = document.createElement(tag);
    if (cls) e.className = cls;
    if (text !== undefined) e.textContent = text;
    return e;
  }

  function download(name, bytes) {
    var url = URL.createObjectURL(new Blob([bytes], { type: 'application/octet-stream' }));
    var a = el('a');
    a.href = url; a.download = name;
    document.body.appendChild(a);
    a.click();
    a.remove();
    setTimeout(function () { URL.revokeObjectURL(url); }, 10000);
  }

  var HEADS = [['Turret', 'The name in aiTurrets.zrd. It applies to every turret whose name starts with it (tur_srm is tur_srm01 to tur_srm08), in every mission.'],
    ['Weapon', 'What it fires (read only).'],
    ['Health', 'How much damage destroys it. Empty: none set, and the game uses 1.'],
    ['YAW low', 'How far it turns side to side, in degrees from where it faces: the lowest angle. Empty (both): all the way round.'],
    ['YAW high', 'The highest angle it turns to, side to side.'],
    ['PITCH low', 'How far it aims down, in degrees: -90 is straight down, 0 level. Empty (both): no limit, straight down to straight up.'],
    ['PITCH high', 'How far it aims up: 90 is straight up.'],
    ['All settings', 'The turret\'s whole entry, as the file has it, with lists in brackets (read only).']];

  function start(box) {
    var opened = null, edited = [], said = '', busy = false, fileName = 'reader.zbd';
    box.classList.add('wcheck');
    box.textContent = '';
    var input = el('input');
    input.type = 'file'; input.accept = '.zbd'; input.id = 'te-file'; input.className = 'wc-input';
    var drop = el('label', 'wc-drop');
    drop.htmlFor = input.id;
    drop.appendChild(el('span', 'wc-name display', 'reader.zbd'));
    drop.appendChild(el('span', 'wc-what', 'From the game\'s zbd folder (the one in zbd itself, not in a world\'s folder). Keep a copy of the original.'));
    var status = el('span', 'wc-status', 'Drop it here, or click to choose');
    drop.appendChild(status);
    var card = el('div', 'wc-slot');
    card.appendChild(input);
    card.appendChild(drop);
    box.appendChild(card);
    var work = el('div', 'te-work');
    box.appendChild(work);
    box.appendChild(el('p', 'wc-private', 'Your file stays in your browser: nothing is uploaded or kept.'));

    input.addEventListener('change', function () { if (input.files.length) take(input.files[0]); input.value = ''; });
    ['dragenter', 'dragover'].forEach(function (t) { box.addEventListener(t, function (e) { e.preventDefault(); card.classList.add('wc-over'); }); });
    ['dragleave', 'drop'].forEach(function (t) { box.addEventListener(t, function () { card.classList.remove('wc-over'); }); });
    box.addEventListener('drop', function (e) {
      e.preventDefault();
      var f = Array.prototype.filter.call(e.dataTransfer.files, function (x) { return /\.zbd$/i.test(x.name); })[0];
      if (f) take(f);
    });

    function take(f) {
      busy = true; said = ''; opened = null;
      render();
      f.arrayBuffer().then(function (buf) {
        try {
          opened = open(new Uint8Array(buf));
          fileName = f.name;
        } catch (e) { said = f.name + ': ' + (e.message || e); }
        busy = false;
        reset();
      }, function () { busy = false; said = 'Couldn\'t read ' + f.name; render(); });
    }

    function reset() {  // the boxes as the file has them
      edited = opened ? opened.rows.map(function (r) { return { name: r.name, at: r.at, odd: r.odd, cells: Object.assign({}, r.cells) }; }) : [];
      render();
    }

    var ui = null;
    function render() {
      card.classList.toggle('wc-has', !!opened);
      status.textContent = said || (opened ? fileName + ': ' + opened.rows.length + ' turrets. Drop another to start again.' : 'Drop it here, or click to choose');
      work.textContent = '';
      ui = null;
      if (busy) { work.appendChild(el('p', 'wc-hint', 'Reading…')); return; }
      if (!opened) return;
      var legend = el('ul', 'wc-notes te-legend');
      ['Change the numbers in the boxes; each is checked as you type. Angles are in degrees.',
        'Health: how much damage destroys the turret. Empty: the game uses 1.',
        'YAW low and high: how far it turns side to side, from where it faces. Both empty: all the way round.',
        'PITCH low and high: how far it aims down and up, from -90 (straight down) through 0 (level) to 90 (straight up). ' +
          'Both empty: no limit. The original game ignores PITCH: it needs the weapons patch\'s stand-in IFORCE2.dll, or ' +
          'this rebuild with turretpitch=1 in mw3.cfg.',
        'A turret\'s row applies to every turret whose name starts with it (tur_srm is tur_srm01 to tur_srm08), in every mission.'
      ].forEach(function (t) { legend.appendChild(el('li', '', t)); });
      work.appendChild(legend);
      var general = el('div', 'te-general');
      work.appendChild(general);
      var scroll = el('div', 'te-scroll'), table = el('table', 'te-table'), head = el('tr');
      HEADS.forEach(function (h) { var th = el('th', '', h[0]); th.title = h[1]; head.appendChild(th); });
      var thead = el('thead'); thead.appendChild(head); table.appendChild(thead);
      var tbody = el('tbody');
      table.appendChild(tbody);
      scroll.appendChild(table);
      work.appendChild(scroll);
      var inputs = {}, trs = {}, notes = {};
      edited.forEach(function (r, k) {
        var tr = el('tr'), orig = opened.rows[k];
        tr.appendChild(el('td', 'te-name', r.name));
        tr.appendChild(el('td', 'te-weapon', orig.weapon || 'none'));
        inputs[r.at] = {};
        FIELDS.forEach(function (c) {
          var td = el('td'), inp = el('input', 'te-box');
          inp.type = 'text'; inp.inputMode = 'decimal'; inp.value = r.cells[c]; inp.id = 'te-' + r.at + '-' + c;
          inp.setAttribute('aria-label', r.name + ' ' + LABEL[c]);
          inp.addEventListener('input', function () { r.cells[c] = inp.value; refresh(); });
          td.appendChild(inp);
          tr.appendChild(td);
          inputs[r.at][c] = inp;
        });
        var rest = el('td', 'te-rest'), d = el('details'), s = el('summary', '', 'show');
        d.appendChild(s);
        d.appendChild(el('div', 'te-brief', orig.rest));
        rest.appendChild(d);
        tr.appendChild(rest);
        tbody.appendChild(tr);
        var noteRow = el('tr', 'te-notes'), td2 = el('td');
        td2.colSpan = HEADS.length;
        noteRow.appendChild(td2);
        tbody.appendChild(noteRow);
        trs[r.at] = tr; notes[r.at] = td2;
      });
      var summary = el('p', 'wc-p te-summary', '');
      work.appendChild(summary);
      var bar = el('div', 'wc-bar'), note = el('p', 'wc-hint', '');
      var dl = el('button', 'wc-btn', 'Download reader.zbd'), undo = el('button', 'wc-btn', 'Undo all changes'),
        again = el('button', 'wc-btn', 'Start over');
      [dl, undo, again].forEach(function (b) { b.type = 'button'; bar.appendChild(b); });
      work.appendChild(bar);
      work.appendChild(note);
      dl.addEventListener('click', function () {
        try {
          download('reader.zbd', save(opened, edited));
          note.textContent = 'Saved as reader.zbd. Put it in the game\'s zbd folder in place of the old one (keep the ' +
            'original, renamed, to go back). Every other file in it is exactly as it was.';
        } catch (e) { note.textContent = 'Couldn\'t write reader.zbd: ' + (e.message || e); }
      });
      undo.addEventListener('click', reset);
      again.addEventListener('click', function () { opened = null; said = ''; edited = []; render(); });
      ui = { inputs: inputs, trs: trs, notes: notes, general: general, summary: summary, dl: dl, note: note };
      refresh();
    }

    function refresh() {  // the marks and messages for the boxes as they are now
      if (!ui) return;
      var r = review(opened.tree, edited), count = 0;
      ui.general.textContent = '';
      r.general.forEach(function (m) { ui.general.appendChild(el('p', 'wc-p te-msg te-' + m.severity, m.text)); });
      edited.forEach(function (row, k) {
        var orig = opened.rows[k], mine = r.rows[row.at] || [], marked = {};
        mine.forEach(function (m) { if (m.severity === 'error') m.cells.forEach(function (c) { marked[c] = true; }); });
        FIELDS.forEach(function (c) {
          var inp = ui.inputs[row.at][c];
          inp.classList.toggle('te-bad', !!marked[c]);
          inp.classList.toggle('te-changed', (row.cells[c] || '').trim() !== orig.cells[c]);
        });
        if (changed(row, orig)) count++;
        ui.trs[row.at].classList.toggle('te-edited', changed(row, orig));
        var td = ui.notes[row.at];
        td.textContent = '';
        td.parentNode.hidden = !mine.length;
        mine.forEach(function (m) { td.appendChild(el('div', 'te-msg te-' + m.severity, m.text)); });
      });
      ui.dl.disabled = r.errors > 0;
      ui.note.textContent = '';
      ui.summary.textContent = r.errors ? r.errors + ' problem' + (r.errors === 1 ? '' : 's') + ' (the boxes marked in red) to fix before you can download.' :
        count ? count + ' turret' + (count === 1 ? '' : 's') + ' changed. Download gives reader.zbd with only aiTurrets.zrd changed.' :
          'No changes yet: the download would be the very same file.';
      ui.summary.classList.toggle('te-blocked', r.errors > 0);
    }

    render();
  }

  function boot() {
    var box = document.getElementById('turret-edit');
    if (box) start(box);
  }
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', boot);
  else boot();
})(typeof self !== 'undefined' ? self : typeof window !== 'undefined' ? window : globalThis);
