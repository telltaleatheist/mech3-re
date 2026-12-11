#!/usr/bin/env python3
"""The turret table (web/reader-zbd.js and web/turret-edit.js): reader.zbd in, aiTurrets.zrd's turrets in a table,
reader.zbd out with only aiTurrets.zrd changed.

  1. made-up files: a reader.zbd this test writes itself (its own writer of the archive and .zrd formats, with odd
     bytes in the table entries and a few between the files and the table), its turrets covering each shape the table
     meets. Unchanged, the page's download is the very same bytes; each edit changes only aiTurrets.zrd, and that file,
     read back by this test's own reader, is the turret list with exactly that edit; the checks give the expected
     messages, by box; a file that isn't a reader.zbd, or has no turrets, gives a plain message. With --unzbd, the JSON
     the page makes of each .zrd is byte for byte unzbd's, and unzbd reads each edited file;
  2. the game's own zbd/reader.zbd (with --game, or game/mw3-1.2 at the top of the repository when it is there): the
     same round trip and edits on its 178 files, every .zrd's JSON as unzbd writes it (with --unzbd), each edit read back
     by unzbd as the same edit made on unzbd's JSON, and rezbd on that JSON gives the page's very bytes (with --rezbd);
  3. the page itself in a headless Chrome: the file dropped on it, a box given a word (marked, Download off), the boxes
     filled, the download the bytes the code above gives for those boxes, Undo all changes giving back the very file.

Then the code is broken in turn at each place the cases above should notice, and each break must be caught.

    python3 tools/weapon-patch/test_turret_edit.py [--game GAME] [--unzbd PROGRAM] [--rezbd PROGRAM]
                                                   [--chrome PROGRAM] [--no-breaks]

unzbd and rezbd are mech3ax's (0.7.0-rc3 or the fork the page's wasm is built from: their reader code is the same).
Needs Python 3 and Node 18 or later; part 3 needs Chrome or Chromium and Node 20.10 or later, and is skipped (said so)
without them. The game's files are read, never changed. Every file it makes goes to a temporary folder.
"""
import base64
import hashlib
import json
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
import test_gamez_page as page_kit  # noqa: E402  (Chrome, Node with WebSocket, the file server)

WEB = HERE / 'web'
JS = ('reader-zbd.js', 'turret-edit.js', 'mech-check.js', 'weapon-check.js')
PAGE_FILES = page_kit.PAGE_FILES + ('reader-zbd.js', 'turret-edit.js')
FIELDS = ('health', 'yawLo', 'yawHi', 'pitchLo', 'pitchHi')

# ---- this test's own reader and writer of the formats (mech3ax's archive version one and reader values) ----


def f32(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


def zrd_bytes(v):
    """A value: ('i', n), ('f', x), a str, or a list."""
    if isinstance(v, str):
        b = v.encode('ascii')
        return struct.pack('<II', 3, len(b)) + b
    if isinstance(v, list):
        return struct.pack('<II', 4, len(v) + 1) + b''.join(zrd_bytes(x) for x in v)
    if v[0] == 'i':
        return struct.pack('<Ii', 1, v[1])
    return struct.pack('<If', 2, v[1])


def zrd_value(b):
    at = 0

    def one():
        nonlocal at
        t, = struct.unpack_from('<I', b, at)
        at += 4
        if t == 1:
            at += 4
            return ('i', struct.unpack_from('<i', b, at - 4)[0])
        if t == 2:
            at += 4
            return ('f', struct.unpack_from('<f', b, at - 4)[0])
        n, = struct.unpack_from('<I', b, at)
        at += 4
        if t == 3:
            at += n
            return b[at - n:at].decode('ascii')
        assert t == 4, t
        return [one() for _ in range(n - 1)]
    v = one()
    assert at == len(b)
    return v


def from_json(j):
    """unzbd's JSON of a .zrd as values (null is an empty list; a number with a point a float)."""
    if j is None:
        return []
    if isinstance(j, list):
        return [from_json(x) for x in j]
    if isinstance(j, str):
        return j
    return ('f', f32(j)) if isinstance(j, float) else ('i', j)


def archive_bytes(files, gap=b''):
    """[(name, data, (flags, comment bytes, filetime, bytes after the name's end))] to a version one archive."""
    data, table, at = b'', b'', 0
    for name, body, (flags, comment, filetime, tail) in files:
        data += body
        nm = (name.encode('ascii') + b'\0' + tail).ljust(64, b'\0')[:64]
        table += struct.pack('<II', at, len(body)) + nm + struct.pack('<I', flags) + comment.ljust(64, b'\0')[:64] + \
            struct.pack('<Q', filetime)
        at += len(body)
    return data + gap + table + struct.pack('<II', 1, len(files))


def archive_files(b):
    """[(name, data, the entry's bytes after start and length)], gap."""
    version, count = struct.unpack_from('<II', b, len(b) - 8)
    assert version == 1
    ts = len(b) - 8 - 148 * count
    out, at = [], 0
    for i in range(count):
        e = b[ts + 148 * i:ts + 148 * (i + 1)]
        start, n = struct.unpack_from('<II', e)
        assert start == at, (i, start, at)
        out.append((e[8:72].split(b'\0')[0].decode('ascii'), b[start:start + n], e[8:]))
        at += n
    return out, b[at:ts]


# ---- the made-up reader.zbd ----

F = lambda x: ('f', f32(x))  # noqa: E731
TURRETS = [
    'GENERIC_DESTROY_ANIM', ['destroy_tur_generic'],
    'TURRET', [
        't_plain', ['HEALTH', [F(15)], 'PARTS', ['turret', 'gun', 'firepoint'],
                    'WEAPON', ['NAME', ['SRM2'], 'FIRE_RATE', [F(0.2)], 'FIRE_LIMITS', [F(0.4), F(10)]]],
        't_yaw', ['HEALTH', [F(20)], 'LIMITS', ['YAW', [F(-30), F(30)]], 'DESTROY_ANIM', ['destroy_tur_tripod']],
        't_both', ['HEALTH', [F(25)], 'LIMITS', ['YAW', [F(-45), F(45)], 'PITCH', [F(-0.0), F(60)]]],
        't_int', ['HEALTH', [('i', 10)], 'LIMITS', ['PITCH', [('i', 0), ('i', 60)]]],
        't_odd', ['HEALTH', ['lots'], 'WEAPON', ['NAME', []]],
        't_none', ['PARTS', ['gun', 'firepoint']],
        # the game's find goes into each list before the keys after it: this turret's health is WEAPON's 7
        't_nested', ['WEAPON', ['NAME', ['X'], 'HEALTH', [F(7)]], 'HEALTH', [F(50)]],
    ]]
# Numbers unzbd writes in each of its forms (serde_json's): whole, point, 0.000ddd, 1e-6, 1e16, 3.4e38, -0.0.
OTHER = ['NUMBERS', [F(0.5), F(-0.0), F(1e-5), F(1.5e-6), F(1e-7), F(123456.7), F(1e15), F(1e16), F(2.5e17),
                     F(3.4e38), F(-1.17549435e-38), ('i', -2147483648), ('i', 7)],
         'TEXT', ['with "quotes" and \\ and\ttab', ''], 'EMPTY', []]
MADE = [('aaa.zrd', zrd_bytes([OTHER]), (30798, b'C:\\x\\aaa.TMP\0junk after', 0x01BF3A5C12345678, b'')),
        ('aiTurrets.zrd', zrd_bytes([TURRETS]), (30799, b'\xff\xfe not text', 0, b'')),
        ('zzz.zrd', zrd_bytes(['LAST', [F(1)]]), (7, b'', 0xFFFFFFFFFFFFFFFF, b''))]


def made_bytes():
    return archive_bytes(MADE, gap=b'\x01\x02\x03')


# ---- what each edit must give, made on this test's own values ----

def pair(lst, key):
    for i in range(0, len(lst) - 1):
        if lst[i] == key:
            return i
    return None


def turret_def(tree, name):
    t = tree[0][pair(tree[0], 'TURRET') + 1]
    return t[t.index(name) + 1]


def want_edit(tree, name, field, values):
    """field 'HEALTH', 'YAW' or 'PITCH'; values: numbers as ('f'/'i', x) values, or None to take it away."""
    d = turret_def(tree, name)
    holder = d
    if field != 'HEALTH':
        li = pair(d, 'LIMITS')
        if li is None:
            if values is not None:
                d += ['LIMITS', [field, values]]
            return
        holder = d[li + 1]
    k = pair(holder, field)
    if k is None:
        if values is not None:
            holder += [field, values]
        return
    if values is None:
        del holder[k:k + 2]
        if field != 'HEALTH' and not holder:
            li = pair(d, 'LIMITS')
            del d[li:li + 2]
    else:
        holder[k + 1][:len(values)] = values


# Each edit: the boxes typed, by turret, and the changes they must make (turret, field, values or None).
EDITS = {
    'health': ({'t_plain': {'health': '22.5'}}, [('t_plain', 'HEALTH', [F(22.5)])]),
    'yaw': ({'t_yaw': {'yawLo': '-60', 'yawHi': '60'}}, [('t_yaw', 'YAW', [F(-60), F(60)])]),
    'pitch on a turret without LIMITS': ({'t_plain': {'pitchLo': '-10', 'pitchHi': '60'}},
                                         [('t_plain', 'PITCH', [F(-10), F(60)])]),
    'pitch beside a YAW': ({'t_yaw': {'pitchLo': '-10', 'pitchHi': '45'}}, [('t_yaw', 'PITCH', [F(-10), F(45)])]),
    'pitch taken away': ({'t_both': {'pitchLo': '', 'pitchHi': ''}}, [('t_both', 'PITCH', None)]),
    'the only limit taken away (LIMITS goes)': ({'t_yaw': {'yawLo': ' ', 'yawHi': ''}}, [('t_yaw', 'YAW', None)]),
    'whole numbers stay whole': ({'t_int': {'pitchLo': '5', 'health': '12.5'}},
                                 [('t_int', 'PITCH', [('i', 5), ('i', 60)]), ('t_int', 'HEALTH', [F(12.5)])]),
    'health added': ({'t_none': {'health': '40'}}, [('t_none', 'HEALTH', [F(40)])]),
    'health taken away': ({'t_plain': {'health': ''}}, [('t_plain', 'HEALTH', None)]),
    'a box typed back to what it was': ({'t_plain': {'health': '15.0'}, 't_both': {'yawLo': '-45.000'}}, []),
    'a refused box changes nothing': ({'t_plain': {'health': '-5'}, 't_odd': {'health': '5'}}, []),
    'several turrets': ({'t_plain': {'health': '1e2', 'yawLo': '-90', 'yawHi': '90'},
                         't_both': {'yawLo': '-50', 'pitchHi': '30'}},
                        [('t_plain', 'HEALTH', [F(100)]), ('t_plain', 'YAW', [F(-90), F(90)]),
                         ('t_both', 'YAW', [F(-50), F(45)]), ('t_both', 'PITCH', [F(-0.0), F(30)])]),
}

# Each review: the boxes typed, and the messages: (turret or None, code, severity, cells).
REVIEWS = {
    'as the file is': ({}, []),
    'a word': ({'t_plain': {'health': 'abc'}}, [('t_plain', 'box', 'error', ['health'])]),
    'health 0': ({'t_plain': {'health': '0'}}, [('t_plain', 'box', 'error', ['health'])]),
    'one YAW box empty': ({'t_plain': {'yawLo': '-20'}}, [('t_plain', 'box', 'error', ['yawHi'])]),
    'YAW low not below high': ({'t_yaw': {'yawLo': '30'}}, [('t_yaw', 'box', 'error', ['yawLo'])]),
    'PITCH low above high (T2)': ({'t_both': {'pitchLo': '70'}}, [('t_both', 'T2', 'error', ['pitchLo', 'pitchHi'])]),
    'PITCH past 90 (T3)': ({'t_plain': {'pitchLo': '-100', 'pitchHi': '20'}},
                           [('t_plain', 'T3', 'error', ['pitchLo', 'pitchHi'])]),
    'a good edit': ({'t_plain': {'health': '30', 'pitchLo': '-10', 'pitchHi': '60'}}, []),
    'a box the file has as words': ({'t_odd': {'health': '5'}}, [('t_odd', 'box', 'error', ['health'])]),
}

NODE_RUN = r'''
const fs = require('fs'), path = require('path');
const [web, zbdPath, outDir, specPath] = process.argv.slice(1);
const R = require(path.join(web, 'reader-zbd.js')), T = require(path.join(web, 'turret-edit.js'));
const spec = JSON.parse(fs.readFileSync(specPath, 'utf8'));
const bytes = new Uint8Array(fs.readFileSync(zbdPath)), out = {};
const opened = T.open(bytes);
out.rows = opened.rows.map((r) => ({ name: r.name, cells: r.cells, odd: r.odd, weapon: r.weapon }));
function typed(boxes) {
  return opened.rows.map((r) => ({ name: r.name, at: r.at, odd: r.odd,
    cells: Object.assign({}, r.cells, boxes[r.name] || {}) }));
}
fs.writeFileSync(path.join(outDir, 'unchanged.zbd'), T.save(opened, typed({})));
Object.entries(spec.edits).forEach(([k, boxes], i) => fs.writeFileSync(path.join(outDir, 'edit' + i + '.zbd'), T.save(opened, typed(boxes))));
out.reviews = {};
Object.entries(spec.reviews).forEach(([k, boxes]) => {
  const r = T.review(opened.tree, typed(boxes)), byName = [];
  const names = {}; opened.rows.forEach((x) => { names[x.at] = x.name; });
  Object.entries(r.rows).forEach(([at, ms]) => ms.forEach((m) => byName.push([names[at], m.code, m.severity, m.cells])));
  r.general.forEach((m) => byName.push([null, m.code, m.severity, m.cells]));
  out.reviews[k] = { messages: byName, errors: r.errors };
});
out.json = R.readArchive(bytes).entries.map((e) => [e.name, R.zrdJson(R.readZrd(e.data))]);
out.errors = {};
for (const [k, b] of Object.entries(spec.bad)) {
  try { T.open(new Uint8Array(Buffer.from(b, 'base64'))); out.errors[k] = 'no error'; } catch (e) { out.errors[k] = e.message; }
}
fs.writeFileSync(path.join(outDir, 'out.json'), JSON.stringify(out));
'''


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def node_run(web, zbd, out, edits, reviews, bad):
    spec = out / 'spec.json'
    spec.write_text(json.dumps({'edits': {k: v[0] for k, v in edits.items()},
                                'reviews': {k: v[0] for k, v in reviews.items()},
                                'bad': {k: base64.b64encode(v).decode() for k, v in bad.items()}}))
    r = run(['node', '-e', NODE_RUN, str(web), str(zbd), str(out), str(spec)], timeout=600)
    if r.returncode:
        return None, f'the page\'s code failed: {r.stderr.strip()[-400:]}'
    return json.loads((out / 'out.json').read_text()), None


def unzbd_json(unzbd, zbd, out):
    """{name: text} of unzbd's zip of `zbd`, or the error."""
    z = out / (zbd.stem + '-unzbd.zip')
    r = run([unzbd, 'mw', 'reader', str(zbd), str(z)])
    if not z.exists():
        return None, r.stderr.strip()[-300:]
    with zipfile.ZipFile(z) as f:
        return {n: f.read(n).decode('utf-8') for n in f.namelist()}, None


def check_edits(label, original, out, edits, base_tree, unzbd, rezbd, base_json):
    """The failures of the edits written to out/edit<i>.zbd."""
    bad = []
    files0, gap0 = archive_files(original)
    for i, (name, (boxes, changes)) in enumerate(edits.items()):
        got = (out / f'edit{i}.zbd').read_bytes()
        want = from_values(base_tree)
        for t, field, values in changes:
            want_edit(want, t, field, values)
        try:
            files, gap = archive_files(got)
            mine = zrd_value(dict((n, d) for n, d, _ in files)['aiTurrets.zrd'])
        except (AssertionError, struct.error, KeyError, UnicodeDecodeError) as e:
            bad.append(f'{label} {name}: this test can\'t read the download back ({e!r})')
            files, gap, mine = [], None, None
        if files and (gap != gap0 or [(n, e) for n, _, e in files] != [(n, e) for n, _, e in files0]):
            bad.append(f'{label} {name}: the files\' table entries (or the bytes before the table) changed')
        for (n, d, _), (n0, d0, _) in zip(files, files0):
            if n != 'aiTurrets.zrd' and d != d0:
                bad.append(f'{label} {name}: {n} changed')
        if files and mine != want:
            bad.append(f'{label} {name}: aiTurrets.zrd isn\'t the file with that edit: '
                       f'{str(mine)[:300]} against {str(want)[:300]}')
        if not changes and got != original:
            bad.append(f'{label} {name}: the download isn\'t the very same file')
        if unzbd:
            texts, err = unzbd_json(unzbd, out / f'edit{i}.zbd', out)
            if texts is None:
                bad.append(f'{label} {name}: unzbd refused the edited file: {err}')
                continue
            if 'aiTurrets.zrd.json' not in texts or from_json(json.loads(texts['aiTurrets.zrd.json'])) != want:
                bad.append(f'{label} {name}: unzbd reads aiTurrets.zrd as something else than the edit')
            others = [n for n in texts if n not in ('aiTurrets.zrd.json',) and texts[n] != base_json.get(n)]
            if others:
                bad.append(f'{label} {name}: unzbd reads {others[:3]} differently from the original')
            if rezbd:
                z = out / f'edit{i}-want.zip'
                with zipfile.ZipFile(z, 'w', zipfile.ZIP_DEFLATED) as f:
                    for n, t in base_json.items():
                        f.writestr(n, t if n != 'aiTurrets.zrd.json' else json.dumps(to_json(want)))
                rz = out / f'edit{i}-rezbd.zbd'
                r = run([rezbd, 'mw', 'reader', str(z), str(rz)])
                if not rz.exists():
                    bad.append(f'{label} {name}: rezbd refused the edit made on unzbd\'s JSON: {r.stderr[-200:]}')
                elif rz.read_bytes() != got:
                    bad.append(f'{label} {name}: rezbd on the same edit of unzbd\'s JSON gives other bytes than the page')
    return bad


def from_values(v):
    return [from_values(x) for x in v] if isinstance(v, list) else v


def to_json(v):
    if isinstance(v, list):
        return [to_json(x) for x in v] if v else None
    if isinstance(v, str):
        return v
    return float(v[1]) if v[0] == 'f' else v[1]


def check_reviews(label, got, reviews):
    bad = []
    for name, (_, want) in reviews.items():
        g = sorted((m[0], m[1], m[2], m[3]) for m in got[name]['messages'])
        w = sorted((m[0], m[1], m[2], list(m[3])) for m in want)
        g = [tuple(x[:3]) + (list(x[3]),) for x in g]
        w = [tuple(x[:3]) + (list(x[3]),) for x in w]
        if g != w:
            bad.append(f'{label} review "{name}": {g} against {w}')
        if got[name]['errors'] != sum(1 for m in want if m[2] == 'error'):
            bad.append(f'{label} review "{name}": {got[name]["errors"]} errors counted')
    return bad


BAD = {
    'not a zbd': b'\x00' * 40,
    'too short': b'\x01\x00',
    "Pirate's Moon's": b'abcd' + struct.pack('<III', 2, 0, 0),
    'no aiTurrets': archive_bytes([MADE[0]]),
    'aiTurrets unreadable': archive_bytes([('aiTurrets.zrd', b'\x09\x00\x00\x00', (0, b'', 0, b''))]),
    'no TURRET': archive_bytes([('aiTurrets.zrd', zrd_bytes(['X', [F(1)]]), (0, b'', 0, b''))]),
}
BAD_WANT = {'not a zbd': "isn't a MechWarrior 3 reader.zbd", 'too short': 'too short', "Pirate's Moon's": "Pirate's Moon",
            'no aiTurrets': 'has no aiTurrets.zrd', 'aiTurrets unreadable': "can't be read",
            'no TURRET': 'holds no turrets'}


def check_made(web, tmp, unzbd):
    out = tmp / f'made-{web.parent.name}'
    out.mkdir()
    zbd = out / 'reader.zbd'
    original = made_bytes()
    zbd.write_bytes(original)
    got, err = node_run(web, zbd, out, EDITS, REVIEWS, BAD)
    if got is None:
        return [f'made-up: {err}']
    bad = []
    rows = {r['name']: r for r in got['rows']}
    want_rows = {
        't_plain': ('15', '', '', '', '', [], 'SRM2'), 't_yaw': ('20', '-30', '30', '', '', [], ''),
        't_both': ('25', '-45', '45', '0', '60', [], ''), 't_int': ('10', '', '', '0', '60', [], ''),
        't_odd': ('', '', '', '', '', ['HEALTH'], ''), 't_none': ('', '', '', '', '', [], ''),
        't_nested': ('7', '', '', '', '', [], 'X')}
    if list(rows) != list(want_rows):
        bad.append(f'made-up: the rows are {list(rows)}')
    for n, w in want_rows.items():
        r = rows.get(n)
        if r and (tuple(r['cells'][c] for c in FIELDS) + (r['odd'], r['weapon'])) != w:
            bad.append(f'made-up: {n} shows {r}, wanted {w}')
    if (out / 'unchanged.zbd').read_bytes() != original:
        bad.append('made-up: unchanged, the download isn\'t the very same file')
    base_json = None
    if unzbd:
        base_json, e = unzbd_json(unzbd, zbd, out)
        if base_json is None:
            bad.append(f'made-up: unzbd refused this test\'s file: {e}')
            unzbd = None
        else:
            for name, text in got['json']:
                if base_json.get(name + '.json') != text:
                    bad.append(f'made-up: the page\'s JSON of {name} isn\'t unzbd\'s: {text[:200]!r}')
    # rezbd isn't asked here: it writes no bytes between the files and the table, and this file has some
    bad += check_edits('made-up', original, out, EDITS, [TURRETS], unzbd, None, base_json)
    bad += check_reviews('made-up', got['reviews'], REVIEWS)
    for k, w in BAD_WANT.items():
        if w not in got['errors'][k]:
            bad.append(f'made-up: a file with {k} gave "{got["errors"][k]}"')
    return bad


GAME_EDITS = {
    'health': ({'tur_srm': {'health': '25'}}, [('tur_srm', 'HEALTH', [F(25)])]),
    'triturret wider, and a PITCH': ({'triturret': {'yawLo': '-45', 'yawHi': '45', 'pitchLo': '-10', 'pitchHi': '60'}},
                                     [('triturret', 'YAW', [F(-45), F(45)]), ('triturret', 'PITCH', [F(-10), F(60)])]),
    'a PITCH on a turret without LIMITS': ({'tur_las': {'pitchLo': '0', 'pitchHi': '60'}},
                                           [('tur_las', 'PITCH', [F(0), F(60)])]),
    'health taken away, YAW taken away': ({'tur_gauss01': {'health': ''}, 'triturret': {'yawLo': '', 'yawHi': ''}},
                                          [('tur_gauss01', 'HEALTH', None), ('triturret', 'YAW', None)]),
}
GAME_REVIEWS = {'as the file is': ({}, []),
                'a PITCH low above high': ({'tur_srm': {'pitchLo': '10', 'pitchHi': '-10'}},
                                           [('tur_srm', 'T2', 'error', ['pitchLo', 'pitchHi'])])}


def check_game(web, tmp, reader, unzbd, rezbd):
    out = tmp / f'game-{web.parent.name}'
    out.mkdir()
    original = reader.read_bytes()
    got, err = node_run(web, reader, out, GAME_EDITS, GAME_REVIEWS, {})
    if got is None:
        return [f'game: {err}']
    bad = []
    if len(got['rows']) != 27 or got['rows'][0]['name'] != 'tur_srm':
        bad.append(f'game: {len(got["rows"])} rows, the first {got["rows"][:1]}')
    tri = [r for r in got['rows'] if r['name'] == 'triturret']
    if not tri or [tri[0]['cells'][c] for c in FIELDS] != ['100', '-30', '30', '', '']:
        bad.append(f'game: triturret shows {tri}')
    if (out / 'unchanged.zbd').read_bytes() != original:
        bad.append('game: unchanged, the download isn\'t the game\'s reader.zbd')
    files, _ = archive_files(original)
    base_tree = zrd_value(dict((n, d) for n, d, _ in files)['aiTurrets.zrd'])
    base_json = None
    if unzbd:
        base_json, e = unzbd_json(unzbd, reader, out)
        if base_json is None:
            bad.append(f'game: unzbd refused the game\'s reader.zbd: {e}')
            unzbd = None
        else:
            differ = [n for n, t in got['json'] if base_json.get(n + '.json') != t]
            if differ or len(got['json']) != 178:
                bad.append(f'game: the page\'s JSON isn\'t unzbd\'s for {len(differ)} of {len(got["json"])} files: {differ[:4]}')
            if from_json(json.loads(base_json['aiTurrets.zrd.json'])) != base_tree:
                bad.append('game: this test\'s reader and unzbd read aiTurrets.zrd differently')
    bad += check_edits('game', original, out, GAME_EDITS, base_tree, unzbd, rezbd, base_json)
    bad += check_reviews('game', got['reviews'], GAME_REVIEWS)
    return bad


# ---- part 3: the page in Chrome ----

DRIVER = r'''
const [port, url] = process.argv.slice(1);
const steps = JSON.parse(require('fs').readFileSync(0, 'utf8'));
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
  async function until(expr, what, secs = 60) {
    for (let t = 0; t < secs * 10; t++) { if (await js(expr)) return; await sleep(100); }
    throw new Error('timed out waiting for ' + what);
  }
  const hook = `(() => { window.__dl = []; window.__pending = 0;
    HTMLAnchorElement.prototype.click = function () {
      if (!this.download) return;
      const name = this.download; window.__pending++;
      fetch(this.href).then((r) => r.arrayBuffer()).then((b) => { window.__dl.push({ name, blob: new Blob([b]) }); window.__pending--; });
    }; })()`;
  const button = (label) => `Array.from(document.querySelectorAll('#turret-edit button')).find((b) => b.textContent === ${JSON.stringify(label)})`;
  const box = (turret, cell) => `Array.from(document.querySelectorAll('#turret-edit tbody tr')).find((tr) => (tr.querySelector('.te-name') || {}).textContent === ${JSON.stringify(turret)}).querySelectorAll('input')[${JSON.stringify(['health', 'yawLo', 'yawHi', 'pitchLo', 'pitchHi'])}.indexOf(${JSON.stringify(cell)})]`;
  const verbs = {
    async open() { await send('Page.navigate', { url }); await sleep(300); await until(`document.readyState === 'complete' && !!document.querySelector('#turret-edit .wc-drop')`, 'the page'); await js(hook); return 'opened'; },
    async drop(src, name) {
      await js(`(async () => { const b = await (await fetch(${JSON.stringify(src)})).blob(); const dt = new DataTransfer();
        dt.items.add(new File([b], ${JSON.stringify(name)}));
        document.getElementById('turret-edit').dispatchEvent(new DragEvent('drop', { dataTransfer: dt, bubbles: true, cancelable: true })); })()`);
      await until(`!!document.querySelector('#turret-edit tbody tr') || /:/.test(document.querySelector('#turret-edit .wc-status').textContent)`, 'the file to be read');
      return 'dropped';
    },
    async type(turret, cell, value) {
      await js(`(() => { const i = ${box(turret, cell)}; i.value = ${JSON.stringify(value)}; i.dispatchEvent(new Event('input', { bubbles: true })); })()`);
      return 'typed';
    },
    async state() {
      return await js(`(() => ({ rows: document.querySelectorAll('#turret-edit tbody tr:not(.te-notes)').length,
        disabled: ${button('Download reader.zbd')}.disabled,
        bad: Array.from(document.querySelectorAll('#turret-edit .te-bad')).map((i) => i.getAttribute('aria-label')),
        messages: Array.from(document.querySelectorAll('#turret-edit .te-msg')).map((m) => m.textContent),
        summary: document.querySelector('#turret-edit .te-summary').textContent }))()`);
    },
    async download() {
      const n = await js('window.__dl.length');
      await js(`${button('Download reader.zbd')}.click()`);
      await until(`window.__dl.length > ${n} && !window.__pending`, 'the download', 30);
      return await js(`window.__dl[${n}].blob.arrayBuffer().then(async (b) => ({ name: window.__dl[${n}].name, size: b.byteLength,
        sha256: Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256', b))).map((x) => x.toString(16).padStart(2, '0')).join('') }))`);
    },
    async undo() { await js(`${button('Undo all changes')}.click()`); return 'undone'; },
  };
  const out = [];
  try {
    for (const [verb, ...args] of steps) out.push(await verbs[verb](...args));
  } catch (e) { out.push({ error: String(e.message || e) }); }
  await fetch(base + '/json/close/' + target.id);
  ws.close();
  process.stdout.write(JSON.stringify(out));
})().catch((e) => { console.error(e); process.exit(1); });
'''

# What the page is given, and what the code under Node gives for the same boxes (part 1's edit 'several turrets').
PAGE_TYPED = EDITS['several turrets'][0]


def page_runs(node, port, url, zbd_name, original, want_sha):
    steps = [['open'], ['drop', f'/files/{zbd_name}', 'reader.zbd'], ['state'], ['download'],
             ['type', 't_plain', 'health', 'abc'], ['state']]
    for t, cells in PAGE_TYPED.items():
        for c, v in cells.items():
            steps.append(['type', t, c, v])
    steps += [['state'], ['download'], ['undo'], ['state'], ['download']]
    got = run_driver(node, port, url, steps)
    errors = [g['error'] for g in got if isinstance(g, dict) and 'error' in g]
    if errors:
        return [f'page: {errors[0]}']
    bad = []
    fresh, dl0, worded, filled, dl1, undone, dl2 = got[2], got[3], got[5], got[-5], got[-4], got[-2], got[-1]
    orig = hashlib.sha256(original).hexdigest()
    if fresh['rows'] != 7 or fresh['disabled'] or fresh['bad'] or fresh['messages']:
        bad.append(f'page: as dropped, {fresh}')
    if dl0['sha256'] != orig or dl0['name'] != 'reader.zbd':
        bad.append(f'page: unchanged, the download ({dl0["name"]}, {dl0["size"]} bytes) isn\'t the very same file')
    if not worded['disabled'] or worded['bad'] != ['t_plain Health'] or not any('isn\'t a number' in m for m in worded['messages']):
        bad.append(f'page: a word in t_plain\'s health box: {worded}')
    if filled['disabled'] or filled['bad'] or 'changed' not in filled['summary']:
        bad.append(f'page: with the boxes filled: {filled}')
    if dl1['sha256'] != want_sha:
        bad.append(f'page: the download with the boxes filled isn\'t what the code gives for them ({dl1["size"]} bytes)')
    if undone['bad'] or undone['disabled'] or 'No changes' not in undone['summary']:
        bad.append(f'page: after Undo all changes: {undone}')
    if dl2['sha256'] != orig:
        bad.append('page: after Undo all changes, the download isn\'t the very same file')
    return bad


def run_driver(node, port, url, steps):
    r = subprocess.run(node + ['-e', DRIVER, port, url], input=json.dumps(steps), capture_output=True, text=True,
                       timeout=600)
    if r.returncode:
        return [{'error': f'the driver failed: {r.stderr.strip()[-400:]}'}]
    return json.loads(r.stdout)


def copy_web(dst, replace=None):
    dst.mkdir(parents=True)
    for f in PAGE_FILES:
        shutil.copyfile(WEB / f, dst / f)
    if replace:
        f, old, new = replace
        src = (WEB / f).read_text()
        assert src.count(old) == 1, old
        (dst / f).write_text(src.replace(old, new))
    return dst


BREAKS = [  # (file, old, new[, what it needs]): parts 1 and 2 must catch each
    ('reader-zbd.js', 'view.setUint32(at + 4, e.data.length, true);', 'view.setUint32(at + 4, e.data.length + 1, true);'),
    ('reader-zbd.js', '      out.set(e.table, at);\n', '\n'),
    ('reader-zbd.js', 'out.set(archive.gap, at);', 'out.set(archive.gap.slice(1), at);'),
    ('reader-zbd.js', "u32(LIST); u32(v.items.length + 1);", "u32(LIST); u32(v.items.length + (v.items.length ? 1 : 2));"),
    ('reader-zbd.js', "if (kk > -5 && kk <= 0)", "if (kk > -6 && kk <= 0)", 'unzbd'),
    ('reader-zbd.js', "if (k >= 0 && kk <= 16)", "if (k >= 0 && kk <= 17)", 'unzbd'),
    ('reader-zbd.js', "if (!v.items.length) return 'null';", "if (!v.items.length) return '[]';", 'unzbd'),
    ('turret-edit.js', "if (key !== 'HEALTH' && lv && !lv.items.length) removePair(lim);", ''),
    ('turret-edit.js', "old.t === R.INT && Number.isInteger(x)", "false"),
    ('turret-edit.js', "else def.items.push(str('LIMITS'), list(pair));", "else def.items.push.apply(def.items, pair);"),
    ('turret-edit.js', "      if (Object.keys(boxErrors(r.cells, r.odd)).length) return;\n", ''),
    ('turret-edit.js', "Number(cells.yawLo) >= Number(cells.yawHi)", "Number(cells.yawLo) > Number(cells.yawHi)"),
    ('turret-edit.js', "if (p.code === 'T5') return;", "if (p.code === 'T5' || p.code === 'T2') return;"),
    ('turret-edit.js', "if (hit) return hit;",
     "if (hit && !where.items.some(function (x) { return x.t === R.STRING && x.s === key; })) return hit;"),
    ('turret-edit.js', "if (!lo !== !hi && !bad[p[0]] && !bad[p[1]]) {", "if (false) {"),
    ('turret-edit.js', "if (old.t === R.INT ? old.v === x : old.v === Math.fround(x)) return;", "if (old.t === R.INT && old.v === x) return;"),
]
PAGE_BREAKS = [  # part 3 must catch each
    ('turret-edit.js', "inp.addEventListener('input', function () { r.cells[c] = inp.value; refresh(); });",
     "inp.addEventListener('input', function () { r.cells[c] = inp.value; });"),
    ('turret-edit.js', "ui.dl.disabled = r.errors > 0;", "ui.dl.disabled = false;"),
    ('turret-edit.js', "undo.addEventListener('click', reset);", "undo.addEventListener('click', refresh);"),
]


def want_page_sha(web, tmp):
    """The bytes the code gives for the page's boxes, from part 1's run (edit 'several turrets')."""
    return hashlib.sha256((tmp / f'made-{web.parent.name}' / f'edit{list(EDITS).index("several turrets")}.zbd').read_bytes()).hexdigest()


def main(argv):
    def arg(name, default=None):
        return argv[argv.index(name) + 1] if name in argv else default
    game = Path(arg('--game', str(HERE.parents[1] / 'game' / 'mw3-1.2')))
    reader = game / 'zbd' / 'reader.zbd'
    unzbd, rezbd = arg('--unzbd'), arg('--rezbd')
    if rezbd and not unzbd:
        print('--rezbd needs --unzbd')
        return 2
    chrome, node = page_kit.find_chrome(arg('--chrome')), page_kit.find_node()
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)

        def parts(web):
            bad = check_made(web, tmp, unzbd)
            if reader.is_file():
                bad += check_game(web, tmp, reader, unzbd, rezbd)
            return bad

        web = copy_web(tmp / 'web' / 'web')
        failures = parts(web)
        made_ok = not [f for f in failures if f.startswith('made')]
        game_ok = not [f for f in failures if f.startswith('game')]
        by_unzbd = ', the JSON and the edits as unzbd reads them' if unzbd else ''
        print(f'made-up reader.zbd: {"round trip, edits, checks, errors as wanted" + by_unzbd if made_ok else "failures"}')
        if reader.is_file():
            what = 'round trip, 178 files, edits, checks' + by_unzbd + (', edits = rezbd\'s bytes' if rezbd else '')
            print(f'game reader.zbd: {what if game_ok else "failures"}')
        else:
            print(f'no {reader}: the game part was skipped')
        page = None
        if chrome and node:
            server = page_kit.serve(tmp)
            (tmp / 'files').mkdir()
            (tmp / 'files' / 'made.zbd').write_bytes(made_bytes())
            proc, port = page_kit.start_chrome(chrome, tmp / 'profile')
            page = (server, proc, port)
            url = lambda folder: f'http://127.0.0.1:{server.server_address[1]}/{folder}/web/index.html'  # noqa: E731
            page_bad = page_runs(node, port, url('web'), 'made.zbd', made_bytes(), want_page_sha(web, tmp))
            print(f'page: {"drop, a word marked, boxes filled, download = the code, undo = the file" if not page_bad else "failures"}')
            failures += page_bad
        else:
            print('no Chrome, or no Node with WebSocket: the page part was skipped')
        try:
            for f in failures:
                print('FAIL', f[:400])
            print(f'{"all pass" if not failures else f"{len(failures)} failures"}')
            if failures or '--no-breaks' in argv:
                return 1 if failures else 0
            missed = []
            for k, b in enumerate(BREAKS):
                if b[3:] == ('unzbd',) and not unzbd:
                    print(f'break {b[0]} {b[1].strip()[:60]!r}: not tried (only the JSON compared with unzbd\'s sees it)')
                    continue
                caught = parts(copy_web(tmp / f'break{k}' / 'web', b[:3]))
                print(f'break {b[0]} {b[1].strip()[:60]!r}: {"caught, " + str(len(caught)) + " failing" if caught else "MISSED"}')
                if not caught:
                    missed.append(b[1].strip()[:60])
            if page:
                for k, b in enumerate(PAGE_BREAKS):
                    copy_web(tmp / f'pbreak{k}' / 'web', b)
                    caught = page_runs(node, page[2], url(f'pbreak{k}'), 'made.zbd', made_bytes(), want_page_sha(web, tmp))
                    print(f'page break {b[1].strip()[:60]!r}: {"caught, " + str(len(caught)) + " failing" if caught else "MISSED"}')
                    if not caught:
                        missed.append(b[1].strip()[:60])
            print(f'breaks: {"all caught" if not missed else "missed " + "; ".join(missed)}')
            return 1 if missed else 0
        finally:
            if page:
                page[1].terminate()
                try:
                    page[1].wait(timeout=20)
                except subprocess.TimeoutExpired:
                    page[1].kill()
                page[0].shutdown()


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
