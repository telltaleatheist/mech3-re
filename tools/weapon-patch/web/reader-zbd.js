/* MechWarrior 3's reader.zbd (the archive of .zrd files) and the .zrd files in it, read and written in the browser.
 * The formats are the ones mech3ax's unzbd and rezbd read and write (its archive and reader code, EUPL 1.2), written
 * again here: unpacking and packing an unchanged file gives back the very same bytes, and every file but the one
 * edited goes back as it came, its table entry too (only where it starts moves). Nothing is uploaded.
 * test_turret_edit.py runs this file under Node, against unzbd and rezbd. */
(function (root) {
  'use strict';

  var ENTRY = 148;  // a table entry: start, length, name (64), flags, comment (64), file time (8)
  var INT = 1, FLOAT = 2, STRING = 3, LIST = 4;

  function fail(what) { throw new Error(what); }

  function viewOf(bytes) { return new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength); }

  // MechWarrior 3's archive (mech3ax's version one): the files back to back from the start, then a table entry for
  // each, then the version (1) and the count. { entries: [{ name, data, table }], gap }: `table` is the entry's 148
  // bytes as they were, `gap` whatever lies between the last file and the table (none in the game's files).
  function readArchive(bytes) {
    if (bytes.length < 8) fail('This isn\'t a reader.zbd: it\'s too short.');
    var view = viewOf(bytes), version = view.getUint32(bytes.length - 8, true);
    var count = view.getUint32(bytes.length - 4, true);
    if (version !== 1) {
      fail('This isn\'t a MechWarrior 3 reader.zbd (its last bytes aren\'t the archive\'s version, 1' +
        (bytes.length >= 12 && view.getUint32(bytes.length - 12, true) === 2 ? '; it looks like Pirate\'s Moon\'s, which this page doesn\'t edit' : '') + ').');
    }
    var tableStart = bytes.length - 8 - count * ENTRY;
    if (tableStart < 0) fail('This isn\'t a reader.zbd: it says it holds ' + count + ' files, more than fit in it.');
    var entries = [], at = 0;
    for (var i = 0; i < count; i++) {
      var e = tableStart + i * ENTRY, start = view.getUint32(e, true), len = view.getUint32(e + 4, true);
      if (start !== at || len === 0 || start + len > tableStart) {
        fail('This isn\'t a reader.zbd that unzbd reads: file ' + (i + 1) + ' of ' + count + ' isn\'t where the list says.');
      }
      var name = '';
      for (var k = e + 8; k < e + 72 && bytes[k] !== 0; k++) name += String.fromCharCode(bytes[k]);
      entries.push({ name: name, data: bytes.slice(start, start + len), table: bytes.slice(e, e + ENTRY) });
      at = start + len;
    }
    return { entries: entries, gap: bytes.slice(at, tableStart) };
  }

  function writeArchive(archive) {
    var size = archive.gap.length + 8;
    archive.entries.forEach(function (e) { size += e.data.length + ENTRY; });
    var out = new Uint8Array(size), view = viewOf(out), at = 0;
    archive.entries.forEach(function (e) { out.set(e.data, at); at += e.data.length; });
    out.set(archive.gap, at);
    at += archive.gap.length;
    var start = 0;
    archive.entries.forEach(function (e) {
      out.set(e.table, at);
      view.setUint32(at, start, true);
      view.setUint32(at + 4, e.data.length, true);
      start += e.data.length;
      at += ENTRY;
    });
    view.setUint32(at, 1, true);
    view.setUint32(at + 4, archive.entries.length, true);
    return out;
  }

  // A .zrd: one value, each a type then its data: 1 a whole number (32 bits), 2 a number with a point (32 bits),
  // 3 text (its length, then ASCII), 4 a list (its count plus one, then the items). As values: { t: 1 or 2, v: number },
  // { t: 3, s: text }, { t: 4, items: [...] }.
  function readZrd(bytes) {
    var view = viewOf(bytes), at = 0;
    function need(n) { if (at + n > bytes.length) fail('the file ends in the middle of a value (at byte ' + at + ')'); }
    function u32() { need(4); var v = view.getUint32(at, true); at += 4; return v; }
    function value() {
      var where = at, t = u32();
      if (t === INT) { need(4); var i = view.getInt32(at, true); at += 4; return { t: INT, v: i }; }
      if (t === FLOAT) {
        need(4);
        var f = view.getFloat32(at, true);
        if (!isFinite(f)) fail('a number at byte ' + at + ' isn\'t a finite number');
        at += 4;
        return { t: FLOAT, v: f };
      }
      if (t === STRING) {
        var n = u32(), s = '';
        need(n);
        for (var k = 0; k < n; k++) {
          if (bytes[at + k] > 0x7f) fail('the text at byte ' + (at - 4) + ' isn\'t ASCII');
          s += String.fromCharCode(bytes[at + k]);
        }
        at += n;
        return { t: STRING, s: s };
      }
      if (t === LIST) {
        var c = u32(), items = [];
        if (c === 0) fail('a list at byte ' + where + ' has a count of 0 (it is always one more than its items)');
        for (var j = 1; j < c; j++) items.push(value());
        return { t: LIST, items: items };
      }
      return fail('byte ' + where + ' holds ' + t + ' where a value\'s type (1 to 4) goes');
    }
    var v = value();
    if (at !== bytes.length) fail('there are ' + (bytes.length - at) + ' bytes after its last value');
    return v;
  }

  function writeZrd(value) {
    var out = new Uint8Array(1024), at = 0;
    function room(n) {
      if (at + n <= out.length) return;
      var bigger = new Uint8Array(Math.max(out.length * 2, at + n));
      bigger.set(out);
      out = bigger;
    }
    function u32(n) { room(4); viewOf(out).setUint32(at, n, true); at += 4; }
    function put(v) {
      if (v.t === INT) { u32(INT); room(4); viewOf(out).setInt32(at, v.v, true); at += 4; } else if (v.t === FLOAT) {
        u32(FLOAT); room(4); viewOf(out).setFloat32(at, v.v, true); at += 4;
      } else if (v.t === STRING) {
        if (!/^[\x00-\x7f]*$/.test(v.s)) fail('"' + v.s + '" isn\'t ASCII');
        u32(STRING); u32(v.s.length); room(v.s.length);
        for (var k = 0; k < v.s.length; k++) out[at + k] = v.s.charCodeAt(k);
        at += v.s.length;
      } else if (v.t === LIST) {
        u32(LIST); u32(v.items.length + 1);
        v.items.forEach(put);
      } else fail('not a reader value');
    }
    put(value);
    return out.slice(0, at);
  }

  // A number as serde_json writes an f64 (ryu): 15.0, 0.20000000298023224, 1e-7, 1.5e20.
  function numberText(x) {
    if (x === 0) return 1 / x < 0 ? '-0.0' : '0.0';
    var m = /^(-?)(\d)(?:\.(\d+))?e([+-]\d+)$/.exec(x.toExponential());
    var sign = m[1], digits = m[2] + (m[3] || ''), kk = parseInt(m[4], 10) + 1, k = kk - digits.length;
    if (k >= 0 && kk <= 16) return sign + digits + new Array(k + 1).join('0') + '.0';
    if (kk > 0 && kk <= 16) return sign + digits.slice(0, kk) + '.' + digits.slice(kk);
    if (kk > -5 && kk <= 0) return sign + '0.' + new Array(1 - kk).join('0') + digits;
    return sign + digits[0] + (digits.length > 1 ? '.' + digits.slice(1) : '') + 'e' + (kk - 1);
  }

  // The JSON text unzbd writes for a .zrd (serde_json's pretty form; an empty list is null).
  function zrdJson(value) {
    function text(v, ind) {
      if (v.t === INT) return String(v.v);
      if (v.t === FLOAT) return numberText(v.v);
      if (v.t === STRING) return JSON.stringify(v.s);
      if (!v.items.length) return 'null';
      var inner = ind + '  ';
      return '[\n' + v.items.map(function (x) { return inner + text(x, inner); }).join(',\n') + '\n' + ind + ']';
    }
    return text(value, '');
  }

  var api = { readArchive: readArchive, writeArchive: writeArchive, readZrd: readZrd, writeZrd: writeZrd,
              zrdJson: zrdJson, numberText: numberText, INT: INT, FLOAT: FLOAT, STRING: STRING, LIST: LIST };
  if (typeof module !== 'undefined' && module.exports) { module.exports = api; return; }
  root.ReaderZbd = api;
})(typeof self !== 'undefined' ? self : typeof window !== 'undefined' ? window : globalThis);
