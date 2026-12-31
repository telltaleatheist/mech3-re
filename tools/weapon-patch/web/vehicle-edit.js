/* A new vehicle made from one the game has: a copy of its model and its animations in one world, and its entry in
 * vehicle.zrd, under a new name with its own health, shown name and weapon. The same code as ../edit_vehicle.py, held to
 * the same output by test_vehicle_edit.py; gamez-edit.js does the model, reader-zbd.js the .zrd files, and anim.zbd is
 * read and written here (docs/anim.md). Everything is checked first; a refusal changes nothing. Nothing is uploaded.
 * docs/vehicles.md (A new vehicle) has the reasons. */
(function (root) {
  'use strict';

  var node = typeof module !== 'undefined' && module.exports;
  var G = node ? require('./gamez-edit.js') : root.GamezEdit;
  var R = node ? require('./reader-zbd.js') : root.ReaderZbd;
  var EditError = G.EditError;

  var NAME_MAX = 16;  // the exe's 20 bytes for a vehicle's whole name, less "_01" and the zero (0x0049fb90)
  var WEAPON_ROOM = 20;  // the exe's buffer for the weapon's name (0x004af2a0)
  var SPECIAL = { mobilehq: 'the game has its own code for the mobile field base, which a copy wouldn\'t get',
                  stealth: 'it has no model' };
  var MECHS = ['annihilator', 'avatar', 'blackhawk', 'bushwacker', 'cauldron', 'champion', 'daishi', 'elemental',
               'firefly', 'madcat', 'orion', 'owens', 'puma', 'shadowcat', 'strider', 'sunder', 'supernova', 'thor',
               'vulture'];
  // The parts whose names other animations look for in the whole world, newest node first (0x00509640).
  var PARTS = ['destroyed', 'dbase', 'part01', 'part02', 'part03', 'part04', 'part05'];

  // anim.zbd (docs/anim.md): a definition's lists, as (the count's offset in it, an item's size).
  var ANIM_MAGIC = 0x08170616, ANIM_VERSION = 39, DEF = 0x13c, SEQ = 0x40;
  var LISTS = [[0x109, 0x60], [0x10a, 0x28], [0x10b, 0x2c], [0x10c, 0x2c], [0x10d, 0x2c], [0x10e, 0x24], [0x10f, 0x24],
               [0x110, 0x30], [0x112, 0x48]];
  var ANIM_NAME = 0x00, ANIM_NODE = 0x20, ANIM_ROOT = 0x44, ANIM_NAMES = 32;

  function own(o, k) { return Object.prototype.hasOwnProperty.call(o, k); }
  function has(a, x) { return a.indexOf(x) >= 0; }
  function starts(s, t) { return s.lastIndexOf(t, 0) === 0; }
  function viewOf(b) { return new DataView(b.buffer, b.byteOffset, b.byteLength); }
  function live(n) { return G.clsOf(n) !== 'Empty'; }
  function join(parts) {
    var n = 0, out, at = 0;
    parts.forEach(function (p) { n += p.length; });
    out = new Uint8Array(n);
    parts.forEach(function (p) { out.set(p, at); at += p.length; });
    return out;
  }
  function same(a, b) {
    if (a.length !== b.length) return false;
    for (var i = 0; i < a.length; i++) if (a[i] !== b[i]) return false;
    return true;
  }

  // ---- anim.zbd ----

  function textAt(b, at) {
    var s = '';
    for (var i = at; i < at + ANIM_NAMES && b[i] !== 0; i++) s += String.fromCharCode(b[i]);
    return s;
  }

  // { head, defs, tail }: the bytes before the definitions, each definition's own bytes, the bytes after.
  function readAnim(b) {
    var v = viewOf(b), short = new EditError('This anim.zbd is cut short.');
    if (b.length < 12 || v.getUint32(0, true) !== ANIM_MAGIC) throw new EditError('This isn\'t an anim.zbd.');
    if (v.getUint32(4, true) !== ANIM_VERSION) {
      throw new EditError('This isn\'t MechWarrior 3\'s anim.zbd (another version of the file).');
    }
    var at = 12 + v.getUint32(8, true) * 0x54 + 0x44;
    if (at > b.length) throw short;
    var head = b.slice(0, at), defs = [], n = v.getInt16(at - 0x3a, true);
    for (var i = 0; i < n; i++) {
      var start = at;
      at += DEF;
      if (at > b.length) throw short;
      LISTS.forEach(function (l) { at += b[start + l[0]] * l[1]; });
      for (var q = 0; q < 1 + b[start + 0x108]; q++) {
        if (at + SEQ > b.length) throw short;
        at += SEQ + Math.max(v.getInt32(at + 0x3c, true), 0);
      }
      if (at > b.length) throw short;
      defs.push(b.slice(start, at));
    }
    return { head: head, defs: defs, tail: b.slice(at) };
  }

  function writeAnim(a) {
    var head = a.head.slice();
    viewOf(head).setInt16(head.length - 0x3a, a.defs.length, true);
    return join([head].concat(a.defs, [a.tail]));
  }

  // A definition with its name, node, root and the parts it lists renamed by `names`. Its pointers stay: the load
  // replaces every one (0x0050a0e0).
  function copyDef(d, names) {
    var out = d.slice(), at = DEF;
    function rename(where, table) {
      var n = textAt(out, where);
      if (!own(table, n)) return;
      for (var k = 0; k < ANIM_NAMES; k++) out[where + k] = k < table[n].length ? table[n].charCodeAt(k) : 0;
    }
    rename(ANIM_NAME, names.anims);
    rename(ANIM_NODE, names.nodes);
    rename(ANIM_ROOT, names.nodes);
    LISTS.slice(0, 2).forEach(function (l) {
      for (var k = 0; k < d[l[0]]; k++) { rename(at, names.nodes); at += l[1]; }
    });
    return out;
  }

  // ---- the .zrd files ----

  function str(s) { return { t: R.STRING, s: s }; }
  function list(items) { return { t: R.LIST, items: items }; }
  function flt(x) { return { t: R.FLOAT, v: Math.fround(x) }; }
  function isList(v) { return !!v && v.t === R.LIST; }
  function isStr(v, s) { return !!v && v.t === R.STRING && (s === undefined || v.s === s); }
  function clone(v) { return isList(v) ? list(v.items.map(clone)) : Object.assign({}, v); }

  function pairs(tree) {  // vehicle.zrd's list of names, each with its list
    var v = isList(tree) && isList(tree.items[0]) ? tree.items[0] : tree;
    return isList(v) ? v.items : [];
  }
  function valueOf(items, key) {
    for (var i = 0; i < items.length - 1; i++) if (isStr(items[i], key)) return items[i + 1];
    return null;
  }
  // The reader's find (0x005569e0): depth first, in order; the value after the key, or null.
  function find(tree, key) {
    for (var i = 0; i < tree.items.length; i++) {
      var v = tree.items[i];
      if (isList(v)) {
        var got = find(v, key);
        if (got) return got;
      } else if (isStr(v, key)) return tree.items[i + 1] || null;
    }
    return null;
  }
  function hasWord(tree, word) {
    return tree.items.some(function (v) { return isList(v) ? hasWord(v, word) : isStr(v, word); });
  }

  // { archive, trees: { name: tree } } of the game's zbd/reader.zbd.
  function openReader(b) {
    var archive, trees = {};
    try {
      archive = R.readArchive(b);
      ['vehicle.zrd', 'weapons.zrd', 'aiTurrets.zrd'].forEach(function (n) {
        archive.entries.forEach(function (e) { if (e.name.toLowerCase() === n.toLowerCase()) trees[n] = R.readZrd(e.data); });
      });
    } catch (e) { throw new EditError('This reader.zbd can\'t be read: ' + e.message); }
    if (!trees['vehicle.zrd']) {
      throw new EditError('This reader.zbd has no vehicle.zrd. The vehicles are in the reader.zbd in the game\'s zbd ' +
        'folder itself, not in a world\'s folder (c1, c2, ...).');
    }
    return { archive: archive, trees: trees };
  }

  function putFile(archive, name, tree) {  // the archive's bytes with one file's tree written in
    return R.writeArchive({ gap: archive.gap, entries: archive.entries.map(function (e) {
      return e.name.toLowerCase() === name.toLowerCase() ? { name: e.name, table: e.table, data: R.writeZrd(tree) } : e;
    }) });
  }

  function weaponList(reader) {  // [name, is a beam] for each weapon of weapons.zrd, in its order
    var t = reader.trees['weapons.zrd'], b = t ? find(t, 'BALLISTICS') : null, out = [];
    if (!isList(b)) return out;
    for (var i = 0; i < b.items.length - 1; i += 2) {
      if (isStr(b.items[i]) && isList(b.items[i + 1])) {
        out.push([b.items[i].s, b.items[i + 1].items.some(function (x) { return isStr(x, 'BEAM'); })]);
      }
    }
    return out;
  }

  function turretNames(reader) {
    var t = reader.trees['aiTurrets.zrd'], v = t ? find(t, 'TURRET') : null;
    return isList(v) ? v.items.filter(function (x, i) { return i % 2 === 0 && isStr(x); }).map(function (x) { return x.s; }) : [];
  }

  function settingsOf(entry) {  // a vehicle's common_mode, and its health, shown name and weapons as they stand
    var cm = valueOf(entry.items, 'common_mode');
    if (!isList(cm)) return null;
    function first(key) { var v = valueOf(cm.items, key); return isList(v) && v.items.length ? v.items[0] : null; }
    var w = valueOf(cm.items, 'weapons');
    return { cm: cm, health: first('health'), shown: first('name'), motion: first('motion_anim'),
             guns: isList(w) ? w.items.filter(function (x) { return isList(x) && isStr(x.items[0]); }) : [] };
  }

  // ---- which vehicles, which names ----

  // The vehicles this world can copy: [{ type, shown, health, weapon }]; weapon is null for an unarmed one.
  function vehicleTypes(world, reader) {
    var k = pairs(reader.trees['vehicle.zrd']), names = {}, out = [];
    world.nodes.forEach(function (n) { if (live(n) && !n.parent_indices.length) names['=' + n.name] = true; });
    for (var i = 0; i < k.length - 1; i += 2) {
      if (!isStr(k[i]) || own(SPECIAL, k[i].s) || !names['=' + k[i].s] || !isList(k[i + 1])) continue;
      var s = settingsOf(k[i + 1]);
      if (s) {
        out.push({ type: k[i].s, shown: s.shown ? s.shown.s : k[i].s, health: s.health ? s.health.v : null,
                   weapon: s.guns.length ? s.guns[0].items[0].s : null });
      }
    }
    return out;
  }

  // The new vehicle's name, refused with the reason. `have`: vehicle.zrd holds it already (made for another world).
  function checkName(name, reader, have) {
    if (!name) throw new EditError('Give the new vehicle a name.');
    if (!/^[a-z][a-z0-9]*$/.test(name)) {
      throw new EditError('"' + name + '": use only small letters and digits, starting with a letter, with no spaces and ' +
        'no _ (the game ends a vehicle\'s name at the first _). The name players see is the other box.');
    }
    if (name.length > NAME_MAX) {
      throw new EditError('"' + name + '" is ' + name.length + ' letters long, and the game has room for ' + NAME_MAX + '.');
    }
    if (has(MECHS, name)) {
      throw new EditError('"' + name + '" is a mech: the game would make the mech instead. Pick another name.');
    }
    if (name === 'player' || name === 'stealth' || starts(name, 'mobilehq')) {
      throw new EditError('"' + name + '" means something else to the game. Pick another name.');
    }
    if (!have && hasWord(reader.trees['vehicle.zrd'], name)) {
      throw new EditError('"' + name + '" is already a word in vehicle.zrd, so the game would find that instead. Pick ' +
        'another name.');
    }
    turretNames(reader).forEach(function (t) {
      if (starts(name, t)) {
        throw new EditError('aiTurrets.zrd has a turret named ' + t + ', and the game makes a turret of everything whose ' +
          'name starts with that. Pick another name.');
      }
    });
  }

  // ---- the operation ----

  // A copy of the vehicle `source` named `name`: its model in `world` (changed in place), its animations in `anim`
  // (anim.zbd's bytes) and its entry in vehicle.zrd. opts: { shown, health, weapon }, each left out or empty to keep
  // the entry's, or the source's when it's new. { anim, reader (bytes), text, notes, beam, type }.
  function makeVehicle(world, known, anim, readerBytes, source, name, opts) {
    opts = opts || {};
    var nodes = world.nodes, a = readAnim(anim), reader = openReader(readerBytes), vehicles = reader.trees['vehicle.zrd'];
    if (own(SPECIAL, source)) throw new EditError(source + ' can\'t be copied: ' + SPECIAL[source] + '.');
    var k = pairs(vehicles), entry = valueOf(k, source), old = valueOf(k, name);
    if (!isList(entry) || !settingsOf(entry)) throw new EditError('vehicle.zrd has no vehicle named "' + source + '".');
    checkName(name, reader, !!old);
    var where = known ? ' in ' + known : '', roots = [];
    nodes.forEach(function (n, i) { if (n.name === source && live(n) && !n.parent_indices.length) roots.push(i); });
    if (!roots.length) {
      throw new EditError('This world has no model named ' + source + '. If ' + source + ' is a vehicle you made, make it ' +
        'in this world first, or copy the vehicle it was made from.');
    }
    if (roots.length > 1) {
      throw new EditError('This world has ' + roots.length + ' models named ' + source + ', so it isn\'t clear which one to copy.');
    }
    var have = {};
    nodes.forEach(function (n) { have['=' + n.name] = true; });
    if (have['=' + name]) {
      throw new EditError('This world already has something named ' + name + '. If it\'s the vehicle you made before, start ' +
        'again from the files you had before making it; if not, pick another name.');
    }
    var lost = {}, madeNames = {};
    a.defs.forEach(function (d, i) {
      madeNames['=' + textAt(d, ANIM_NAME)] = true;
      var n = textAt(d, ANIM_NODE);
      if (i && !have['=' + n]) lost['=' + n] = true;
    });
    var gone = Object.keys(lost).length;
    if (gone > 20) {
      throw new EditError('This anim.zbd isn\'t from the same world as the gamez.zbd: ' + gone + ' of the things it moves ' +
        'aren\'t there. Take both from the same folder (c1, c2, ...).');
    }
    var mine = a.defs.filter(function (d) { return textAt(d, ANIM_NODE) === source; }), anims = {}, animNames = [];
    if (!mine.some(function (d) { return textAt(d, ANIM_NAME) === source; })) {
      throw new EditError('This anim.zbd has no animation named ' + source + ', the one that shows its wreck.');
    }
    mine.forEach(function (d) {
      var n = textAt(d, ANIM_NAME);
      if (n !== source && !starts(n, source + '_')) {
        throw new EditError(source + '\'s animation ' + n + ' isn\'t named after it (' + source + ' or ' + source + '_...), so ' +
          'its copy can\'t be named.');
      }
      if (!own(anims, n)) animNames.push(n);
      anims[n] = name + n.slice(source.length);
    });
    var s = settingsOf(entry), want = null;
    if (s.motion) {
      if (!own(anims, s.motion.s)) {
        throw new EditError(source + ' moves with the animation ' + s.motion.s + ', which isn\'t one of its own in this anim.zbd.');
      }
      want = anims[s.motion.s];
    }
    var made = clone(old || entry), t = isList(made) ? settingsOf(made) : null;
    if (old && (!t || (t.motion ? t.motion.s : null) !== want)) {
      throw new EditError('vehicle.zrd already has a ' + name + ' that wasn\'t made from ' + source + '. Pick another name, or ' +
        'copy the vehicle it was made from.');
    }
    var order = G.planCopy(world, roots[0], name)[1], parts = {}, partNames = [];
    order.slice(1).forEach(function (i) {
      var n = nodes[i].name, cut = n.length - source.length - 1;
      var base = cut > 0 && n.slice(cut) === '_' + source ? n.slice(0, cut) : n;
      if (!has(PARTS, base)) return;
      if (!own(parts, n)) partNames.push(n);
      parts[n] = base + '_' + name;
    });
    var newParts = partNames.map(function (n) { return parts[n]; }), newAnims = animNames.map(function (n) { return anims[n]; });
    newParts.concat(newAnims).forEach(function (n) {
      if (n.length >= ANIM_NAMES || n.length > G.TABLE.node_name) {
        throw new EditError('"' + n + '" is longer than the file has room for: use a shorter name.');
      }
    });
    newParts.forEach(function (n) {
      if (have['=' + n]) throw new EditError('This world already has a part named ' + n + '. Pick another name.');
    });
    newAnims.forEach(function (n) {
      if (madeNames['=' + n]) {
        throw new EditError('This anim.zbd already has an animation named ' + n + '. Pick another name, or start again from ' +
          'the files you had before.');
      }
    });
    if (a.defs.length + mine.length > 0x7fff) throw new EditError('This anim.zbd is full.');

    // the entry's settings
    var shown = opts.shown, health = opts.health, weapon = opts.weapon, weapons = weaponList(reader);
    if (shown && (!/^[\x00-\x7f]*$/.test(shown) || shown.length > 31 || has(shown, '"'))) {
      throw new EditError('"' + shown + '": the name players see can have up to 31 plain letters (no accents or quotes).');
    }
    var sets = health !== null && health !== undefined;
    if (sets && !(typeof health === 'number' && isFinite(health) && health > 0 && health <= 1e6)) {
      throw new EditError('The health is a number above 0.');
    }
    if (weapon) {
      if (!t.guns.length) throw new EditError(source + ' carries no weapon, so its copy can\'t be given one.');
      if (!weapons.some(function (w) { return w[0] === weapon; })) {
        throw new EditError('This reader.zbd has no weapon named "' + weapon + '" (capitals count).');
      }
      if (weapon.length >= WEAPON_ROOM) {
        throw new EditError('"' + weapon + '" is ' + weapon.length + ' letters long, and a vehicle\'s weapon can have ' + (WEAPON_ROOM - 1) + '.');
      }
    }
    if (t.motion) t.motion.s = want;
    if (shown || !old) {
      var called = shown || name[0].toUpperCase() + name.slice(1);
      if (t.shown) t.shown.s = called; else t.cm.items.push(str('name'), list([str(called)]));
    }
    if (sets) {
      if (t.health) { t.health.t = R.FLOAT; t.health.v = Math.fround(health); } else t.cm.items.push(str('health'), list([flt(health)]));
    }
    if (weapon) t.guns.forEach(function (g) { g.items[0].s = weapon; });
    t = settingsOf(made);
    var gun = t.guns.length ? t.guns[0].items[0].s : null;
    var beam = t.guns.some(function (g) { return weapons.some(function (w) { return w[0] === g.items[0].s && w[1]; }); });

    // everything is checked: the model
    var r = G.applyCopy(world, roots[0], name, order);
    order.slice(1).forEach(function (i) {
      var n = nodes[r.map[i]];
      if (own(parts, n.name)) n.name = parts[n.name];
    });
    var renames = Object.assign({}, parts);
    renames[source] = name;
    a.defs = a.defs.concat(mine.map(function (d) { return copyDef(d, { anims: anims, nodes: renames }); }));
    if (old) old.items = made.items; else k.push(str(name), made);
    var out = putFile(reader.archive, 'vehicle.zrd', vehicles);
    var lines = ['A new vehicle, ' + name + ', made from ' + source + where + '.', '',
      'gamez.zbd: ' + source + '\'s model copied as ' + name + ' (' + order.length + ' parts, nodes ' + r.map[roots[0]] + ' to ' + (nodes.length - 1) + ').',
      newParts.length ? '  Its wreck\'s parts have their own names (' + newParts.join(', ') + '), so the game\'s other ' +
        'animations don\'t pick them up.' : '  It has no wreck parts of its own.',
      'anim.zbd: ' + animNames.map(function (x) { return x + ' copied as ' + anims[x]; }).join(', ') + ', at the end of the list.'];
    if (!old) lines.push('reader.zbd: ' + name + ' added to vehicle.zrd.');
    else if (same(out, readerBytes)) lines.push('reader.zbd: vehicle.zrd already has this ' + name + '; nothing changed.');
    else lines.push('reader.zbd: ' + name + ' in vehicle.zrd changed.');
    lines.push('  Shown as ' + (t.shown ? t.shown.s : name) + (t.health ? ', health ' + plain(t.health.v) : '') +
      (gun ? ', weapon ' + gun : ', no weapon') + '.');
    var notes = ['Use the three files together: this gamez.zbd without this anim.zbd, or the other way round, gives a ' +
      'vehicle that doesn\'t work or a mission that doesn\'t load.',
      name + ' still wears ' + source + '\'s textures: repaint one and both change. To give it its own, put this gamez.zbd ' +
      'in "Edit a world\'s models" on this page and choose "Give a vehicle its own textures".'];
    if (beam) notes.push(beamNote(gun));
    return { anim: writeAnim(a), reader: out, text: lines.concat([''], notes).join('\n') + '\n', notes: notes, beam: beam,
             type: name, map: r.map };
  }

  function beamNote(gun) {
    return gun + ' is a beam weapon. The original game crashes when a vehicle fires one, unless weapon patch 1.7.0 or ' +
      'later is installed. Our rebuild doesn\'t need the patch.';
  }

  // ---- a mission's vehicles ----

  var ROOM = 30;  // meters between a new vehicle and every other one: nearer, they push each other's way aside (ai.md 17.4)
  var ENTITY_MAX = 19;  // aiv.zrd's names: 20 bytes (0x0049fb90)

  // { archive, tree, records: [[name, record]] } of a world's readerm<n>.zbd.
  function openMission(b) {
    var archive, tree = null, records = [];
    try {
      archive = R.readArchive(b);
      archive.entries.forEach(function (e) { if (!tree && e.name.toLowerCase() === 'aiv.zrd') tree = R.readZrd(e.data); });
    } catch (e) { throw new EditError('This mission file can\'t be read: ' + e.message); }
    if (!tree) {
      throw new EditError('This file has no aiv.zrd, the list of a mission\'s vehicles. The missions are the readerm1.zbd, ' +
        'readerm2.zbd, ... in the world\'s folder.');
    }
    var k = pairs(tree);
    for (var i = 0; i < k.length - 1; i += 2) if (isStr(k[i]) && isList(k[i + 1])) records.push([k[i].s, k[i + 1]]);
    return { archive: archive, tree: tree, records: records };
  }

  function placeOf(v) {  // a list of three numbers, or null
    return isList(v) && v.items.length === 3 && v.items.every(function (x) { return x.t === R.INT || x.t === R.FLOAT; }) ?
      v.items.map(function (x) { return x.v; }) : null;
  }

  // The names of the mission's vehicles of vehicle.zrd that drive a route: bulldog_01, ...
  function missionVehicles(mission, reader) {
    var types = pairs(reader.trees['vehicle.zrd']).filter(function (x, i) { return i % 2 === 0 && isStr(x) && !own(SPECIAL, x.s); })
      .map(function (x) { return x.s; });
    return mission.records.filter(function (r) {
      var v = r[1].items;
      return has(types, r[0].split('_')[0]) && v.length > 1 && v[0].t === R.INT && placeOf(v[1]);
    }).map(function (r) { return r[0]; });
  }

  function flat(a, b) { return Math.sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[2] - b[2]) * (a[2] - b[2])); }

  // The nodes with a place of the route a record drives (its first number's net), in the file's order: their places.
  function routeNodes(mission, record) {
    var n = record.items[0].v, f = 'net_' + (n < 10 ? '0' : '') + n + '.zrd', out = [];
    var file = mission.archive.entries.filter(function (e) { return e.name.toLowerCase() === f; })[0];
    var k = file ? pairs(R.readZrd(file.data)) : [];
    for (var i = 0; i < k.length - 1; i++) {
      var v = isList(k[i + 1]) ? k[i + 1].items : [], p = v.length > 2 ? placeOf(v[1]) : null;
      if (isStr(k[i]) && /^node_[0-9]+$/.test(k[i].s) && p) out.push(p);
    }
    return out;
  }

  // The record of one more vehicle, of the type `name`, for a mission's aiv.zrd: a copy of the record `beside` on a free
  // node of the same route, with no signals of its own. { name, paste, text }.
  function missionEntry(missionBytes, readerBytes, name, beside) {
    var m = openMission(missionBytes), reader = openReader(readerBytes), entry = valueOf(pairs(reader.trees['vehicle.zrd']), name);
    if (!isList(entry) || !settingsOf(entry)) throw new EditError('This reader.zbd has no vehicle named "' + name + '". Make it first.');
    if (!has(missionVehicles(m, reader), beside)) {
      throw new EditError('This mission has no vehicle named "' + beside + '" to put it near.');
    }
    var names = m.records.map(function (r) { return r[0]; }), n = 1, called;
    do called = name + '_' + (n < 10 ? '0' : '') + n++; while (has(names, called));
    if (called.length > ENTITY_MAX) throw new EditError('"' + called + '" is longer than the game has room for.');
    var record = clone(m.records.filter(function (r) { return r[0] === beside; })[0][1]);
    // On a node of the route, as each of the game's own starts, the nearest one free (docs/vehicles.md, In a mission).
    var at = placeOf(record.items[1]), best = null;
    var others = m.records.map(function (r) { return r[1].items.length > 1 ? placeOf(r[1].items[1]) : null; }).filter(Boolean);
    routeNodes(m, record).forEach(function (p) {
      var far = flat(p, at);
      if (others.every(function (q) { return flat(p, q) >= ROOM; }) && (!best || far < best.far)) best = { far: far, at: p };
    });
    if (!best) throw new EditError('The route of ' + beside + ' has no free place on it. Pick another vehicle.');
    record.items[1] = list(best.at.map(flt));
    // Its triggers (vlist) set the mission's signals, some of them "this one is down": the copy sets none.
    for (var i = 0; i < record.items.length;) if (isStr(record.items[i], 'vlist')) record.items.splice(i, 2); else i++;
    var shown = settingsOf(entry).shown, pilot = valueOf(record.items, 'pilot');
    if (shown && isList(pilot) && pilot.items.length) pilot.items[0] = str(shown.s);
    return { name: called, paste: JSON.stringify(called) + ',\n' + R.zrdJson(record),
             text: called + ', ' + Math.floor(best.far + 0.5) + ' m from ' + beside + ', on the same route.' };
  }

  function plain(x) { return String(Number(x.toPrecision(6))); }  // a 32-bit number, short: 30, 12.5

  var api = { readAnim: readAnim, writeAnim: writeAnim, textAt: textAt, openReader: openReader, weaponList: weaponList,
              vehicleTypes: vehicleTypes, makeVehicle: makeVehicle, NAME_MAX: NAME_MAX, openMission: openMission,
              missionVehicles: missionVehicles, missionEntry: missionEntry };
  if (node) { module.exports = api; return; }
  root.VehicleEdit = api;
  if (typeof document === 'undefined' || !G.page) return;

  // ---- the page ----

  var el = G.page.el, KINDS = { gamez: 'gamez.zbd', anim: 'anim.zbd', reader: 'reader.zbd' };

  function kindOf(b) {  // which of the game's files these bytes are, whatever the file is called
    if (b.length >= 8) {
      var v = viewOf(b);
      if (v.getUint32(0, true) === ANIM_MAGIC) return 'anim';
      if (v.getUint32(0, true) === 0x02971222) return 'gamez';
      if (v.getUint32(b.length - 8, true) === 1) return 'reader';
    }
    return null;
  }

  function isMission(b) {
    try { return R.readArchive(b).entries.some(function (e) { return e.name.toLowerCase() === 'aiv.zrd'; }); } catch (e) { return false; }
  }

  // The download's name: its worlds in order, then its vehicles (c2myrmidon.zip, c1c2myrmidon.zip, c1myrmidon-patton.zip).
  function zipName(files, names) {
    var worlds = files.map(function (f) { return f.split('/'); }).filter(function (p) { return p[2] === 'gamez.zbd'; });
    return worlds.map(function (p) { return p[1]; }).sort().join('') + names.join('-') + '.zip';
  }

  function start(box) {
    var have = {}, world = null, known = null, folder = '', made = {}, said = '', busy = false, texts = [], names = [], keep = {}, last = null, mission = null;
    box.classList.add('wcheck');
    box.textContent = '';
    var input = el('input');
    input.type = 'file'; input.multiple = true; input.accept = '.zbd'; input.id = 've-files'; input.className = 'wc-input';
    var drop = el('label', 'wc-drop');
    drop.htmlFor = input.id;
    drop.appendChild(el('span', 'wc-name display', 'Three of the game\'s files'));
    drop.appendChild(el('span', 'wc-what', 'gamez.zbd and anim.zbd from the same world\'s folder (zbd\\c1, for example), and reader.zbd from the zbd folder itself'));
    var status = el('span', 'wc-status', '');
    drop.appendChild(status);
    var card = el('div', 'wc-slot'), chips = el('p', 'gc-chips'), work = el('div', 'ge-work');
    card.appendChild(input);
    card.appendChild(drop);
    card.appendChild(chips);
    box.appendChild(card);
    box.appendChild(work);
    box.appendChild(el('p', 'wc-private', 'Your files stay in your browser: nothing is uploaded or kept.'));
    input.addEventListener('change', function () { take(Array.prototype.slice.call(input.files)); input.value = ''; });
    ['dragenter', 'dragover'].forEach(function (t) { box.addEventListener(t, function (e) { e.preventDefault(); card.classList.add('wc-over'); }); });
    ['dragleave', 'drop'].forEach(function (t) { box.addEventListener(t, function () { card.classList.remove('wc-over'); }); });
    box.addEventListener('drop', function (e) { e.preventDefault(); take(Array.prototype.slice.call(e.dataTransfer.files)); });

    function take(files) {
      if (busy || !files.length) return;
      busy = true; said = ''; render();
      Promise.all(files.map(function (f) { return f.arrayBuffer().then(function (b) { return [f.name, new Uint8Array(b)]; }); }))
        .then(function (got) {
          var next = Promise.resolve();
          got.forEach(function (g) {
            next = next.then(function () { return accept(g[0], g[1]); })
              .then(null, function (e) { said = g[0] + ': ' + (e.message || e); });
          });
          return next;
        }, function () { said = 'Couldn\'t read those files.'; })
        .then(function () { busy = false; render(); });
    }

    function accept(name, bytes) {
      var kind = kindOf(bytes);
      if (!kind) throw new Error('this isn\'t one of the three files.');
      if (kind === 'gamez') {
        return G.page.zbd().then(function (z) {
          world = G.worldFromFiles(z.unpack(bytes));
          known = G.recognize(world);
          folder = known || '';
          have.gamez = true;
        });
      }
      if (kind === 'reader' && isMission(bytes)) {
        if (!last) throw new Error('that\'s a mission. Make the vehicle first; then you can put it in one.');
        openMission(bytes);
        mission = { name: name, bytes: bytes };
        return;
      }
      if (kind === 'reader' && texts.length) {  // the game's own again would drop what was made
        throw new Error('the page already has your changed reader.zbd and goes on with that one.');
      }
      if (kind === 'reader') openReader(bytes); else readAnim(bytes);
      have[kind] = bytes;
    }

    function reset(all) {
      delete have.gamez; delete have.anim;
      world = null; known = null; folder = ''; last = null; mission = null; said = '';
      if (all) { have = {}; made = {}; texts = []; names = []; keep = {}; }
      render();
    }

    function button(label, run) {
      var b = el('button', 'wc-btn', label);
      b.type = 'button';
      b.addEventListener('click', run);
      return b;
    }
    function row(form, label, control, id, hint) {
      var r = el('label', 'ge-row');
      r.appendChild(el('span', 'ge-label', label));
      control.id = id;
      control.className = 'wc-paste ge-input';
      r.appendChild(control);
      if (hint !== undefined) r.appendChild(el('span', 'wc-hint', hint));
      form.appendChild(r);
      return control;
    }
    function text(value) { var i = el('input'); i.type = 'text'; i.value = value || ''; return i; }
    function option(sel, value, label) { var o = el('option', '', label); o.value = value; sel.appendChild(o); }

    function render() {
      chips.textContent = '';
      Object.keys(KINDS).forEach(function (k) { chips.appendChild(el('span', have[k] ? 'gc-chip gc-on' : 'gc-chip', KINDS[k])); });
      card.classList.toggle('wc-has', !!(have.gamez || have.anim || have.reader));
      status.textContent = busy ? 'Reading…' : said || 'Drop them here, or click to choose';
      work.textContent = '';
      if (busy) return;
      var wanted = Object.keys(KINDS).filter(function (k) { return !have[k]; });
      if (wanted.length) {
        if (wanted.length < 3) {
          work.appendChild(el('p', 'wc-hint', 'Still needed: ' + wanted.map(function (k) { return KINDS[k]; }).join(' and ') + '.'));
        }
        if (texts.length) results();
        return;
      }
      form();
      results();
    }

    function form() {
      var reader = openReader(have.reader), types = vehicleTypes(world, reader), weapons = weaponList(reader);
      work.appendChild(el('p', 'wc-p ge-world', known ? 'This is the ' + known + ' world.' : 'This gamez.zbd matches none of the game\'s worlds.'));
      var f = el('div', 'ge-form'), dir = null;
      work.appendChild(f);
      if (!known) dir = row(f, 'The folder it came from', text(folder), 've-folder', 'c1, c2, c3, c4, c4b or t1');
      if (!types.length) { f.appendChild(el('p', 'wc-hint', 'This world has no vehicle this page can copy.')); return; }
      var source = row(f, 'Vehicle to copy', el('select'), 've-source');
      types.forEach(function (t) { option(source, t.type, t.type); });
      if (types.some(function (t) { return t.type === keep.source; })) source.value = keep.source;
      else if (types.some(function (t) { return t.type === 'bulldog'; })) source.value = 'bulldog';
      var name = row(f, 'Name in the files', text(keep.name), 've-name', 'Small letters and digits only, up to ' + NAME_MAX + ', for example myrmidon. No spaces and no _.');
      var shown = row(f, 'Name players see', text(keep.shown), 've-shown', ''), shownHint = shown.nextSibling;
      var health = row(f, 'Health', text(keep.health), 've-health', ''), healthHint = health.nextSibling;
      health.inputMode = 'decimal';
      var gun = row(f, 'Weapon', el('select'), 've-weapon', ''), gunHint = gun.nextSibling;
      option(gun, '', '');
      weapons.forEach(function (w) { option(gun, w[0], w[0]); });
      gun.value = weapons.some(function (w) { return w[0] === keep.weapon; }) ? keep.weapon : '';
      var go = button('Make this vehicle', function () {
        keep = { source: source.value, name: name.value.trim(), shown: shown.value.trim(), health: health.value.trim(), weapon: gun.value };
        attempt(dir ? dir.value.trim() : folder);
      });
      f.appendChild(go);
      f.appendChild(el('div', 'ge-oops'));

      function hints() {
        var t = types.filter(function (x) { return x.type === source.value; })[0];
        var e = valueOf(pairs(reader.trees['vehicle.zrd']), name.value.trim());
        var s = isList(e) && name.value.trim() !== t.type ? settingsOf(e) : null;  // made already, in another world
        var hp = s && s.health ? s.health.v : t.health, now = s && s.guns.length ? s.guns[0].items[0].s : t.weapon;
        shownHint.textContent = s ? 'Left empty, it stays ' + (s.shown ? s.shown.s : 'as it is') + ', as you made it before.' : 'Left empty, it is the name above with a capital.';
        healthHint.textContent = s ? 'Left empty, it stays ' + plain(hp) + ', as you made it before.' :
          'Left empty, it is the ' + t.type + '\'s' + (hp === null ? '' : ', ' + plain(hp)) + '.';
        gun.parentNode.hidden = !t.weapon;
        if (!t.weapon) gun.value = '';
        gun.options[0].textContent = s ? now + ' (as you made it before)' : now + ' (the ' + t.type + '\'s)';
        var fires = gun.value || now;
        gunHint.textContent = weapons.some(function (w) { return w[0] === fires && w[1]; }) ? beamNote(fires) : '';
      }
      [source, gun].forEach(function (c) { c.addEventListener('change', hints); });
      name.addEventListener('input', hints);
      hints();
    }

    function attempt(where) {
      var oops = work.querySelector('.ge-oops');
      oops.textContent = '';
      try {
        if (!/^[A-Za-z0-9]+$/.test(where)) throw new EditError('Give the folder the gamez.zbd came from (c1, c2, ...).');
        folder = where;
        var r = makeVehicle(world, known || where, have.anim, have.reader, keep.source, keep.name,
          { shown: keep.shown, health: keep.health === '' ? null : Number(keep.health), weapon: keep.weapon });
        have.anim = r.anim;
        have.reader = r.reader;
        // Its settings are in reader.zbd now: the next world keeps them, and another vehicle starts empty.
        keep = { source: keep.source, name: keep.name };
        last = { folder: folder, name: r.type, source: keep.source };
        mission = null;
        texts.push(r.text);
        if (names.indexOf(r.type) < 0) names.push(r.type);
        made['zbd/' + folder + '/gamez.zbd'] = world;
        made['zbd/' + folder + '/anim.zbd'] = r.anim;
        made['zbd/reader.zbd'] = r.reader;
        render();
      } catch (e) {
        var p = el('div', 'wc-p ge-refused');
        p.appendChild(el('strong', '', 'Not done, and nothing was changed.'));
        p.appendChild(el('div', '', e.message || String(e)));
        oops.appendChild(p);
      }
    }

    function results() {
      if (!texts.length) return;
      var out = el('div', 'ge-out');
      work.appendChild(out);
      out.appendChild(el('h3', 'display', 'Made so far'));
      texts.forEach(function (t) { var p = el('p', 'wc-p ve-text', t.trim()); out.appendChild(p); });
      var bar = el('div', 'wc-bar'), note = el('p', 'wc-hint', '');
      bar.appendChild(button('Download the changed files', function () {
        note.textContent = 'Writing the files…';
        G.page.zbd().then(function (z) {
          var list = [];
          Object.keys(made).sort().forEach(function (k) {
            list.push([k, made[k] instanceof Uint8Array ? made[k] : z.pack(G.worldToFiles(made[k]))]);
          });
          list.push(['what-was-changed.txt', texts.join('\n')]);
          var zip = zipName(Object.keys(made), names);
          G.page.download(zip, G.makeZip(list), 'application/zip');
          note.textContent = 'Saved as ' + zip + '. Its zbd folder is laid out like the game\'s: copy each file in it over the ' +
            'game\'s file of the same name, in the same place (keep the originals to go back).';
        }).then(null, function (e) { note.textContent = 'Couldn\'t write the files: ' + (e.message || e); });
      }));
      if (have.gamez) bar.appendChild(button('Make it in another world', function () { reset(false); }));
      bar.appendChild(button('Start over', function () { reset(true); }));
      if (last) missionStep(out);
      out.appendChild(bar);
      out.appendChild(note);
    }

    // The lines that put the last vehicle made in one of its world's missions, to paste in its aiv.zrd.json.
    function missionStep(out) {
      var f = el('div', 'ge-form ve-mission'), at = 'zbd\\' + last.folder;
      out.appendChild(f);
      f.appendChild(el('p', 'wc-p', 'To see ' + last.name + ' in the game, a mission has to name it. Give the page the mission\'s file and it writes ' +
        'the lines to paste. It doesn\'t change the mission itself.'));
      var pick = el('input');
      pick.type = 'file'; pick.accept = '.zbd';
      row(f, 'The mission\'s file', pick, 've-mission', 'readerm1.zbd is mission 1 of ' + last.folder + ', readerm2.zbd mission 2, and so on. ' +
        'Take it from the ' + at + ' folder. Dropping it on the box above works too.');
      pick.className = '';
      pick.addEventListener('change', function () { take(Array.prototype.slice.call(pick.files)); });
      if (!mission) return;
      var spots = missionVehicles(openMission(mission.bytes), openReader(have.reader));
      if (!spots.length) {
        f.appendChild(el('p', 'wc-hint', mission.name + ' has no vehicle whose route and orders it could take. Try another mission.'));
        return;
      }
      var beside = row(f, 'Take the route and orders of', el('select'), 've-beside', 'Pick one that fights, not a truck on its way somewhere: a mission can depend ' +
        'on its trucks arriving, and another one on their road can hold them up.');
      spots.forEach(function (n) { option(beside, n, n); });
      beside.value = spots.filter(function (n) { return n.split('_')[0] === last.source; })[0] || spots[0];
      var said = f.appendChild(el('p', 'wc-p', '')), lines = f.appendChild(el('textarea', 'wc-paste'));
      f.appendChild(el('p', 'wc-hint', 'The last three lines of ' + mission.name + '\'s aiv.zrd.json (aiv.json in some versions) are ' +
        'closing brackets. Type a comma after the first of the three, and paste this right below it.'));
      lines.readOnly = true; lines.rows = 10; lines.id = 've-paste';
      function show() {
        try {
          var r = missionEntry(mission.bytes, have.reader, last.name, beside.value);
          said.textContent = r.text;
          lines.value = r.paste;
        } catch (e) { said.textContent = e.message || String(e); lines.value = ''; }
      }
      beside.addEventListener('change', show);
      show();
    }

    render();
  }

  function boot() {
    var box = document.getElementById('vehicle-edit');
    if (box) start(box);
  }
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', boot);
  else boot();
})(typeof self !== 'undefined' ? self : typeof window !== 'undefined' ? window : globalThis);
