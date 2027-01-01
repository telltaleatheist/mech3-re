#!/usr/bin/env python3
"""The pilot and loadout reader: read_pilot.py and the page's web/pilot-read.js on the same made-up files.

  1. made-up pilots this test writes itself (its own writer of docs/pilot.md's layout): every record, every kind of item,
     loadouts, saved campaign games with lancemates, a mod's weapon numbers, no mech, numbers out of range, an old
     save's tail. And saved loadouts (configs/<mech>.mw3) and exported ones (.m3c), with checksums right, wrong and made as
     for the game's own loadouts; the right ones were worked out by the original's code (0x004255b0) in the emulator. Both
     readers must give exactly what was written;
  2. files that are none of these, and each kind cut short at every byte or with a count too large: refused, both in the same words;
  3. the names and their order against the game's tables (src/mech3/mech_names.cpp);
  4. the page in a headless Chrome: the pilot dropped on it, the JSON shown and downloaded, weapon-rows.txt dropped after
     it, a mech's saved loadouts on the same box, and a saved mission refused in words.

Then the readers are broken in turn at places the cases should notice, and each break must be caught.

    python3 tools/weapon-patch/test_pilot_read.py [FILE ...] [--chrome PROGRAM] [--no-breaks]

Each FILE given (.mw3 or .m3c) is read by both, which must agree (the files are only read). Needs Python 3 and Node; part 4 needs
Chrome or Chromium and Node 20.10 or later, and is skipped (said so) without them. Its files go to a temporary folder.
"""
import importlib.util
import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
import test_gamez_page as page_kit  # noqa: E402  (Chrome, Node with WebSocket, the file server)

WEB = HERE / 'web'
ROWS = '# two of the mod\'s\nChem_Laser 2 sphere no 0x2fd\nBigGun 1 both yes 0x2fe\n'
NODE = r'''
const path = require('path'), fs = require('fs'), web = process.argv[1];
const P = require(path.join(web, 'pilot-read.js'));
const out = JSON.parse(fs.readFileSync(0, 'utf8')).map(([name, b64, rows]) => {
  try {
    const got = P.read(new Uint8Array(Buffer.from(b64, 'base64')), name, rows === null ? null : P.rowNames(rows));
    const text = P.toText(got);
    if (JSON.stringify(JSON.parse(text)) !== JSON.stringify(got)) throw new Error('toText changed the values');
    return { got, summary: P.summary(got), lines: text.split('\n').length };
  } catch (e) { return { error: e.message }; }
});
process.stdout.write(JSON.stringify(out));
'''

# ---- this test's own writer ----


def w(*v):
    return b''.join(struct.pack('<f', x) if isinstance(x, float) else struct.pack('<I', x & 0xffffffff) for x in v)


def f32(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


def item(kind, number, count, place, group, extra=b''):
    return w(kind, count, number, place, group) + extra


ITEMS = [  # bytes, and what they are
    (item(0, 9, 2, -1, 0), {'kind': 'mech', 'name': 'madcat', 'number': 9, 'count': 2, 'part': 'none'}),
    (item(1, 7, 1, 5, 2, w(1)), {'kind': 'weapon', 'name': 'ERPPC', 'number': 7, 'count': 1, 'firepoint_number': 5,
                                 'weapon_group': 3, 'tech': 'clan'}),
    (item(2, 21, 200, 8, 0), {'kind': 'ammo', 'name': 'MGUN', 'number': 21, 'count': 200, 'part': 'rtorso'}),
    (item(3, 11, 1, 4, 0, w(2)), {'kind': 'equipment', 'name': 'jjets', 'number': 11, 'count': 1, 'part': 'lthigh',
                                  'tech': 'sphere'}),
    (item(4, 53, 1, -1, 0, b'\1'), {'kind': 'engine', 'rating': 275, 'number': 53, 'count': 1, 'part': 'none', 'xl': True}),
    (item(3, 1, 29, 0, 1, w(3)), {'kind': 'equipment', 'name': 'armor', 'number': 1, 'count': 29, 'part': 'none',
                                  'part_number': 0, 'weapon_group': 2, 'tech': 'any'})]
CLAN_ARMOR = (ITEMS[5][0][:-4] + w(1), {**ITEMS[5][1], 'tech': 'clan'})  # the game takes it as any tech
ODD = [
    (item(0, 77, 1, -1, 0), {'kind': 'mech', 'name': 'unknown', 'number': 77, 'count': 1, 'part': 'none'}),
    (item(0, -1, 1, -1, 0), {'kind': 'mech', 'name': 'none', 'number': -1, 'count': 1, 'part': 'none'}),
    (item(3, 15, 1, 1, 0, w(9)), {'kind': 'equipment', 'name': 'unknown', 'number': 15, 'count': 1, 'part': 'torso', 'tech': 9}),
    (item(4, 79, 1, -1, 0, b'\0'), {'kind': 'engine', 'rating': 'unknown', 'number': 79, 'count': 1, 'part': 'none',
                                    'xl': False})]


def added(names):
    return [(item(1, 37, 1, 0, 0, w(2)), {'kind': 'weapon', 'name': names[0], 'number': 37, 'count': 1, 'firepoint_number': 0,
                                          'weapon_group': 1, 'tech': 'sphere'}),
            (item(2, 38, 5, 1, 0), {'kind': 'ammo', 'name': names[1], 'number': 38, 'count': 5, 'part': 'torso'})]


def store(items):
    return w(len(items)) + b''.join(b for b, _ in items), [d for _, d in items]


CRCS = {3: 0x2b233f46, 7: 0xc96686b8}  # the original's own, for SAVED's loadouts of these mechs
CRC_BUILT_IN = 0xcff7bdea  # the same for mech 3 with the "player's own" mark (+0x1c) off


def loadout(name, mech, mech_name, items, crc=0xfd97a466, right=None):
    ib, ij = store(items)
    raw = name.encode('cp1252')
    b = (w(len(raw)) + raw + ib + w(mech, 7, f32(1.695), 8, 0.6, 1.2, 1.5) + b'\1' + w(crc) + b'\5\0' + w(8.5, 1) +
         b'\1' + w(*range(20, 31)) + w(53) + b'\0' + w(2, 17) + b'\1')
    armor = ('torso', 'ltorso', 'rtorso', 'torso_rear', 'ltorso_rear', 'rtorso_rear', 'head', 'larm', 'rarm', 'lleg', 'rleg')
    return b, {'name': name, 'items': ij, 'mech': mech_name, 'mech_number': mech, 'turn_rate': 1.695, 'acceleration': 0.6,
               'deceleration': 1.2, 'turn_acceleration': 1.5, 'endo_steel': True, 'checksum': crc, 'modified': False,
               'armor_tons': 8.5, 'armor_tech': 'clan', 'ferro_fibrous': True,
               'armor_points': dict(zip(armor, range(20, 31))), 'engine_rating': 275, 'engine_number': 53, 'engine_xl': False,
               'heat_sink_tech': 'sphere', 'heat_sinks': 17, 'double_heat_sinks': True, 'unknown': [7, 8, 5],
               **({} if right is None else {'checksum_right': right})}


def slot(mech, mech_name, skin, record, lo=None):
    b, j = lo if lo else (b'', None)
    return w(mech, record, skin, 1 if lo else 0) + b, {
        'mech': mech_name, 'mech_number': mech, 'skin_number': skin, 'record_number': record, 'loadout': j}


def campaign(op, mission, player, stores, lance, pilot):
    sb = [store(s) for s in stores]
    b = player[0] + sb[0][0] + w(op, mission) + b'\x09' + w(2, 3, 41500, 11, 12, 13, 14)
    b += b''.join(x for x, _ in sb[1:]) + w(len(lance)) + b''.join(x for x, _ in lance)
    return b, {'game': f'Op {op}, Mission {mission}', 'operation': op, 'mission': mission,
               'world_file': f'pilots\\games\\{pilot}{op:02d}{mission:02d}.mw3', 'player': player[1], 'store': sb[0][1],
               'field_bases': 2, 'field_bases_at_mission_start': 3, 'score': 41500, 'mechs_destroyed': [11, 12, 13, 14],
               'salvage_to_choose_from': sb[1][1], 'added_after_a_win': sb[2][1], 'returned_after_the_mission': sb[3][1],
               'returned_from_lost_field_bases': sb[4][1], 'lancemates': [x for _, x in lance], 'unknown': [9]}


def pilot(name, campaigns, training, extra=(), tail=b'', notes=()):
    tb, tj = training
    eb, ej = store(extra)
    nb, nj = slot(-1, 'none', 0, 0)
    b = w(1, 47, 0) + tb + eb + w(3) + b'\1\1\0\2'
    j = {'pilot': name, 'file_version': 47,
         'training': {'player': tj, 'store': ej, 'mission_chosen': 3, 'missions_passed': [True, True, False, 2]}}
    b += nb + w(0) + w(5, 6, 20, 7.5) + b'\1\2\3\1' + w(4, 2) + b'\6' + w(85)
    j['multiplayer'] = {'player': nj, 'store': [], 'kills': 5, 'deaths': 6, 'kills_to_win': 20, 'minutes': 7.5,
                        'mobile_field_base': True, 'world_folder_number': 4, 'world_number': 2, 'tons': 85,
                        'unknown': [1, 2, 3, 6]}
    b += nb + w(0) + w(*range(101, 109)) + w(1, 2, 3) + w(*range(5)) + w(*range(50, 62))
    j['instant_action'] = dict(
        {'player': nj, 'store': []},
        **dict(zip(('player_kills', 'lancemate_kills', 'enemy_kills', 'attack_wins', 'attack_losses', 'defend_wins',
                    'defend_losses', 'best_progression_wave'), range(101, 109))),
        last_choices={'world_row': 1, 'scenario_row': 2, 'wave_row': 3, 'ally_rows': list(range(5)),
                      'enemy_rows': [{'mech_row': 50 + 2 * i, 'loadout_row': 51 + 2 * i} for i in range(6)]})
    b += nb + w(0) + w(len(campaigns)) + b''.join(x for x, _ in campaigns)
    j['mech_lab'] = {'player': nj, 'store': []}
    j['saved_campaign_games'] = [x for _, x in campaigns]
    j.update(bytes_read=len(b), bytes_left_over=len(tail), notes=list(notes))
    return b + tail, j


def saved_file(entries, tail=w(1)):
    """An archive as the game writes it: each loadout's length in the table is too short."""
    data = table = b''
    for name, body in entries:
        table += w(len(data), 4 if name == 'version' else len(body) - 35) + name.encode('cp1252').ljust(64, b'\0') + b'\7' * 76
        data += body
    return data + table + tail + w(len(entries))


def saved(name, loadouts, notes=()):
    return saved_file([('version', w(15))] + [(j['name'], b) for b, j in loadouts]), {
        'saved_loadouts': name, 'file_version': 15, 'loadouts': [j for _, j in loadouts], 'notes': list(notes)}


def exported(lo, notes=(), tail=b''):
    raw = lo[1]['name'].encode('cp1252')
    return w(len(raw)) + raw + lo[0] + tail, {'exported_loadout': 'bush_Mine', 'loadouts': [lo[1]], 'notes': list(notes)}


def made():
    """name: (file name, bytes, rows or None, the JSON wanted)"""
    bush = slot(3, 'bushwacker', 2, 1, loadout('Primär', 3, 'bushwacker', ITEMS))
    none = slot(-1, 'none', 0, 0)
    lance = [slot(18, 'vulture', 0, 2), slot(0, 'annihilator', 1, 3, loadout('', 0, 'annihilator', []))]
    stores = [ITEMS, ITEMS[:1], ITEMS[1:3], ITEMS[3:4], ITEMS[4:]]
    full = [campaign(1, 2, bush, stores, lance, 'Ace'), campaign(4, 10, none, [[]] * 5, [], 'Ace')]
    unnamed = "Weapon numbers 37, 38 aren't the game's own. "
    out = {
        'plain': ('Ace.mw3', None) + pilot('Ace', [], none),
        'full': ('C:\\MechWarrior 3\\pilots\\Ace.MW3', None) + pilot('Ace', full, bush, ITEMS),
        'odd numbers': ('Ace.mw3', None) + pilot('Ace', [], none, ODD),
        'tail': ('Ace.mw3', None) + pilot('Ace', full, none, (), b'\1' * 96, [
            "96 bytes after the pilot's end are left from a longer save. The game never reads them."]),
        'mod, no rows': ('Ace.mw3', None) + pilot('Ace', [], none, added(['unknown'] * 2), b'', [
            unnamed + "Add the mod's weapon-rows.txt for the names."]),
        'mod, rows': ('Ace.mw3', ROWS) + pilot('Ace', [], none, added(['Chem_Laser', 'BigGun'])),
        'mod, one row': ('Ace.mw3', ROWS.rsplit('BigGun', 1)[0]) + pilot('Ace', [], none, added(['Chem_Laser', 'unknown']), b'', [
            "Weapon number 38 isn't the game's own. The weapon-rows.txt given doesn't name it either."])}
    mine = [loadout('Primär', 3, 'bushwacker', ITEMS, CRCS[3], True), loadout('Changed', 3, 'bushwacker', ITEMS[:2], 5, False),
            loadout('Primär', 3, 'bushwacker', ITEMS[:5] + [CLAN_ARMOR], CRCS[3], True),
            loadout('Toad', 7, 'elemental', [], CRCS[7] ^ 1, False), loadout('Toad', 7, 'elemental', [], CRCS[7], True)]
    changed = ': its checksum doesn\'t fit what it holds, so the original game leaves it out. It was changed outside the game, or is damaged.'
    own = loadout('Primär', 3, 'bushwacker', ITEMS, CRC_BUILT_IN, False)
    out.update({
        'saved loadouts': ('C:\\MechWarrior 3\\configs\\Bushwacker.mw3', None) + saved('Bushwacker', mine, ['"Changed"' + changed]),
        'no saved loadouts': ('thor.mw3', None) + saved('thor', []),
        'saved, mod': ('thor.mw3', None) + saved('thor', [loadout('Toad', 7, 'elemental', added(['unknown'] * 2), 1, False)], [
            unnamed + "Add the mod's weapon-rows.txt for the names."]),
        'exported': ('bush_Mine.m3c', None) + exported(mine[0]),
        'exported, changed': ('bush_Mine.M3C', None) + exported(mine[1], [
            '"Changed"' + changed, '3 bytes follow the loadout. The game never reads them.'], b'abc'),
        'exported, the game\'s own': ('bush_Mine.m3c', None) + exported(own, [
            '"Primär" is one of the game\'s own loadouts, not one saved in the mech lab. From the game\'s code, the original '
            'writes such a file but refuses to read it back.'])})
    return {k: (n, b, r, j) for k, (n, r, b, j) in out.items()}


def archive(name):
    """An archive of one entry, as zSave's and the mech lab's files are."""
    return b'DATA' + w(0, 4) + name.encode().ljust(64, b'\0') + b'\0' * 76 + w(1, 1)


def refused(cases):
    full = cases['full'][1]
    mine = cases['saved loadouts'][1]
    bush = cases['exported'][1][10:]
    lab = full.index(w(*range(50, 62))) + 48 + 16 + 4  # the saved games' count
    return {
        'empty': (b'', "This isn't a pilot or a loadout file: it's too short."),
        'text': (b'{ "pilot": 1, "x": 2 }', "This isn't a MechWarrior 3 pilot, a mech's saved loadouts or an exported loadout"),
        'a saved mission': (archive('zSaveHeader'), 'This is a saved mission from the pilots\\games folder'),
        'another version': (saved_file([('version', w(14)), ('Mine', bush)]), "These saved loadouts aren't version 15"),
        'a long version': (b'DATA' * 2 + w(0, 8) + b'version'.ljust(140, b'\0') + w(1, 1), "These saved loadouts aren't version 15"),
        "Pirate's Moon's loadouts": (saved_file([('version', w(16))], w(2)) + w(0), "These are saved loadouts from Pirate's Moon."),
        'a loadout past the end': (mine.replace(w(4, len(bush) - 35), w(len(mine), len(bush) - 35), 1),
                                   f"puts loadout 1 of 5 at byte {len(mine)}, past the loadouts"),
        'a loadout into the next': (mine.replace(w(len(ITEMS)) + ITEMS[0][0], w(len(ITEMS) + 1) + ITEMS[0][0], 1), 'loadout 1 of 5'),
        "Pirate's Moon's": (w(1, 62, 0) + full[12:], "This is a Pirate's Moon pilot."),
        'a count too large': (full[:lab] + w(9999) + full[lab + 4:],
                              f'Byte {lab} says 9999 saved campaign games follow, in the saved campaign games'),
        'an item of no kind': (full.replace(ITEMS[3][0], b'\5' + ITEMS[3][0][1:], 1), 'should start a mech or a part, and doesn\'t')}


# ---- the two readers ----


def load_python(folder):
    sys.path.insert(0, str(folder))
    try:
        spec = importlib.util.spec_from_file_location('read_pilot_under_test', folder / 'read_pilot.py')
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        return m
    finally:
        sys.path.remove(str(folder))


def python_reads(m, jobs):
    out = []
    for name, data, rows in jobs:
        try:
            names = None if rows is None else [r['name'] for r in m.parse_rows(rows)]
            out.append({'got': json.loads(json.dumps(m.read(data, name, names)))})
        except m.Refused as e:
            out.append({'error': str(e)})
        except Exception as e:  # a broken reader
            out.append({'error': f'{type(e).__name__}: {e}'})
    return out


def node_reads(web, jobs):
    import base64
    r = subprocess.run(['node', '-e', NODE, str(web)], capture_output=True, text=True, timeout=120,
                       input=json.dumps([[n, base64.b64encode(b).decode(), rows] for n, b, rows in jobs]))
    if r.returncode:
        return [{'error': 'node: ' + r.stderr.strip()[-300:]}] * len(jobs)
    return json.loads(r.stdout)


def differ(a, b, at=''):
    """Where two JSON values first differ (key order too), or None. 1 and 1.0 are the same number, 1 and true aren't."""
    if isinstance(a, dict) and isinstance(b, dict):
        if list(a) != list(b):
            return f'{at}: keys {list(a)} against {list(b)}'
        return next((d for k in a for d in [differ(a[k], b[k], f'{at}.{k}')] if d), None)
    if isinstance(a, list) and isinstance(b, list):
        if len(a) != len(b):
            return f'{at}: {len(a)} against {len(b)} entries'
        return next((d for i, (x, y) in enumerate(zip(a, b)) for d in [differ(x, y, f'{at}[{i}]')] if d), None)
    return None if a == b and isinstance(a, bool) == isinstance(b, bool) else f'{at}: {a!r} against {b!r}'


def check(folder, web, which=('py', 'js')):
    cases, bad = made(), []
    wrong = refused(cases)
    full = cases['full'][1]
    jobs = [(n, b, r) for n, b, r, _ in cases.values()] + [('Ace.mw3', b, None) for b, _ in wrong.values()]
    jobs += [('Ace.mw3', full[:n], None) for n in range(12, len(full))] + [('Ace.mw3', full, 'Chem Laser\n')]
    cuts = [(k, n) for k in ('saved loadouts', 'exported') for n in range(12, len(cases[k][1]))]
    jobs = [('Ace.mw3', cases[k][1][:n], None) for k, n in cuts] + jobs
    got = {}
    if 'py' in which:
        got['py'] = python_reads(load_python(folder), jobs)
    if 'js' in which:
        got['js'] = node_reads(web, jobs)
    for who, res in got.items():
        for (k, n), r in zip(cuts, res):
            if not re.search('its end is missing|ends too early|more than the file has room', r.get('error', '')):
                bad.append(f'{who}, {k} cut at byte {n}: {r.get("error", "was read")}')
                break
        res = res[len(cuts):]
        for (k, (_, _, _, want)), r in zip(cases.items(), res):
            d = r.get('error') or differ(r['got'], want)
            if d:
                bad.append(f'{who}, {k}: {d}')
        for (k, (_, want)), r in zip(wrong.items(), res[len(cases):]):
            if want not in r.get('error', ''):
                bad.append(f'{who}, {k}: {r.get("error", "was read")}')
        for n, r in zip(range(12, len(full)), res[len(cases) + len(wrong):]):
            if not re.search('ends too early|more than the file has room', r.get('error', '')):
                bad.append(f'{who}, cut at byte {n}: {r.get("error", "was read")}')
                break
        if not res[-1].get('error', '').startswith('weapon-rows.txt, line 1' if who == 'js' else 'line 1'):
            bad.append(f'{who}: bad rows gave {res[-1]}'[:200])
    if len(got) == 2:
        for job, a, b in zip(jobs[:-1], got['py'], got['js']):
            if a.get('error') != b.get('error'):
                bad.append(f'different words: {a.get("error")} / {b.get("error")}')
                break
    js = got.get('js', [])[len(cuts):]
    if js and 'got' in js[1]:
        r = js[1]
        if r['summary'] != ['Op 1, Mission 2: bushwacker, loadout "Primär". Mechs in the store: madcat x2.',
                            'Op 4, Mission 10: no mech for the player. Mechs in the store: none.']:
            bad.append(f'js summary: {r["summary"]}')
        r = js[list(cases).index('saved loadouts')]
        if r.get('summary', [])[:3] != ['"Primär": bushwacker. Weapons: ERPPC (clan).', '"Changed": bushwacker. Weapons: ERPPC (clan).',
                                        '"Primär": bushwacker. Weapons: ERPPC (clan).']:
            bad.append(f'js summary: {r}'[:300])
    return bad


def check_names():
    m, bad = load_python(HERE), []
    src = (HERE.parents[1] / 'src' / 'mech3' / 'mech_names.cpp').read_text()

    def table(start):
        body = src[src.index(start):]
        return re.findall(r'"(\w+)"', body[body.index('{'):body.index('};')])
    for what, mine, theirs in (('mechs', m.MECHS, table('kMechs[19]')), ('weapons', m.WEAPONS, table('kWeapons[38]')[:37]),
                               ('equipment', m.EQUIPMENT, table('kEquipment[15]')),
                               ('parts', m.PARTS, table('const kNames[]'))):
        if mine != theirs:
            bad.append(f'{what}: {mine} against the game\'s {theirs}')
    return bad


# ---- the page ----

DRIVER = r'''
const [port, url, shot] = process.argv.slice(1);
const base = 'http://127.0.0.1:' + port;
(async () => {
  const target = await (await fetch(base + '/json/new?about:blank', { method: 'PUT' })).json();
  const ws = new WebSocket(target.webSocketDebuggerUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  let id = 0; const waiting = new Map();
  ws.onmessage = (e) => { const m = JSON.parse(e.data); if (m.id && waiting.has(m.id)) { waiting.get(m.id)(m); waiting.delete(m.id); } };
  const send = (method, params = {}) => new Promise((r) => { const i = ++id; waiting.set(i, r); ws.send(JSON.stringify({ id: i, method, params })); });
  async function js(expr) {
    const r = await send('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: true });
    if (r.error || r.result.exceptionDetails) throw new Error(JSON.stringify(r.error || r.result.exceptionDetails).slice(0, 400));
    return r.result.result.value;
  }
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  async function until(expr, what) {
    for (let t = 0; t < 200; t++) { if (await js(expr)) return; await sleep(50); }
    throw new Error('timed out waiting for ' + what);
  }
  const drop = (src, name) => js(`(async () => { const b = await (await fetch(${JSON.stringify(src)})).blob(), dt = new DataTransfer();
    dt.items.add(new File([b], ${JSON.stringify(name)}));
    document.getElementById('pilot-read').dispatchEvent(new DragEvent('drop', { dataTransfer: dt, bubbles: true, cancelable: true })); })()`);
  const state = () => js(`(() => { const q = (s) => Array.from(document.querySelectorAll('#pilot-read ' + s)).map((e) => e.textContent);
    return { json: q('.pr-json'), error: q('.pr-error'), count: q('.pr-count'), notes: q('.wc-notes li') }; })()`);
  const out = {};
  try {
    await send('Page.navigate', { url });
    await sleep(200);
    await until(`document.readyState === 'complete' && !!document.querySelector('#pilot-read .wc-drop')`, 'the page');
    await js(`HTMLAnchorElement.prototype.click = function () { if (this.download) { const name = this.download;
      fetch(this.href).then((r) => r.text()).then((text) => { window.__dl = { name, text }; }); } }`);
    await drop('/files/full.mw3', 'Ace.mw3');
    await until(`!!document.querySelector('#pilot-read .pr-json')`, 'the pilot');
    out.full = await state();
    await js(`Array.from(document.querySelectorAll('#pilot-read button')).find((b) => b.textContent === 'Download the JSON').click()`);
    await until('!!window.__dl', 'the download');
    out.download = await js('window.__dl');
    await drop('/files/mod.mw3', 'Ace.mw3');
    await until(`/Weapon numbers/.test(document.querySelector('#pilot-read .pr-work').textContent)`, 'the mod pilot');
    await drop('/files/rows.txt', 'weapon-rows.txt');
    await until(`!/Weapon numbers/.test(document.querySelector('#pilot-read .pr-work').textContent)`, 'the rows');
    out.mod = await state();
    await drop('/files/loadouts.mw3', 'bushwacker.mw3');
    await until(`/bushwacker: /.test((document.querySelector('#pilot-read .pr-count') || {}).textContent)`, 'the loadouts');
    out.loadouts = await state();
    if (shot) {
      await send('Emulation.setDeviceMetricsOverride', { width: 1100, height: 1500, deviceScaleFactor: 1, mobile: false });
      await js(`document.getElementById('pilots').scrollIntoView()`);
      require('fs').writeFileSync(shot, Buffer.from((await send('Page.captureScreenshot')).result.data, 'base64'));
    }
    await js(`window.__dl = null; Array.from(document.querySelectorAll('#pilot-read button')).find((b) => b.textContent === 'Download the JSON').click()`);
    await until('!!window.__dl', 'the second download');
    out.download2 = await js('window.__dl');
    await drop('/files/saved.mw3', 'Ace0102.mw3');
    await until(`!!document.querySelector('#pilot-read .pr-error')`, 'the refusal');
    out.saved = await state();
  } catch (e) { out.error = String(e.message || e); }
  await fetch(base + '/json/close/' + target.id);
  ws.close();
  process.stdout.write(JSON.stringify(out));
})().catch((e) => { console.error(e); process.exit(1); });
'''


def check_page(web, chrome, node, tmp, shot=None):
    cases, root = made(), Path(tempfile.mkdtemp(dir=tmp))
    for f in web.iterdir():
        if f.is_file():
            shutil.copy(f, root / f.name)
    (root / 'files').mkdir()
    for name, data in (('full.mw3', cases['full'][1]), ('mod.mw3', cases['mod, rows'][1]), ('rows.txt', ROWS.encode()),
                       ('loadouts.mw3', cases['saved loadouts'][1]),
                       ('saved.mw3', archive('zSaveHeader'))):
        (root / 'files' / name).write_bytes(data)
    server = page_kit.serve(root)
    proc = None
    try:
        proc, port = page_kit.start_chrome(chrome, root / 'profile')
        r = subprocess.run(node + ['-e', DRIVER, port, f'http://127.0.0.1:{server.server_address[1]}/index.html'] + ([str(shot)] if shot else []),
                           capture_output=True, text=True, timeout=120)
    finally:
        if proc:
            proc.terminate()
            proc.wait(20)
        server.shutdown()
        server.server_close()
    if r.returncode:
        return [f'page: {r.stderr.strip()[-300:]}']
    got = json.loads(r.stdout)
    if 'error' in got:
        return [f'page: {got["error"]}']
    bad = []
    for k, case in (('full', 'full'), ('mod', 'mod, rows')):
        d = differ(json.loads(got[k]['json'][0]), cases[case][3]) if got[k]['json'] else f'no JSON: {got[k]["error"]}'
        if d:
            bad.append(f'page, {k}: {d}')
    if got['download'] != {'name': 'Ace.json', 'text': ''.join(got['full']['json'])}:
        bad.append('page: the download isn\'t the JSON shown')
    if got['full']['count'] != ['Ace: 2 saved campaign games.'] or len(got['full']['notes']) != 2:
        bad.append(f'page: {got["full"]["count"]} {got["full"]["notes"]}')
    want = dict(cases['saved loadouts'][3], saved_loadouts='bushwacker')
    d = differ(json.loads(got['loadouts']['json'][0]), want) if got['loadouts']['json'] else f'no JSON: {got["loadouts"]["error"]}'
    if d or got['loadouts']['count'] != ['bushwacker: 5 saved loadouts.'] or len(got['loadouts']['notes']) != 6:
        bad.append(f'page, loadouts: {d} {got["loadouts"]["count"]} {got["loadouts"]["notes"]}')
    if got['download2'] != {'name': 'bushwacker.json', 'text': ''.join(got['loadouts']['json'])}:
        bad.append('page: the loadouts\' download isn\'t the JSON shown')
    if got['saved']['json'] or 'saved mission' not in got['saved']['error'][0]:
        bad.append(f'page: a saved mission gave {got["saved"]}'[:300])
    return bad


BREAKS = [  # file, what stands there, what it is broken to
    ('read_pilot.py', "r.i32(), r.i32(), r.i32(), r.f32()", "r.i32(), r.i32(), r.f32(), r.i32()"),
    ('read_pilot.py', "self.rows or [], v - len(WEAPONS)", "self.rows or [], v - len(WEAPONS) - 1"),
    ('read_pilot.py', "if kind in (1, 3):", "if kind == 1:"),
    ('read_pilot.py', "'salvage_to_choose_from', 'added_after_a_win'", "'added_after_a_win', 'salvage_to_choose_from'"),
    ('read_pilot.py', "version == PM_VERSION", "version == 0"),
    ('read_pilot.py', "if n * least > self.end - self.at:", "if False:"),
    ('read_pilot.py', "min([e[0] for e in table if e[0] > start] + [end])", "start + n - 1"),
    ('read_pilot.py', "start, min([e[0] for e in table if e[0] > start] + [end])", "start, end"),
    ('read_pilot.py', "enumerate(table[1:])", "enumerate(table)"),
    ('read_pilot.py', "version != LOADOUTS", "version is None"),
    ('read_pilot.py', "kind == 3 and number == 1", "False"),
    ('read_pilot.py', "0x04c11db7", "0xedb88320"),
    ('read_pilot.py', "if kind != 2 else 0) << 19", "if kind != 2 else 0) << 20"),
    ('read_pilot.py', "words[1] ^= 1", "words[1] ^= 2"),
    ('read_pilot.py', "x['mech_number'] != 7", "True"),
    ('read_pilot.py', "v in (-1, 19)", "v == 19"),
    ('web/pilot-read.js', "if (Math.fround(v) === x) return v;", "return v;"),
    ('web/pilot-read.js', "added[v - WEAPONS.length]) return added[v - WEAPONS.length]", "added[v - 38]) return added[v - 38]"),
    ('web/pilot-read.js', "if (kind === 4) out.xl = yes();", ""),
    ('web/pilot-read.js', "if (at < bytes.length) {", "if (false) {"),
    ('web/pilot-read.js', "if (names.indexOf('zsaveheader') >= 0)", "if (false)"),
    ('web/pilot-read.js', "if (n * least > end - at)", "if (false)"),
    ('web/pilot-read.js', "o.start > e.start && o.start < n", "false"),
    ('web/pilot-read.js', "table.slice(1).map", "table.slice(0).map"),
    ('web/pilot-read.js', "if (e.start >= last)", "if (false)"),
    ('web/pilot-read.js', "kind === 3 && id === 1", "false"),
    ('web/pilot-read.js', "!!out.ferro_fibrous << 10", "0"),
    ('web/pilot-read.js', "moves + 24", "moves + 20"),
    ('web/pilot-read.js', "words[1] ^= 1;", ""),
    ('web/pilot-read.js', "x.mech_number !== 7", "true"),
    ('web/pilot-read.js', "if (moonLoadouts(bytes, view))", "if (false)"),
    ('web/pilot-read.js', "'windows-1252'", "'utf-8'"),
    ('web/pilot-read.js', "'ltorso', 'rtorso', 'torso_rear'", "'rtorso', 'ltorso', 'torso_rear'")]
PAGE_BREAKS = [
    ('web/pilot-read.js', "(/\\.txt$/i.test(f.name) ? takeRows : takePilot)(f)", "takePilot(f)"),
    ('web/pilot-read.js', "a.download = title(got) + '.json'", "a.download = title(got)"),
    ('web/index.html', '<script src="pilot-read.js"></script>', '')]


def broken(tmp, brk):
    name, old, new = brk
    root = Path(tempfile.mkdtemp(dir=tmp))
    for f in ('read_pilot.py', 'patch_weapons.py'):
        shutil.copy(HERE / f, root / f)
    shutil.copytree(WEB, root / 'web', ignore=shutil.ignore_patterns('site'))
    text = (root / name).read_text()
    if text.count(old) != 1:
        raise SystemExit(f'the break "{old}" is in {name} {text.count(old)} times')
    (root / name).write_text(text.replace(old, new))
    return root


def main(argv):
    chrome = None
    if '--chrome' in argv:
        i = argv.index('--chrome')
        chrome = argv[i + 1]
        del argv[i:i + 2]
    shot = None
    if '--shot' in argv:  # a picture of the page with the loadouts read
        i = argv.index('--shot')
        shot = argv[i + 1]
        del argv[i:i + 2]
    breaks = '--no-breaks' not in argv
    pilots = [Path(a) for a in argv if a != '--no-breaks']
    bad = check(HERE, WEB) + check_names()
    print(f'made-up files, refusals and names: {"ok" if not bad else "FAILED"}')
    if pilots:
        jobs = [(p.name, p.read_bytes(), None) for p in pilots]
        for p, a, b in zip(pilots, python_reads(load_python(HERE), jobs), node_reads(WEB, jobs)):
            d = a.get('error') or b.get('error') or differ(a['got'], b['got'])
            if d:
                bad.append(f'{p.name}: {d}')
            else:
                print(f'{p.name}: {len(a["got"].get("loadouts", a["got"].get("saved_campaign_games")))} loadouts or games, notes {a["got"]["notes"]}, both the same')
    with tempfile.TemporaryDirectory() as tmp:
        chrome, node = page_kit.find_chrome(chrome), page_kit.find_node()
        page = bool(chrome and node)
        if page:
            b = check_page(WEB, chrome, node, tmp, shot)
            print(f'the page: {"ok" if not b else "FAILED"}')
            bad += b
        else:
            print('the page: skipped (needs Chrome and Node 20.10 or later)')
        for b in bad:
            print('  ' + b)
        if breaks and not bad:
            missed = 0
            for brk in BREAKS:
                root = broken(tmp, brk)
                if not check(root, root / 'web', ('py',) if brk[0].endswith('.py') else ('js',)):
                    print(f'  MISSED: {brk[0]}: {brk[1]}')
                    missed += 1
            for brk in PAGE_BREAKS if page else []:
                if not check_page(broken(tmp, brk) / 'web', chrome, node, tmp):
                    print(f'  MISSED: {brk[0]}: {brk[1]}')
                    missed += 1
            n = len(BREAKS) + (len(PAGE_BREAKS) if page else 0)
            print(f'{n - missed} of {n} breaks caught')
            return 1 if missed else 0
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
