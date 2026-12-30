/* A world's gamez.zbd to the five JSON files unzbd writes, and back, in the browser (and mechlib.zbd, the mechs'
 * models, to unzbd's files and back: mechlibUnpack, mechlibPack): mech3ax's own reader and writer
 * (the same read_gamez and write_gamez unzbd and rezbd call), compiled to WebAssembly (mech3ax-gamez.wasm, built by
 * ../wasm/build.sh from the mech3ax fork). Nothing is uploaded: the file is read, unpacked and packed on this page.
 * mech3ax is by the MechWarrior 3 modding community, under the EUPL 1.2. test_gamez_zbd.py runs this file under Node. */
(function (root) {
  'use strict';

  var FILES = ['metadata.json', 'textures.json', 'materials.json', 'models.json', 'nodes.json'];

  // An earlier version of the page could leave a model that no node uses, which mech3ax won't read (the game does): its
  // count of nodes, +0x0c of its 0x60 bytes, is made 1. Free slots are 0x5c zero bytes. docs/gamez.md, 3.
  function mendModels(bytes) {
    var v = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength), out = null;
    if (bytes.length < 0x24 || v.getUint32(0, true) !== 0x02971222) return bytes;
    var at = v.getUint32(0x14, true), size = at + 12 <= bytes.length ? v.getInt32(at, true) : 0;
    for (var i = 0, p = at + 12; i < size && p + 0x60 <= bytes.length; i++, p += 0x60) {
      if (v.getInt32(p + 0x0c, true) !== 0) continue;
      if (!bytes.subarray(p, p + 0x5c).some(function (b) { return b !== 0; })) continue;
      out = out || new Uint8Array(bytes);
      out[p + 0x0c] = 1;
    }
    return out || bytes;
  }

  // A promise of { unpack(bytes) -> { 'metadata.json': text, ... }, pack(files) -> bytes }, from the .wasm's bytes.
  // Each call throws an Error with mech3ax's message when the file isn't one it takes.
  function load(wasmBytes) {
    return WebAssembly.instantiate(wasmBytes, {}).then(function (m) {
      var x = m.instance.exports, enc = new TextEncoder(), dec = new TextDecoder('utf-8');

      function mem() { return new Uint8Array(x.memory.buffer); }  // the memory can grow: look it up each time
      function put(bytes) {
        var p = x.alloc(bytes.length);
        mem().set(bytes, p);
        return p;
      }
      function message() { return dec.decode(mem().slice(x.err_ptr(), x.err_ptr() + x.err_len())); }
      function out(i) { return mem().slice(x.out_ptr(i), x.out_ptr(i) + x.out_len(i)); }

      return {
        unpack: function (bytes) {
          bytes = mendModels(bytes);
          var p = put(bytes), r;
          try { r = x.gamez_unpack(p, bytes.length); } finally { x.dealloc(p, bytes.length); }
          if (r !== 0) throw new Error(message());
          var files = {};
          FILES.forEach(function (f, i) { files[f] = dec.decode(out(i)); });
          x.out_free();
          return files;
        },
        pack: function (files) {
          var bufs = FILES.map(function (f) {
            if (typeof files[f] !== 'string') throw new Error(f + ' wasn\'t given.');
            return enc.encode(files[f]);
          });
          var ptrs = bufs.map(put), table = x.alloc(40), view;
          view = new DataView(x.memory.buffer);
          bufs.forEach(function (b, i) {
            view.setUint32(table + 8 * i, ptrs[i], true);
            view.setUint32(table + 8 * i + 4, b.length, true);
          });
          var r;
          try { r = x.gamez_pack(table); } finally {
            x.dealloc(table, 40);
            bufs.forEach(function (b, i) { x.dealloc(ptrs[i], b.length); });
          }
          if (r !== 0) throw new Error(message());
          var bytes = out(0);
          x.out_free();
          return bytes;
        },
        // mechlib.zbd to { 'manifest.json': text, 'materials.json': text, 'mech_<mech>.flt.json': text, ... }, as
        // unzbd's zip holds them.
        mechlibUnpack: function (bytes) {
          var p = put(bytes), r;
          try { r = x.mechlib_unpack(p, bytes.length); } finally { x.dealloc(p, bytes.length); }
          if (r !== 0) throw new Error(message());
          var names = JSON.parse(dec.decode(out(0))), files = {};
          names.forEach(function (f, i) { files[f] = dec.decode(out(i + 1)); });
          x.out_free();
          return files;
        },
        // Those files (the manifest's entries, by unzbd's names) back to mechlib.zbd's bytes.
        mechlibPack: function (files) {
          var names = Object.keys(files), bufs = [];
          names.forEach(function (f) {
            if (typeof files[f] !== 'string') throw new Error(f + ' isn\'t text.');
            bufs.push(enc.encode(f), enc.encode(files[f]));
          });
          var ptrs = bufs.map(put), table = x.alloc(8 * bufs.length), view = new DataView(x.memory.buffer), r;
          bufs.forEach(function (b, i) {
            view.setUint32(table + 8 * i, ptrs[i], true);
            view.setUint32(table + 8 * i + 4, b.length, true);
          });
          try { r = x.mechlib_pack(table, names.length); } finally {
            x.dealloc(table, 8 * bufs.length);
            bufs.forEach(function (b, i) { x.dealloc(ptrs[i], b.length); });
          }
          if (r !== 0) throw new Error(message());
          var bytes = out(0);
          x.out_free();
          return bytes;
        }
      };
    });
  }

  var api = { load: load, FILES: FILES };
  if (typeof module !== 'undefined' && module.exports) { module.exports = api; return; }
  root.GamezZbd = api;
})(typeof self !== 'undefined' ? self : typeof window !== 'undefined' ? window : globalThis);
