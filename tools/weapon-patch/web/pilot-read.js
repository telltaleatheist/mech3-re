/* A MechWarrior 3 pilot file (pilots\<name>.mw3, the original game's 1.2) read in the browser and shown as JSON. The
 * file's layout is docs/pilot.md's; ../read_pilot.py is the same reader for the command line, and the two give the same
 * JSON. It only reads: nothing is written back or uploaded. test_pilot_read.py runs this file under Node and the page. */
(function (root) {
  'use strict';

  var node = typeof module !== 'undefined' && module.exports;
  function WC() { return node ? require('./weapon-check.js') : root.WeaponCheck; }

  var VERSION = 47, PM_VERSION = 62;
  var MECHS = ['annihilator', 'avatar', 'blackhawk', 'bushwacker', 'cauldron', 'champion', 'daishi', 'elemental', 'firefly',
    'madcat', 'orion', 'owens', 'puma', 'shadowcat', 'strider', 'sunder', 'supernova', 'thor', 'vulture'];
  var WEAPONS = ['AC2', 'AC5', 'AC10', 'AC20', 'ERLaser_Small', 'ERLaser_Medium', 'ERLaser_Large', 'ERPPC', 'Flamer',
    'GaussRifle', 'Laser_Small', 'Laser_Medium', 'Laser_Large', 'LB2XAC', 'LB5XAC', 'LB10XAC', 'LB20XAC', 'LRM5', 'LRM10',
    'LRM15', 'LRM20', 'MGUN', 'NARC', 'PulseLaser_Small', 'PulseLaser_Medium', 'PulseLaser_Large', 'SRM2', 'SRM4', 'SRM6',
    'StreakSRM2', 'StreakSRM4', 'StreakSRM6', 'TAG', 'UltraAC2', 'UltraAC5', 'UltraAC10', 'UltraAC20'];
  var EQUIPMENT = ['ams', 'armor', 'armorff', 'fcs', 'bap', 'case', 'c3', 'c3slave', 'ecm', 'sink', 'dsink', 'jjets', 'masc',
    'tag', 'tc'];
  var PARTS = ['torso', 'larm', 'rarm', 'lthigh', 'rthigh', 'head', 'ltorso', 'rtorso', 'lhand', 'rhand', 'lcalf', 'rcalf',
    'lfoot', 'rfoot', 'hip'];
  var ARMOR = ['torso', 'ltorso', 'rtorso', 'torso_rear', 'ltorso_rear', 'rtorso_rear', 'head', 'larm', 'rarm', 'lleg', 'rleg'];
  var TECHS = { 1: 'clan', 2: 'sphere', 3: 'any' };
  var KINDS = ['mech', 'weapon', 'ammo', 'equipment', 'engine'];
  var ITEM_LEAST = 20, SLOT_LEAST = 16, CAMPAIGN_LEAST = 77;  // bytes

  function fail(what) { throw new Error(what); }

  function float32(x) {  // the shortest number that is the same 32-bit float
    if (!isFinite(x)) return String(x);
    for (var n = 1; n < 10; n++) {
      var v = Number(x.toPrecision(n));
      if (Math.fround(v) === x) return v;
    }
    return x;
  }

  // The names of the weapons a mod adds (weapon-rows.txt), numbered on from the game's own 37.
  function rowNames(text) {
    var problems = [], rows = WC().checkRows(text, problems);
    if (problems.length) fail('weapon-rows.txt, ' + problems[0].text);
    return rows.map(function (r) { return r.name; });
  }

  // What a file is when it isn't a pilot's, from its first words and its end; null when it says nothing.
  function otherFile(bytes, view) {
    var n = bytes.length;
    if (n >= 8 && view.getUint32(n - 8, true) === 1) {
      var count = view.getUint32(n - 4, true), table = n - 8 - count * 148;
      if (count > 0 && table >= 0) {
        for (var i = 0; i < count; i++) {
          var name = '';
          for (var k = table + i * 148 + 8; bytes[k] && name.length < 64; k++) name += String.fromCharCode(bytes[k]);
          if (name === 'zSaveHeader') {
            return 'This is a saved mission from the pilots\\games folder: it holds the state of the world\'s animations, not ' +
              'the pilot. Give the file with the pilot\'s name from the pilots folder itself.';
          }
          if (name === 'version') {
            return 'This is a mech\'s saved loadouts from the configs folder, not a pilot. Give a file from the pilots folder.';
          }
        }
      }
    }
    return null;
  }

  // The pilot file's bytes to the object shown as JSON. `name` is the file's name, `rows` rowNames' list or null.
  function read(bytes, name, rows) {
    var view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength), at = 0, where = 'the header';
    var added = rows || [], unnamed = {};
    name = String(name || 'pilot.mw3').replace(/^.*[\\\/]/, '');
    var pilot = name.replace(/\.mw3$/i, '');

    function need(n) {
      if (at + n > bytes.length) {
        fail('The file ends too early, at byte ' + bytes.length + ', in ' + where + '. It is damaged or not a whole pilot file.');
      }
    }
    function u32() { need(4); var v = view.getUint32(at, true); at += 4; return v; }
    function i32() { need(4); var v = view.getInt32(at, true); at += 4; return v; }
    function f32() { need(4); var v = view.getFloat32(at, true); at += 4; return float32(v); }
    function u8() { need(1); return bytes[at++]; }
    function yes() { var v = u8(); return v === 0 ? false : v === 1 ? true : v; }
    function list(n, one) { var out = []; for (var i = 0; i < n; i++) out.push(one(i)); return out; }
    function count(least, what) {
      var n = u32();
      if (n * least > bytes.length - at) {
        fail('Byte ' + (at - 4) + ' says ' + n + ' ' + what + ' follow, in ' + where + ', more than the file has room for. ' +
          'It is damaged or not a pilot file.');
      }
      return n;
    }
    function text() {
      var n = count(1, 'letters'), s = new TextDecoder('windows-1252').decode(bytes.subarray(at, at + n));
      at += n;
      return s;
    }

    function mech(v) { return v === -1 || v === 19 ? 'none' : MECHS[v] || 'unknown'; }
    function weapon(v) {
      if (WEAPONS[v]) return WEAPONS[v];
      if (v >= 0 && added[v - WEAPONS.length]) return added[v - WEAPONS.length];
      unnamed[v] = true;
      return 'unknown';
    }
    function part(v) { return PARTS[v - 1] || 'none'; }
    function tech(v) { return TECHS[v] || v; }
    function rating(v) { return v >= 0 && v < 79 ? 10 + 5 * v : 'unknown'; }

    function item() {
      var start = at, kind = u32();
      if (kind >= KINDS.length) fail('Byte ' + start + ', in ' + where + ', should start a mech or a part, and doesn\'t. The file is damaged or not a pilot file.');
      var n = i32(), id = i32(), place = i32(), group = i32(), out = { kind: KINDS[kind] };
      if (kind === 0) out.name = mech(id);
      else if (kind === 1 || kind === 2) out.name = weapon(id);
      else if (kind === 3) out.name = EQUIPMENT[id] || 'unknown';
      else out.rating = rating(id);
      out.number = id;
      out.count = n;
      if (kind === 1) { out.firepoint_number = place; out.weapon_group = group + 1; } else {
        out.part = part(place);
        if (place !== -1 && out.part === 'none') out.part_number = place;
        if (group) out.weapon_group = group + 1;
      }
      if (kind === 1 || kind === 3) out.tech = tech(i32());
      if (kind === 4) out.xl = yes();
      return out;
    }
    function items() { return list(count(ITEM_LEAST, 'mechs and parts'), item); }

    function loadout() {
      var out = { name: text(), items: items() };
      var m = i32();
      out.mech = mech(m);
      out.mech_number = m;
      var g70 = u32();
      out.turn_rate = f32();
      var g78 = u32();
      out.acceleration = f32();
      out.deceleration = f32();
      out.turn_acceleration = f32();
      out.endo_steel = yes();
      out.checksum = u32();
      var b1d = u8();
      out.modified = yes();
      out.armor_tons = f32();
      out.armor_tech = tech(i32());
      out.ferro_fibrous = yes();
      var armor = {};
      ARMOR.forEach(function (p) { armor[p] = i32(); });
      out.armor_points = armor;
      var e = i32();
      out.engine_rating = rating(e);
      out.engine_number = e;
      out.engine_xl = yes();
      out.heat_sink_tech = tech(i32());
      out.heat_sinks = i32();
      out.double_heat_sinks = yes();
      out.unknown = [g70, g78, b1d];
      return out;
    }
    function slot() {
      var m = i32(), record = i32(), skin = i32(), has = u32();
      return { mech: mech(m), mech_number: m, skin_number: skin, record_number: record, loadout: has ? loadout() : null };
    }
    function head() {
      var s = slot();
      return { player: s, store: items() };
    }

    if (bytes.length < 12) fail('This isn\'t a pilot file: it\'s too short.');
    var first = u32(), version = u32();
    at += 4;  // the third word, never checked
    if (first !== 1 || version !== VERSION) {
      var other = otherFile(bytes, view);
      if (other) fail(other);
      if (first === 1 && version === PM_VERSION) fail('This is a Pirate\'s Moon pilot. This tool reads MechWarrior 3\'s pilots.');
      fail('This isn\'t a MechWarrior 3 pilot file: those start with 1 and 47, and this one starts with ' + first + ' and ' + version + '.');
    }
    var out = { pilot: pilot, file_version: version };

    where = 'the training record';
    var g = head();
    g.mission_chosen = i32();
    g.missions_passed = list(4, yes);
    out.training = g;

    where = 'the multiplayer record';
    g = head();
    g.kills = i32();
    g.deaths = i32();
    g.kills_to_win = i32();
    g.minutes = f32();
    var b = [u8(), u8(), u8()];
    g.mobile_field_base = yes();
    g.world_folder_number = i32();
    g.world_number = i32();
    b.push(u8());
    g.tons = i32();
    g.unknown = b;
    out.multiplayer = g;

    where = 'the Instant Action record';
    g = head();
    ['player_kills', 'lancemate_kills', 'enemy_kills', 'attack_wins', 'attack_losses', 'defend_wins', 'defend_losses',
      'best_progression_wave'].forEach(function (k) { g[k] = i32(); });
    var s = { world_row: i32(), scenario_row: i32(), wave_row: i32() };
    s.ally_rows = list(5, i32);
    s.enemy_rows = list(6, function () { return { mech_row: i32(), loadout_row: i32() }; });
    g.last_choices = s;
    out.instant_action = g;

    where = 'the mech lab record';
    out.mech_lab = head();

    where = 'the saved campaign games';
    var games = count(CAMPAIGN_LEAST, 'saved campaign games');
    out.saved_campaign_games = list(games, function (i) {
      where = 'saved campaign game ' + (i + 1) + ' of ' + games;
      var h = head(), op = i32(), mission = i32();
      function two(v) { return v >= 0 && v < 10 ? '0' + v : String(v); }
      var c = { game: 'Op ' + op + ', Mission ' + mission, operation: op, mission: mission,
        world_file: 'pilots\\games\\' + pilot + two(op) + two(mission) + '.mw3', player: h.player, store: h.store };
      var b38 = u8();
      c.field_bases = i32();
      c.field_bases_at_mission_start = i32();
      c.score = i32();
      c.mechs_destroyed = list(4, i32);  // the player's, then the lancemates'
      c.salvage_to_choose_from = items();
      c.added_after_a_win = items();
      c.returned_after_the_mission = items();
      c.returned_from_lost_field_bases = items();
      c.lancemates = list(count(SLOT_LEAST, 'lancemates'), slot);
      c.unknown = [b38];
      return c;
    });

    var notes = [], missing = Object.keys(unnamed).map(Number).sort(function (x, y) { return x - y; });
    if (missing.length) {
      notes.push('Weapon number' + (missing.length === 1 ? ' ' : 's ') + missing.join(', ') + (missing.length === 1 ? ' isn\'t' : ' aren\'t') +
        ' the game\'s own. ' + (rows ? 'The weapon-rows.txt given doesn\'t name ' + (missing.length === 1 ? 'it' : 'them') + ' either.' :
          'Add the mod\'s weapon-rows.txt for the name' + (missing.length === 1 ? '.' : 's.')));
    }
    if (at < bytes.length) {
      notes.push((bytes.length - at) + ' bytes after the pilot\'s end are left from a longer save. The game never reads them.');
    }
    out.bytes_read = at;
    out.bytes_left_over = bytes.length - at;
    out.notes = notes;
    return out;
  }

  // The page's JSON text: a mech or part on a line of its own, so a long store stays readable.
  function toText(v) {
    function flat(x) {
      return x === null || typeof x !== 'object' || Object.keys(x).every(function (k) { return x[k] === null || typeof x[k] !== 'object'; });
    }
    function line(x) {
      if (x === null || typeof x !== 'object') return JSON.stringify(x);
      if (Array.isArray(x)) return '[' + x.map(line).join(', ') + ']';
      var keys = Object.keys(x);
      return keys.length ? '{ ' + keys.map(function (k) { return JSON.stringify(k) + ': ' + line(x[k]); }).join(', ') + ' }' : '{}';
    }
    function write(x, pad, inList) {
      if (x === null || typeof x !== 'object' || (flat(x) && (inList || Array.isArray(x)) && typeof x[0] !== 'string')) return line(x);
      var deep = pad + '  ', arr = Array.isArray(x);
      var body = Object.keys(x).map(function (k) { return deep + (arr ? '' : JSON.stringify(k) + ': ') + write(x[k], deep, arr); });
      return body.length ? (arr ? '[' : '{') + '\n' + body.join(',\n') + '\n' + pad + (arr ? ']' : '}') : arr ? '[]' : '{}';
    }
    return write(v, '', false) + '\n';
  }

  // The page's short list above the JSON: each saved game and the player's mech in it.
  function summary(p) {
    return p.saved_campaign_games.map(function (c) {
      var who = c.player.mech === 'none' ? 'no mech for the player' : c.player.mech +
        (c.player.loadout ? ', loadout "' + c.player.loadout.name + '"' : ', no loadout');
      var mechs = c.store.filter(function (i) { return i.kind === 'mech'; }).map(function (i) { return i.name + ' x' + i.count; });
      return c.game + ': ' + who + '. Mechs in the store: ' + (mechs.join(', ') || 'none') + '.';
    });
  }

  var api = { read: read, rowNames: rowNames, toText: toText, summary: summary };
  if (node) module.exports = api;
  root.PilotRead = api;

  // ---- the page ----

  if (typeof document === 'undefined') return;

  function el(tag, cls, text) {
    var e = document.createElement(tag);
    if (cls) e.className = cls;
    if (text !== undefined) e.textContent = text;
    return e;
  }

  function start(box) {
    var file = null, rows = null, turn = 0;
    box.textContent = '';
    box.classList.add('wcheck');
    var slots = el('div', 'wc-slots'), work = el('div', 'pr-work');
    box.appendChild(slots);
    box.appendChild(work);
    box.appendChild(el('p', 'wc-private', 'Your files stay in your browser: nothing is uploaded or kept.'));

    function card(name, what, accept, id, take) {
      var c = el('div', 'wc-slot'), input = el('input', 'wc-input'), drop = el('label', 'wc-drop'), status = el('span', 'wc-status');
      input.type = 'file'; input.accept = accept; input.id = id;
      drop.htmlFor = id;
      drop.appendChild(el('span', 'wc-name', name));
      drop.appendChild(el('span', 'wc-what', what));
      drop.appendChild(status);
      c.appendChild(input);
      c.appendChild(drop);
      slots.appendChild(c);
      input.addEventListener('change', function () { if (input.files.length) take(input.files[0]); input.value = ''; });
      return { card: c, status: status };
    }
    var ui = {
      pilot: card('<pilot>.mw3', 'from the game\'s pilots folder', '.mw3', 'pr-file', takePilot),
      rows: card('weapon-rows.txt', 'only if the mod adds weapons (optional)', '.txt,text/plain', 'pr-rows', takeRows)
    };
    ['dragenter', 'dragover'].forEach(function (t) {
      box.addEventListener(t, function (e) { e.preventDefault(); ui.pilot.card.classList.add('wc-over'); });
    });
    ['dragleave', 'drop'].forEach(function (t) { box.addEventListener(t, function () { ui.pilot.card.classList.remove('wc-over'); }); });
    box.addEventListener('drop', function (e) {
      e.preventDefault();
      Array.prototype.forEach.call(e.dataTransfer.files, function (f) { (/\.txt$/i.test(f.name) ? takeRows : takePilot)(f); });
    });

    function takePilot(f) {
      var mine = ++turn;
      f.arrayBuffer().then(function (b) { if (mine === turn) { file = { name: f.name, bytes: new Uint8Array(b) }; render(); } },
        function () { file = null; render('Couldn\'t read ' + f.name); });
    }
    function takeRows(f) {
      f.text().then(function (t) { rows = { name: f.name, text: t }; render(); }, function () { rows = null; render('Couldn\'t read ' + f.name); });
    }

    function render(said) {
      ui.pilot.card.classList.toggle('wc-has', !!file);
      ui.rows.card.classList.toggle('wc-has', !!rows);
      ui.pilot.status.textContent = file ? file.name + '. Drop another to read that one.' : 'Drop it here, or click to choose';
      ui.rows.status.textContent = rows ? rows.name : 'Drop it here, or click to choose';
      work.textContent = '';
      if (said) work.appendChild(el('p', 'wc-p pr-error', said));
      if (!file) return;
      var got, text;
      try {
        got = read(file.bytes, file.name, rows ? rowNames(rows.text) : null);
        text = toText(got);
      } catch (e) {
        work.appendChild(el('p', 'wc-p pr-error', e.message || String(e)));
        return;
      }
      var n = got.saved_campaign_games.length;
      work.appendChild(el('p', 'wc-p pr-count', got.pilot + ': ' + (n ? n + ' saved campaign game' + (n === 1 ? '' : 's') : 'no saved campaign games') + '.'));
      var notes = el('ul', 'wc-notes');
      summary(got).concat(got.notes).forEach(function (t) { notes.appendChild(el('li', '', t)); });
      work.appendChild(notes);
      var bar = el('div', 'wc-bar'), dl = el('button', 'wc-btn', 'Download the JSON');
      dl.type = 'button';
      dl.addEventListener('click', function () {
        var url = URL.createObjectURL(new Blob([text], { type: 'application/json' })), a = el('a');
        a.href = url; a.download = got.pilot + '.json';
        document.body.appendChild(a);
        a.click();
        a.remove();
        setTimeout(function () { URL.revokeObjectURL(url); }, 10000);
      });
      bar.appendChild(dl);
      work.appendChild(bar);
      var pre = el('pre', 'wc-context pr-json', text);
      pre.tabIndex = 0;
      work.appendChild(pre);
    }
    render();
  }

  function boot() {
    var box = document.getElementById('pilot-read');
    if (box) start(box);
  }
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', boot);
  else boot();
})(typeof self !== 'undefined' ? self : typeof window !== 'undefined' ? window : globalThis);
